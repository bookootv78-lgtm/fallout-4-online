#pragma once

#include <algorithm>
#include <cctype>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Fallout 4 Online: which mods a public server lets in (Server::Options::modRules, --mod-rules FILE). A joiner's hello
// carries its load order (plugins) and the F4SE plugin DLLs it loaded; one missing a required plugin, or with a plugin or
// DLL the rules don't list, is turned away with a reason that names them. A game that lies about its lists gets past
// this: it stops honest mismatches, not cheats. Pure, so tests/ModRulesTests.cpp tests it on its own.
//
// The file, one rule a line ('#' starts a comment; names in any case; a trailing '*' matches any ending):
//   require <plugin>   every joiner must have it (Fallout4.esm, the DLC, UFO4P...)
//   allow <plugin>     may have it (cc*.esl: the Creation Club content 1.11.240 ships)
//   dll <name>.dll     may load this F4SE plugin (F4Multiplayer.dll is always allowed)
namespace ModRules
{
	inline constexpr std::string_view MISSING = "Blocked: doesn't have required mods";
	inline constexpr std::string_view EXTRA = "Blocked: has unregistered mods";
	inline constexpr std::size_t      MAX_NAMED = 6;  // names a refusal lists (the rest: "and N more")

	struct Rules
	{
		std::vector<std::string> required;
		std::vector<std::string> allowed;  // plugins, besides the required ones
		std::vector<std::string> dlls;

		[[nodiscard]] bool Empty() const { return required.empty() && allowed.empty() && dlls.empty(); }
	};

	[[nodiscard]] inline std::string Lower(std::string_view a_text)
	{
		std::string out{ a_text };
		std::ranges::transform(out, out.begin(), [](unsigned char a_c) { return static_cast<char>(std::tolower(a_c)); });
		return out;
	}

	// a_name against a_pattern, in any case; one '*' in the pattern matches anything there ("cc*.esl").
	[[nodiscard]] inline bool Matches(std::string_view a_pattern, std::string_view a_name)
	{
		const auto pattern = Lower(a_pattern);
		const auto name = Lower(a_name);
		const auto star = pattern.find('*');
		if (star == std::string::npos) {
			return pattern == name;
		}
		const std::string_view before = std::string_view{ pattern }.substr(0, star);
		const std::string_view after = std::string_view{ pattern }.substr(star + 1);
		return name.size() >= before.size() + after.size() && name.starts_with(before) && name.ends_with(after);
	}

	[[nodiscard]] inline bool AnyMatches(const std::vector<std::string>& a_patterns, std::string_view a_name)
	{
		return std::ranges::any_of(a_patterns, [&](const std::string& a_pattern) { return Matches(a_pattern, a_name); });
	}

	[[nodiscard]] inline Rules Parse(std::string_view a_text)
	{
		Rules rules;
		while (!a_text.empty()) {
			const auto end = a_text.find('\n');
			auto       line = a_text.substr(0, end);
			a_text = end == std::string_view::npos ? std::string_view{} : a_text.substr(end + 1);
			if (const auto hash = line.find('#'); hash != std::string_view::npos) {
				line = line.substr(0, hash);
			}
			while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) {
				line.remove_suffix(1);
			}
			while (!line.empty() && std::isspace(static_cast<unsigned char>(line.front()))) {
				line.remove_prefix(1);
			}
			if (line.starts_with("\xEF\xBB\xBF")) {
				line.remove_prefix(3);  // a BOM (Notepad)
			}
			const auto space = line.find(' ');
			if (space == std::string_view::npos) {
				continue;
			}
			const auto word = Lower(line.substr(0, space));
			auto       name = line.substr(space + 1);
			while (!name.empty() && name.front() == ' ') {
				name.remove_prefix(1);
			}
			if (name.empty()) {
				continue;
			}
			if (word == "require") {
				rules.required.emplace_back(name);
			} else if (word == "allow") {
				rules.allowed.emplace_back(name);
			} else if (word == "dll") {
				rules.dlls.emplace_back(name);
			}
		}
		return rules;
	}

	// The names, shortened for a refusal: "a, b, c and 2 more".
	[[nodiscard]] inline std::string List(const std::vector<std::string>& a_names)
	{
		std::string out;
		for (std::size_t i = 0; i < a_names.size() && i < MAX_NAMED; ++i) {
			out += (i ? ", " : "") + a_names[i];
		}
		if (a_names.size() > MAX_NAMED) {
			out += " and " + std::to_string(a_names.size() - MAX_NAMED) + " more";
		}
		return out;
	}

	// Why a joiner with these plugins (a hello's load order, with its light-plugin mark) and these DLLs is turned away;
	// nothing when they may join. a_dllsSent: the hello carried a DLL list (a game older than the check sends none, and
	// is let through on its plugins alone).
	[[nodiscard]] inline std::optional<std::string> Check(const Rules& a_rules, const std::vector<std::string>& a_plugins, const std::vector<std::string>& a_dlls,
		bool a_dllsSent, std::string_view a_lightMark, std::string_view a_ownDll = "F4Multiplayer.dll")
	{
		std::vector<std::string> missing;
		for (const auto& required : a_rules.required) {
			if (!std::ranges::any_of(a_plugins, [&](const std::string& a_plugin) { return Matches(required, a_plugin); })) {
				missing.push_back(required);
			}
		}
		if (!missing.empty()) {
			return std::string{ MISSING } + " (" + List(missing) + ")";
		}
		std::vector<std::string> extra;
		for (const auto& plugin : a_plugins) {
			if (plugin != a_lightMark && !AnyMatches(a_rules.required, plugin) && !AnyMatches(a_rules.allowed, plugin)) {
				extra.push_back(plugin);
			}
		}
		if (a_dllsSent) {
			for (const auto& dll : a_dlls) {
				if (!Matches(a_ownDll, dll) && !AnyMatches(a_rules.dlls, dll)) {
					extra.push_back(dll);
				}
			}
		}
		if (!extra.empty()) {
			return std::string{ EXTRA } + " (" + List(extra) + ")";
		}
		return std::nullopt;
	}
}
