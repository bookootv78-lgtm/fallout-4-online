#pragma once

#include <charconv>
#include <cstdint>
#include <format>
#include <map>
#include <string>
#include <string_view>
#include <system_error>

// Fallout 4 Online: characters made for the server (Server::Options::charactersFile). Every player plays a character
// that was new when it first came to this server, and only progress made on the server counts:
//
// - A character is named by its world key (CharacterBinding::World: random, made as its new game starts, kept in its
//   saves' co-save), which each game sends with its status (PlayerStatus::character).
// - A key the server has never seen is a new character only at level NEW_LEVEL_MAX or below: it is written down as this
//   server's. Higher, it is a character from before the server or from somewhere else, and it is refused.
// - A key the server knows is refused if its level is above the highest the server ever saw for it (plus LEVEL_SLACK, for a
//   level gained in the last moments before a crash): it gained levels somewhere else.
// - No key (a game too old to send one) is refused: it has to update.
//
// The plugin's own side (AltStart) marks such a character in its saves and won't play it without the server. Neither side
// can stop someone who edits files by hand: a save on a player's PC is theirs. What this stops is a character from single
// player, or one levelled away from the server, taking part in the server. Pure, so tests/ServerCharactersTests.cpp tests it.
namespace ServerCharacters
{
	inline constexpr std::uint16_t NEW_LEVEL_MAX = 2;
	inline constexpr std::uint16_t LEVEL_SLACK = 1;

	// Every refusal starts with this, so a game knows it was refused for its character (not its connection) and offers a
	// new character in place of trying again.
	inline constexpr std::string_view REFUSAL_PREFIX = "Server character: ";
	inline constexpr std::string_view REFUSED_OLD =
		"Server character: this server only takes characters made for it. Start a new character to play here.";
	inline constexpr std::string_view REFUSED_ELSEWHERE =
		"Server character: this character was played somewhere else since it was last on this server. Start a new character to play here.";
	inline constexpr std::string_view REFUSED_NO_KEY =
		"Server character: your Fallout 4 Online is too old for this server. Update it (run the Fallout 4 Online shortcut) and join again.";

	[[nodiscard]] inline bool IsRefusal(std::string_view a_reason) { return a_reason.starts_with(REFUSAL_PREFIX); }

	inline constexpr std::uint16_t NO_PACK = 0xFFFF;

	struct Entry
	{
		std::uint16_t level = 0;     // the highest the server saw it at
		std::uint64_t identity = 0;  // the game (Hello::identity) that brought it first; for the log and admins
		std::int64_t  firstSeen = 0;  // unix seconds
		std::uint16_t pack = NO_PACK;  // its starter pack, its own (StarterPacks); NO_PACK: none given yet
	};

	enum class Verdict
	{
		kOk,           // known, and its level is fine (the book may have a higher level now)
		kNew,          // never seen, new enough: now this server's
		kRefusedOld,   // never seen, too high a level to be new
		kRefusedElsewhere,
		kRefusedNoKey,
		kWait,         // nothing to judge yet (level 0: their status has none yet)
	};

	[[nodiscard]] inline std::string_view RefusalFor(Verdict a_verdict)
	{
		switch (a_verdict) {
		case Verdict::kRefusedOld:
			return REFUSED_OLD;
		case Verdict::kRefusedElsewhere:
			return REFUSED_ELSEWHERE;
		case Verdict::kRefusedNoKey:
			return REFUSED_NO_KEY;
		default:
			return {};
		}
	}

	class Book
	{
	public:
		// a_key: the status's character key (0: none); a_level: its level (0: not known yet). Changes the book for kOk (a
		// higher level) and kNew; Changed() then says it needs writing.
		Verdict Check(std::uint64_t a_key, std::uint16_t a_level, std::uint64_t a_identity, std::int64_t a_now)
		{
			if (a_key == 0) {
				return Verdict::kRefusedNoKey;
			}
			if (a_level == 0) {
				return Verdict::kWait;
			}
			const auto it = entries.find(a_key);
			if (it == entries.end()) {
				if (a_level > NEW_LEVEL_MAX) {
					return Verdict::kRefusedOld;
				}
				entries[a_key] = Entry{ a_level, a_identity, a_now };
				changed = true;
				return Verdict::kNew;
			}
			if (a_level > it->second.level + LEVEL_SLACK) {
				return Verdict::kRefusedElsewhere;
			}
			if (a_level > it->second.level) {
				it->second.level = a_level;
				changed = true;
			}
			return Verdict::kOk;
		}

		// The character's starter pack: given the first time it's asked for, the next number no character had (so no two
		// characters share one, even after one leaves for good). None for a character the book doesn't hold.
		[[nodiscard]] std::uint16_t PackOf(std::uint64_t a_key)
		{
			const auto it = entries.find(a_key);
			if (it == entries.end()) {
				return NO_PACK;
			}
			if (it->second.pack == NO_PACK) {
				std::uint16_t next = 0;
				for (const auto& [key, entry] : entries) {
					if (entry.pack != NO_PACK && entry.pack >= next) {
						next = static_cast<std::uint16_t>(entry.pack + 1);
					}
				}
				if (next >= NO_PACK) {
					return NO_PACK;
				}
				it->second.pack = next;
				changed = true;
			}
			return it->second.pack;
		}

		[[nodiscard]] const Entry* Find(std::uint64_t a_key) const
		{
			const auto it = entries.find(a_key);
			return it == entries.end() ? nullptr : &it->second;
		}

		[[nodiscard]] std::size_t Size() const { return entries.size(); }
		[[nodiscard]] bool        Changed() const { return changed; }
		void                      Written() { changed = false; }

		// One character a line: "<key> <level> <identity> <first seen>", key and identity in hex. Lines it can't read are
		// skipped (a hand edit gone wrong costs that character, not the file).
		void Parse(std::string_view a_text)
		{
			entries.clear();
			while (!a_text.empty()) {
				const auto end = a_text.find('\n');
				auto       line = a_text.substr(0, end);
				a_text = end == std::string_view::npos ? std::string_view{} : a_text.substr(end + 1);
				while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
					line.remove_suffix(1);
				}
				if (line.empty() || line[0] == '#') {
					continue;
				}
				std::uint64_t key = 0;
				Entry         entry;
				const char*   p = line.data();
				const char*   last = line.data() + line.size();
				const auto    field = [&](auto& a_out, int a_base) {
					while (p < last && *p == ' ') {
						++p;
					}
					const auto r = std::from_chars(p, last, a_out, a_base);
					if (r.ec != std::errc{}) {
						return false;
					}
					p = r.ptr;
					return true;
				};
				if (!field(key, 16) || !field(entry.level, 10) || key == 0) {
					continue;
				}
				if (field(entry.identity, 16) && field(entry.firstSeen, 10) && !field(entry.pack, 10)) {
					entry.pack = NO_PACK;
				}
				entries[key] = entry;
			}
			changed = false;
		}

		[[nodiscard]] std::string Format() const
		{
			std::string out = "# Fallout 4 Online: characters made for this server (character key, highest level seen, first player identity, first seen, starter pack)\n";
			for (const auto& [key, entry] : entries) {
				out += entry.pack == NO_PACK ? std::format("{:016X} {} {:016X} {}\n", key, entry.level, entry.identity, entry.firstSeen) :
				                               std::format("{:016X} {} {:016X} {} {}\n", key, entry.level, entry.identity, entry.firstSeen, entry.pack);
			}
			return out;
		}

	private:
		std::map<std::uint64_t, Entry> entries;
		bool                           changed = false;
	};
}
