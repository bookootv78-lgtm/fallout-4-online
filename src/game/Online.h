#pragma once

#include "ChatBadges.h"
#include "ChatChannels.h"
#include "Protocol.h"

// Fallout 4 Online additions on the game's side: text chat and trading with another player. The server runs the trades
// (common/TradeBook.h); this keeps our side of them, takes our offer out of our player's inventory when the server says
// so, and puts in what the server gives. Main thread only.
namespace Online
{
	void SetLocalPlayer(std::uint32_t a_id);

	// ---- chat ----
	// Sends a line to everyone in the session (our own comes back from the server like everyone's).
	void SendChat(const std::string& a_text);
	void ApplyChat(const Protocol::ChatLine& a_line);
	// A line on a channel (kChatTagged): party, clan or trade talk, a whisper to us or our own come back, the server's word.
	void ApplyTagged(const Protocol::ChatTagged& a_line);
	// A line for our own chat box only, from the mod itself (a setting changed): never sent.
	void Note(const std::string& a_text);
	// The last lines, oldest first ("Name: text"), for the chat box.
	[[nodiscard]] std::vector<std::string> RecentChat();
	// The same lines apart, with how long ago each came, for the chat box on the HUD (ChatHud).
	struct ChatEntry
	{
		std::string who;
		std::string text;
		bool        server = false;
		double      age = 0.0;  // seconds
		std::uint32_t player = 0;  // who said it: 0 for the server
		bool          self = false;
		bool          mention = false;  // another player's line that names us
		bool          action = false;   // a "/me" line: text is what they did
		ChatChannels::Channel channel = ChatChannels::Channel::kAll;  // party, clan, trade, a whisper, the server's word
		std::string   to;               // our own whisper: whom it was to
		ChatBadges::Badge badge;        // what is known of who said it, as of now
		std::uint32_t key = 0;          // the line's number (ChatModeration::LineKey): what an admin's delete names it by
	};
	// What shows beside a player's name: what the server says of them (kPlayerBadges), their level, and whether they
	// are in our party.
	void ApplyBadges(const Protocol::PlayerBadges& a_badges);
	// Another player is typing a line (kChatTypingRelay), and an admin took a player's lines out of chat (kChatRemove).
	void ApplyTyping(const Protocol::ChatWho& a_who);
	void ApplyRemove(const Protocol::ChatWho& a_who);
	// ... or one line of theirs (kChatRemoveLine).
	void ApplyRemoveLine(const Protocol::ChatLineGone& a_gone);
	// Our player is typing a line for everyone: the server is told, now and then.
	void Typing();
	// The names of the other players typing a line now.
	[[nodiscard]] std::vector<std::string> TypingNow();
	// Whether the server says our player is one of its admins.
	[[nodiscard]] bool IsAdmin();
	[[nodiscard]] ChatBadges::Badge BadgeOf(std::uint32_t a_player);
	// Our own player's number in the session (0: not in one).
	[[nodiscard]] std::uint32_t LocalId();
	// The channel a plain line goes to: the chat box's open tab (All: everyone, as ever).
	void SetChannel(ChatChannels::Channel a_channel);
	[[nodiscard]] std::vector<ChatEntry> ChatEntries();

	// ---- trading ----
	struct Tradable
	{
		std::uint32_t base = 0;
		std::string   name;
		std::uint32_t count = 0;
	};
	// What our player carries that may be traded: plain aid, ammo, junk and misc items of the game and its add-ons (no
	// mods, no legendary effect, no quest items, bobbleheads or magazines). Caps are apart (Caps()).
	[[nodiscard]] std::vector<Tradable> Tradables();
	[[nodiscard]] std::uint32_t         Caps();
	// How many of a base item our player carries (0 for none, or no such form).
	[[nodiscard]] std::uint32_t         Count(std::uint32_t a_base);
	[[nodiscard]] std::string           ItemName(std::uint32_t a_base);

	struct TradeView
	{
		std::uint32_t                    tradeId = 0;
		std::uint32_t                    otherId = 0;
		bool                             open = false;  // accepted: offers may be made (false: waiting for the other's answer)
		std::uint32_t                    caps = 0;
		std::vector<Protocol::TradeItem> mine;
		std::uint32_t                    theirCaps = 0;
		std::vector<Protocol::TradeItem> theirs;
		bool                             mineConfirmed = false;
		bool                             theirsConfirmed = false;
		bool                             committing = false;
	};
	[[nodiscard]] std::optional<TradeView> Trade();
	// A request to us that waits for an answer: the trade's id and who asks.
	[[nodiscard]] std::optional<std::pair<std::uint32_t, std::uint32_t>> Asked();

	void RequestTrade(std::uint32_t a_other);
	void AnswerAsked(bool a_accept);
	// No more trade requests from this player until the game is closed: theirs are declined unseen. Also declines
	// the one waiting, if it is theirs.
	void BlockTrades(std::uint32_t a_other);
	// Who invited us to their party and still waits for an answer (the server keeps an invite two minutes).
	[[nodiscard]] std::optional<std::string> Invited();
	void AnswerInvite(bool a_accept);
	// A player's name as chat shows it.
	[[nodiscard]] std::string PlayerName(std::uint32_t a_player);
	// Our offer, whole (replaces what we offered before).
	void Offer(std::uint32_t a_caps, std::vector<Protocol::TradeItem> a_items);
	void Confirm();
	void Cancel();
	void ApplyTrade(const Protocol::TradeMsg& a_msg);

	// Bumped whenever chat or a trade changes, so a page showing them redraws.
	[[nodiscard]] std::uint32_t Serial();

	// Every frame: a commit the server never finished is undone after a while.
	void Frame();
	[[nodiscard]] std::vector<std::vector<std::uint8_t>> TakeOutgoing();
}
