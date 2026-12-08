#pragma once

// Fallout 4 Online: a join code is a host's Steam lobby id in Crockford base 32, grouped by dashes. A lobby id's top
// half is almost always 0x01860000 (universe, type and the lobby flag), so most codes are its low 32 bits alone (7
// characters); any other id takes all 64 bits (13). The launcher (launcher/Launcher.cs) reads and writes the same.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace JoinCode
{
	inline constexpr std::uint64_t     USUAL_HIGH = 0x0186000000000000ull;
	inline constexpr std::string_view  ALPHABET = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

	[[nodiscard]] inline std::string Encode(std::uint64_t a_lobby)
	{
		const bool    shortCode = (a_lobby & 0xFFFFFFFF00000000ull) == USUAL_HIGH;
		std::uint64_t value = shortCode ? (a_lobby & 0xFFFFFFFFull) : a_lobby;
		const int     length = shortCode ? 7 : 13;
		std::string   digits(static_cast<std::size_t>(length), '0');
		for (int i = length - 1; i >= 0; --i) {
			digits[static_cast<std::size_t>(i)] = ALPHABET[value & 31];
			value >>= 5;
		}
		std::string out;
		for (std::size_t i = 0; i < digits.size(); ++i) {
			if (i > 0 && i % 4 == 0) {
				out += '-';
			}
			out += digits[i];
		}
		return out;
	}

	[[nodiscard]] inline std::optional<std::uint64_t> Decode(std::string_view a_code)
	{
		std::uint64_t value = 0;
		int           count = 0;
		for (char c : a_code) {
			if (c == '-' || c == ' ') {
				continue;
			}
			if (c >= 'a' && c <= 'z') {
				c = static_cast<char>(c - 'a' + 'A');
			}
			if (c == 'O') {
				c = '0';
			} else if (c == 'I' || c == 'L') {
				c = '1';
			}
			const auto at = ALPHABET.find(c);
			if (at == std::string_view::npos || ++count > 13) {
				return std::nullopt;
			}
			value = (value << 5) | at;
		}
		if (count == 7) {
			return USUAL_HIGH | value;
		}
		if (count == 13 && value != 0) {
			return value;
		}
		return std::nullopt;
	}
}
