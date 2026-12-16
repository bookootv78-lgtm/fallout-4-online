#pragma once

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <string>
#include <string_view>
#include <utility>

// Fallout 4 Online: settlement claims on the one server (Options::claimsFile; empty: none). The first player to build at
// a settlement holds it: only their building there is kept and shown to the others, and a player holds one settlement at
// a time. A settlement is its workbench's form ID; a player is their game's identity (Hello::identity: the same each
// time they join). A player who gives theirs up waits RECLAIM_WAIT before holding another, so giving up and claiming
// in turn doesn't make every settlement theirs to build at (the one they gave up they may take back at once). A claim
// whose holder hasn't joined for IDLE_LIMIT runs out. Kept in a text file, one claim a line:
// "<workbench hex> <identity hex> @<last seen, unix time> <name>", and one line for each player still waiting:
// "R <identity hex> <unix time> <workbench hex>".
namespace SettlementClaims
{
	inline constexpr std::size_t MAX_CLAIMS = 4096;
	inline constexpr std::size_t MAX_NAME = 32;
	inline constexpr std::int64_t RECLAIM_WAIT = 24 * 60 * 60;  // seconds
	inline constexpr std::int64_t IDLE_LIMIT = 14 * 24 * 60 * 60;  // seconds a holder may stay away
	inline constexpr std::int64_t SEEN_STEP = 60 * 60;  // a holder's last-seen time is kept to the hour: the file isn't rewritten at every wall

	enum class Verdict : std::uint8_t
	{
		kYours,     // they hold it
		kClaimed,   // nobody held it, and they held none: theirs from now on
		kOthers,    // someone else holds it
		kHasOne,    // nobody holds it, but they hold another
		kFull,      // nobody holds it, and no more claims are kept
		kWait,      // nobody holds it, but they gave one up less than RECLAIM_WAIT ago
	};

	struct Claim
	{
		std::uint64_t identity = 0;
		std::string   name;
		std::int64_t  seen = 0;  // when their game was last here (Unix seconds)
	};

	// A name as the file and the chat take it: printable ASCII, no spaces at the ends, MAX_NAME at most.
	[[nodiscard]] inline std::string CleanName(std::string_view a_name)
	{
		std::string out;
		for (const char c : a_name.substr(0, MAX_NAME)) {
			out.push_back(c >= 0x20 && c < 0x7F ? c : '?');
		}
		while (!out.empty() && out.back() == ' ') {
			out.pop_back();
		}
		out.erase(0, out.find_first_not_of(' '));
		return out.empty() ? std::string{ "someone" } : out;
	}

	class Book
	{
	public:
		[[nodiscard]] std::size_t Size() const { return claims.size(); }

		// Who holds a settlement, nullptr while nobody does.
		[[nodiscard]] const Claim* HolderOf(std::uint32_t a_workshop) const
		{
			const auto it = claims.find(a_workshop);
			return it != claims.end() ? &it->second : nullptr;
		}

		// The settlement a player holds, 0 while they hold none.
		[[nodiscard]] std::uint32_t HeldBy(std::uint64_t a_identity) const
		{
			const auto it = std::ranges::find_if(claims, [&](const auto& a_entry) { return a_entry.second.identity == a_identity; });
			return a_identity != 0 && it != claims.end() ? it->first : 0;
		}

		// May this player build at this settlement? Asking without a_claim changes nothing; with it, building at a
		// settlement nobody holds, by a player who holds none, makes it theirs (kClaimed). A player with no identity
		// (0) never holds anything, and a workbench 0 is no settlement. a_now: the time, in seconds (Unix).
		[[nodiscard]] Verdict Build(std::uint64_t a_identity, std::string_view a_name, std::uint32_t a_workshop, std::int64_t a_now, bool a_claim = true)
		{
			if (const auto it = claims.find(a_workshop); it != claims.end()) {
				if (it->second.identity != a_identity || a_identity == 0) {
					return Verdict::kOthers;
				}
				if (const auto name = CleanName(a_name); name != it->second.name) {
					it->second.name = name;  // they go by another name now
					dirty = true;
				}
				Seen(a_identity, a_now);
				return Verdict::kYours;
			}
			if (a_identity == 0 || a_workshop == 0) {
				return Verdict::kFull;
			}
			if (HeldBy(a_identity) != 0) {
				return Verdict::kHasOne;
			}
			if (claims.size() >= MAX_CLAIMS) {
				return Verdict::kFull;
			}
			if (const auto gave = released.find(a_identity); WaitLeft(a_identity, a_now) > 0 && gave->second.workshop != a_workshop) {
				return Verdict::kWait;  // (the one they gave up they may take back: a slip of !unclaim costs them nothing)
			}
			if (a_claim) {
				released.erase(a_identity);
				claims[a_workshop] = { a_identity, CleanName(a_name), a_now };
				dirty = true;
			}
			return Verdict::kClaimed;
		}

		// How long, in seconds, until a player who gave a settlement up may hold another: 0 when they may.
		[[nodiscard]] std::int64_t WaitLeft(std::uint64_t a_identity, std::int64_t a_now) const
		{
			const auto it = released.find(a_identity);
			return it != released.end() && a_now >= it->second.when && a_now - it->second.when < RECLAIM_WAIT ? RECLAIM_WAIT - (a_now - it->second.when) : 0;
		}

