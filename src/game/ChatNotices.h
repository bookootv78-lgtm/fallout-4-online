#pragma once

#include <cctype>
#include <chrono>
#include <cstddef>
#include <string_view>

// Fallout 4 Online: what the chat box makes of a line as it comes: whether it names us (a mention, shown marked and
// with its own sound), and which sound it gets, if any. Kept free of the game so it can be tested.
namespace ChatNotices
{
	using Clock = std::chrono::steady_clock;
	using namespace std::chrono_literals;

	inline constexpr auto        SOUND_GAP = 1500ms;    // one message sound at most this often: a busy chat is not a drum roll
	inline constexpr auto        MENTION_GAP = 500ms;   // a mention is heard sooner, but not twice at once
	inline constexpr std::size_t SHORTEST_NAME = 2;     // a one-letter name is in every other word

	namespace detail
	{
		[[nodiscard]] constexpr bool WordCharacter(unsigned char a_c)
		{
			return (a_c >= '0' && a_c <= '9') || (a_c >= 'A' && a_c <= 'Z') || (a_c >= 'a' && a_c <= 'z') || a_c == '_' || a_c >= 0x80;
		}

		[[nodiscard]] constexpr unsigned char Lower(unsigned char a_c)
		{
			return a_c >= 'A' && a_c <= 'Z' ? static_cast<unsigned char>(a_c + 32) : a_c;
		}
	}

	// Whether a line names a_name: the whole name, whatever its capitals, not as part of a longer word ("@amy" and
	// "amy," count, "amyloid" does not).
	[[nodiscard]] constexpr bool Mentions(std::string_view a_text, std::string_view a_name)
	{
		if (a_name.size() < SHORTEST_NAME || a_text.size() < a_name.size()) {
			return false;
		}
		for (std::size_t at = 0; at + a_name.size() <= a_text.size(); ++at) {
			bool same = true;
			for (std::size_t i = 0; i < a_name.size() && same; ++i) {
				same = detail::Lower(static_cast<unsigned char>(a_text[at + i])) == detail::Lower(static_cast<unsigned char>(a_name[i]));
			}
			if (!same) {
				continue;
			}
			const bool before = at == 0 || !detail::WordCharacter(static_cast<unsigned char>(a_text[at - 1]));
			const auto end = at + a_name.size();
			const bool after = end == a_text.size() || !detail::WordCharacter(static_cast<unsigned char>(a_text[end]));
			if (before && after) {
				return true;
			}
		}
		return false;
	}

	enum class Sound : std::uint8_t
	{
		kNone,
		kMessage,  // another player said something
		kMention,  // and named us
		kWhisper,  // or whispered to us
	};

	// The game's own menu sounds: a soft tick for a message, the menu's OK for a mention, its Cancel (a lower note)
	// for a whisper.
	[[nodiscard]] constexpr const char* SoundName(Sound a_sound)
	{
		return a_sound == Sound::kWhisper ? "UIMenuCancel" : a_sound == Sound::kMention ? "UIMenuOK" : a_sound == Sound::kMessage ? "UIMenuFocus" : nullptr;
	}

	// Which lines are heard. Never our own or the server's, never with the sounds turned off, and never more often
	// than the gaps allow.
	struct Sounds
	{
		Clock::time_point last{};
		bool              any = false;

		// A whisper is heard as soon as a mention is, with its own sound.
		[[nodiscard]] Sound Pick(bool a_enabled, bool a_server, bool a_self, bool a_mention, Clock::time_point a_now, bool a_whisper = false)
		{
			if (!a_enabled || a_server || a_self) {
				return Sound::kNone;
			}
			if (any && a_now - last < (a_mention || a_whisper ? Clock::duration{ MENTION_GAP } : Clock::duration{ SOUND_GAP })) {
				return Sound::kNone;
			}
			any = true;
			last = a_now;
			return a_whisper ? Sound::kWhisper : a_mention ? Sound::kMention : Sound::kMessage;
		}
	};
}