		// Gives up what the player holds: the settlement it was, 0 if they held none. They wait RECLAIM_WAIT from a_now
		// before holding another.
		std::uint32_t Release(std::uint64_t a_identity, std::int64_t a_now)
		{
			const auto held = HeldBy(a_identity);
			if (held != 0) {
				claims.erase(held);
				std::erase_if(released, [&](const auto& a_entry) { return a_now < a_entry.second.when || a_now - a_entry.second.when >= RECLAIM_WAIT; });
				released[a_identity] = { a_now, held };
				dirty = true;
			}
			return held;
		}

		// The holder's game is here (joining, building): their claim doesn't run out while they keep coming.
		void Seen(std::uint64_t a_identity, std::int64_t a_now)
		{
			for (auto& [workshop, claim] : claims) {
				if (claim.identity == a_identity && a_identity != 0 && a_now - claim.seen >= SEEN_STEP) {
					claim.seen = a_now;
					dirty = true;
				}
			}
		}

		// Frees every settlement whose holder hasn't been here for IDLE_LIMIT: how many. They wait for nothing.
		std::size_t Expire(std::int64_t a_now)
		{
			const auto gone = std::erase_if(claims, [&](const auto& a_entry) { return a_now - a_entry.second.seen >= IDLE_LIMIT; });
			dirty = dirty || gone > 0;
			return gone;
		}

		// Every claim, by workbench (the server's console lists them).
		[[nodiscard]] const std::map<std::uint32_t, Claim>& All() const { return claims; }

		// Frees a settlement whoever holds it (the server's admin): whether anyone did. Its holder waits for nothing.
		bool Free(std::uint32_t a_workshop)
		{
			const bool held = claims.erase(a_workshop) > 0;
			dirty = dirty || held;
			return held;
		}

		[[nodiscard]] bool TakeDirty() { return std::exchange(dirty, false); }

		[[nodiscard]] std::string Save() const
		{
			std::string out;
			for (const auto& [workshop, claim] : claims) {
				out += std::format("{:08X} {:016X} @{} {}\n", workshop, claim.identity, claim.seen, claim.name);
			}
			for (const auto& [identity, gave] : released) {
				out += std::format("R {:016X} {} {:08X}\n", identity, gave.when, gave.workshop);
			}
			return out;
		}

		// Reads a saved file over what is held. Lines that don't read, a second claim of one settlement and a second
		// settlement for one player are left out. A claim with no last-seen time counts as seen at a_now.
		void Load(std::string_view a_text, std::int64_t a_now)
		{
			claims.clear();
			released.clear();
			dirty = false;
			while (!a_text.empty()) {
				const auto end = a_text.find('\n');
				auto       line = a_text.substr(0, end);
				a_text = end == std::string_view::npos ? std::string_view{} : a_text.substr(end + 1);
				if (!line.empty() && line.back() == '\r') {
					line.remove_suffix(1);
				}
				if (line.size() > 2 + 16 + 1 && line[0] == 'R' && line[1] == ' ' && line[18] == ' ') {
					std::uint64_t who = 0;
					std::int64_t  when = 0;
					std::uint32_t bench = 0;
					const auto    end = line.data() + line.size();
					const auto    a = std::from_chars(line.data() + 2, line.data() + 18, who, 16);
					const auto    b = std::from_chars(line.data() + 19, end, when);
					const bool    more = b.ec == std::errc{} && b.ptr != end && *b.ptr == ' ';
					const auto    c = more ? std::from_chars(b.ptr + 1, end, bench, 16) : std::from_chars_result{ b.ptr, b.ec };
					if (a.ec == std::errc{} && a.ptr == line.data() + 18 && c.ec == std::errc{} && c.ptr == end && who != 0 && when > 0 && released.size() < MAX_CLAIMS) {
						released[who] = { when, bench };
					}
					continue;
				}
				if (line.size() < 8 + 1 + 16 || line[8] != ' ') {
					continue;
				}
				std::uint32_t workshop = 0;
				std::uint64_t identity = 0;
				const auto    first = std::from_chars(line.data(), line.data() + 8, workshop, 16);
				const auto    second = std::from_chars(line.data() + 9, line.data() + 25, identity, 16);
				if (first.ec != std::errc{} || first.ptr != line.data() + 8 || second.ec != std::errc{} || second.ptr != line.data() + 25 ||
					(line.size() > 25 && line[25] != ' ')) {
					continue;
				}
				if (workshop == 0 || identity == 0 || claims.contains(workshop) || HeldBy(identity) != 0 || claims.size() >= MAX_CLAIMS) {
					continue;
				}
				auto         name = line.size() > 26 ? line.substr(26) : std::string_view{};
				std::int64_t seen = a_now;
				if (!name.empty() && name[0] == '@') {
					const auto stamp = std::from_chars(name.data() + 1, name.data() + name.size(), seen);
					if (stamp.ec != std::errc{} || (stamp.ptr != name.data() + name.size() && *stamp.ptr != ' ')) {
						continue;
					}
					name.remove_prefix((std::min)(name.size(), static_cast<std::size_t>(stamp.ptr - name.data()) + 1));
				}
				claims[workshop] = { identity, CleanName(name), seen };
			}
		}

	private:
		std::map<std::uint32_t, Claim> claims;  // by workbench
		struct Gave
		{
			std::int64_t  when = 0;
			std::uint32_t workshop = 0;
		};
		std::map<std::uint64_t, Gave> released;  // who gave theirs up, when, and which
		bool                           dirty = false;
	};
}
