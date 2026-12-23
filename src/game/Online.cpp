#include "game/Online.h"
#include "game/ChatHud.h"
#include "game/ChatNotices.h"
#include "game/ChatSocial.h"
#include "game/ChatFriends.h"
#include "game/Party.h"
#include "game/QuestSync.h"
#include "game/Extras.h"

#include "game/Hud.h"
#include "game/Karma.h"
#include "game/RemotePlayers.h"
#include "net/Session.h"
#include "Config.h"
#include "PartyInvite.h"
#include "ChatEvents.h"
#include "ChatModeration.h"
#include "Text.h"

#include <map>
#include <deque>
#include <fstream>
#include <random>
#include <set>

namespace Online
{
	namespace
	{
		using Clock = std::chrono::steady_clock;
		constexpr std::uint32_t CAPS = 0x0000000F;             // Caps001, Fallout4.esm
		constexpr std::uint32_t FEATURED_ITEM_KEYWORD = 0x001B3FAC;  // bobbleheads and magazines
		constexpr std::size_t   CHAT_KEPT = 60;
		constexpr auto          COMMIT_GIVE_UP = 30s;  // a take with no word since is undone (the server's wait is 10 s)

		std::uint32_t                          localId = 0;
		std::uint32_t                          serial = 0;
		std::deque<std::string>                chat;
		struct Kept
		{
			std::string       who;
			std::string       text;
			bool              server = false;
			Clock::time_point at{};
			std::uint32_t     player = 0;
			bool              mention = false;
			bool              action = false;
			ChatChannels::Channel channel = ChatChannels::Channel::kAll;
			std::string       to;
			std::uint32_t     key = 0;  // ChatModeration::LineKey of the text as the server sent it
		};
		std::deque<Kept>                       entries;  // the same lines, for the chat box on the HUD
		ChatChannels::Channel                  sendChannel = ChatChannels::Channel::kAll;  // the chat box's open tab
		std::string                            lastWhisper;  // who whispered to us last, by name ("/r" answers them)
		std::map<std::uint32_t, Protocol::PlayerBadges> badges;  // what the server says shows beside each player's name
		// Who is typing a line, and when we last heard so; when we last told the server our player is.
		std::map<std::uint32_t, Clock::time_point> typingHeard;
		Clock::time_point                          typingSaid{};
		constexpr auto TYPING_SHOWN = std::chrono::seconds(4);
		constexpr auto TYPING_SAID_EVERY = std::chrono::seconds(3);
		// Players whose trade requests are declined unseen (BlockTrades), by name: an id is another player's after
		// they leave. Kept until the game is closed.
		std::set<std::string>                  tradeBlocked;
		std::vector<std::vector<std::uint8_t>> outgoing;
		std::optional<TradeView>               trade;
		std::optional<std::pair<std::uint32_t, std::uint32_t>> asked;
		// A party invite that waits for our answer: who invites, and when it came.
		std::optional<std::pair<std::string, Clock::time_point>> invited;
		// What our game took out for a commit, kept until the server gives the swap or our own back (or we give up).
		struct Taken
		{
			std::uint32_t                    tradeId = 0;
			std::uint32_t                    caps = 0;
			std::vector<Protocol::TradeItem> items;
			bool                             settled = false;  // a give came for it
			Clock::time_point                at{};
		};
		std::optional<Taken> taken;

		RE::PlayerCharacter* Player() { return RE::PlayerCharacter::GetSingleton(); }

		// Where our player stands outdoors (ChatFriends::Spot); world 0 indoors or with no player.
		ChatFriends::Spot OwnSpot()
		{
			const auto player = Player();
			const auto cell = player ? player->GetParentCell() : nullptr;
			if (!cell || cell->IsInterior() || !cell->worldSpace) {
				return {};
			}
			const auto at = player->data.location;
			if (!std::isfinite(at.x) || !std::isfinite(at.y)) {
				return {};
			}
			return { cell->worldSpace->GetFormID(), static_cast<std::int32_t>(std::clamp(at.x, -1.0e7f, 1.0e7f)), static_cast<std::int32_t>(std::clamp(at.y, -1.0e7f, 1.0e7f)) };
		}

		void Send(const Protocol::TradeMsg& a_msg) { outgoing.push_back(Protocol::Encode(a_msg, Protocol::MessageType::kTrade)); }

		// ---- whom we don't hear, /me, /roll, emotes named in a line, the chat log (ChatSocial) ----
		constexpr auto    IGNORED_FILE = "F4Multiplayer_ignored.txt";
		constexpr auto    CHAT_LOG_FILE = "F4Multiplayer_chat.txt";
		constexpr auto    CHAT_LOG_OLD = "F4Multiplayer_chat_old.txt";
		constexpr std::uintmax_t CHAT_LOG_MOST = 2 * 1024 * 1024;  // past this the file starts afresh, the old one kept once
		ChatSocial::Quiet quiet;
		bool              ignoredLoaded = false;
		bool              logChecked = false;

		std::filesystem::path Beside(const char* a_file)
		{
			const auto path = Config::Beside(a_file);
			return std::filesystem::path{ std::u8string{ path.begin(), path.end() } };
		}

		ChatSocial::Quiet& Quiet()
		{
			if (!ignoredLoaded) {
				ignoredLoaded = true;
				std::ifstream      in(Beside(IGNORED_FILE), std::ios::binary);
				std::ostringstream text;
				text << in.rdbuf();
				quiet.ignored = ChatSocial::ParseIgnored(text.str());
				REX::INFO("Online: {} ignored player(s) read", quiet.ignored.size());  // how many, never who
			}
			return quiet;
		}

		void SaveIgnored()
		{
			std::ofstream out(Beside(IGNORED_FILE), std::ios::binary | std::ios::trunc);
			out << ChatSocial::FormatIgnored(quiet.ignored);
			if (!out) {
				REX::WARN("Online: the ignore list could not be written to {}", IGNORED_FILE);
			}
		}

		// The friends list ("/friend amy"): names, kept in a file beside the ini as the ignore list is.
		constexpr auto        FRIENDS_FILE = "F4Multiplayer_friends.txt";
		std::set<std::string> friends;
		bool                  friendsLoaded = false;

		std::set<std::string>& Friends()
		{
			if (!friendsLoaded) {
				friendsLoaded = true;
				std::ifstream      in(Beside(FRIENDS_FILE), std::ios::binary);
				std::ostringstream text;
				text << in.rdbuf();
				friends = ChatSocial::ParseIgnored(text.str());  // the same file form: a name a line
				REX::INFO("Online: {} friend(s) read", friends.size());  // how many, never who
			}
			return friends;
		}

		void SaveFriends()
		{
			std::ofstream out(Beside(FRIENDS_FILE), std::ios::binary | std::ios::trunc);
			out << ChatSocial::FormatIgnored(friends);
			if (!out) {
				REX::WARN("Online: the friends list could not be written to {}", FRIENDS_FILE);
			}
		}

		// The chat log the player asked for (bChatLog): a file of their own beside the ini, never part of a bug report.
		void LogChat(const std::string& a_who, const std::string& a_text)
		{
			if (!Config::Get().chatLog) {
				return;
			}
			const auto path = Beside(CHAT_LOG_FILE);
			std::error_code ec;
			if (!std::exchange(logChecked, true) && std::filesystem::file_size(path, ec) > CHAT_LOG_MOST && !ec) {
				std::filesystem::rename(path, Beside(CHAT_LOG_OLD), ec);
			}
			const auto at = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
			std::tm    local{};
			if (localtime_s(&local, &at) != 0) {
				return;
			}
			std::ofstream out(path, std::ios::binary | std::ios::app);
			out << ChatSocial::LogLine(std::format("{:04}-{:02}-{:02} {:02}:{:02}", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min), a_who, a_text);
		}

		// When our player last typed a command for the server ("!daily"): its answer is shown whatever kinds of news
		// they left out.
		Clock::time_point askedAt{};

		// Whether a line of world news of this kind is left out (/chat events ... off).
		bool LeftOut(ChatEvents::Kind a_kind)
		{
			return ChatEvents::Hidden(Config::Get().chatEventsOff, a_kind) && Clock::now() - askedAt > std::chrono::seconds(3);
		}

		void Send(const std::string& a_text)
		{
			if (a_text.starts_with('!')) {
				askedAt = Clock::now();
			}
			outgoing.push_back(Protocol::Encode(Protocol::ChatLine{ 0, a_text.substr(0, Protocol::MAX_CHAT_LENGTH) }, Protocol::MessageType::kChat));
		}

		// A line for a channel: the server's command for it, a whisper with the number of the player it is to.
		void SendOn(ChatChannels::Channel a_channel, bool a_reply, const std::string& a_rest)
		{
			if (a_channel == ChatChannels::Channel::kAll) {
				if (!a_rest.empty()) {
					Send(a_rest);  // "/g hello": to everyone, whatever tab is open
				}
				return;
			}
			if (a_channel != ChatChannels::Channel::kWhisper) {
				if (a_rest.empty()) {
					Note(Text::Get("chat.channel_usage"));
				} else {
					Send(std::format("{} {}", ChatChannels::Command(a_channel), a_rest));
				}
				return;
			}
			std::vector<std::pair<std::uint32_t, std::string>> players;
			for (const auto& player : RemotePlayers::List()) {
				players.emplace_back(player.id, player.name);
			}
			if (a_reply && lastWhisper.empty()) {
				Note(Text::Get("chat.whisper_nobody"));
				return;
			}
			const auto whom = ChatChannels::Whom(a_reply ? lastWhisper + " " + a_rest : a_rest, players);
			if (!whom) {
				Note(Text::Get(a_reply ? "chat.whisper_gone" : "chat.whisper_usage"));
			} else if (!whom->text.empty()) {
				Send(std::format("{} {} {}", ChatChannels::Command(a_channel), whom->player, whom->text));
			}
		}

		// "/mute amy", "/ignore amy", "/me waves", "/roll 2d6": true when the line was one of these.
		bool Social(const std::string& a_text)
		{
			auto       parsed = ChatSocial::Parse(a_text);
			const auto named = [&](const char* a_key) { Note(Text::Format(a_key, { { "player", parsed.rest } })); };
			auto&      whom = Quiet();
			switch (parsed.kind) {
			case ChatSocial::Kind::kNone:
				return false;
			case ChatSocial::Kind::kUsage:
				Note(Text::Get("chat.social_usage"));
				break;
			case ChatSocial::Kind::kMute:
				whom.muted.insert(ChatSocial::Key(parsed.rest));
				named("chat.muted_self");
				break;
			case ChatSocial::Kind::kUnmute:
				whom.muted.erase(ChatSocial::Key(parsed.rest));
				named("chat.unmuted");
				break;
			case ChatSocial::Kind::kIgnore:
				if (whom.ignored.size() < ChatSocial::MAX_IGNORED) {
					whom.ignored.insert(ChatSocial::Key(parsed.rest));
					SaveIgnored();
				}
				named("chat.ignored");
				break;
			case ChatSocial::Kind::kUnignore:
				whom.ignored.erase(ChatSocial::Key(parsed.rest));
				whom.muted.erase(ChatSocial::Key(parsed.rest));
				SaveIgnored();
				named("chat.unignored");
				break;
			case ChatSocial::Kind::kIgnoreList: {
				std::string names;
				for (const auto& name : whom.ignored) {
					names += (names.empty() ? "" : ", ") + name;
				}
				Note(names.empty() ? Text::Get("chat.ignore_none") : Text::Format("chat.ignore_list", { { "names", names } }));
				break;
			}
			case ChatSocial::Kind::kMe:
				if (localId == 0) {
					Hud::Notify(Text::Get("party.not_in_session"));
				} else {
					Send("/me " + parsed.rest);  // as it is: every game shows it as an action (ChatSocial::ActionOf)
				}
				break;
			case ChatSocial::Kind::kRoll:
				if (const auto dice = ChatSocial::ParseDice(parsed.rest); !dice) {
					Note(Text::Get("chat.roll_usage"));
				} else if (localId == 0) {
					Hud::Notify(Text::Get("party.not_in_session"));
				} else {
					static std::mt19937   random{ std::random_device{}() };
					std::vector<unsigned> rolls;
					for (unsigned i = 0; i < dice->count; ++i) {
						rolls.push_back(std::uniform_int_distribution<unsigned>{ 1, dice->sides }(random));
					}
					Send(ChatSocial::RollLine(*dice, rolls));
				}
				break;
			}
			return true;
		}

		// "/friend amy", "/friends", "/item stim", "/loc", "/help": true when the line was one of these.
		bool Friendly(const std::string& a_text)
		{
			auto       parsed = ChatFriends::Parse(a_text);
			const auto named = [&](const char* a_key) { Note(Text::Format(a_key, { { "player", parsed.rest } })); };
			auto&      list = Friends();
			switch (parsed.kind) {
			case ChatFriends::Kind::kNone:
				return false;
			case ChatFriends::Kind::kUsage:
				Note(Text::Get("chat.friend_usage"));
				break;
			case ChatFriends::Kind::kFriend:
				if (list.size() < ChatFriends::MAX_FRIENDS) {
					list.insert(ChatSocial::Key(parsed.rest));
					SaveFriends();
				}
				named("chat.friend_added");
				break;
			case ChatFriends::Kind::kUnfriend:
				list.erase(ChatSocial::Key(parsed.rest));
				SaveFriends();
				named("chat.friend_removed");
				break;
			case ChatFriends::Kind::kList: {
				std::vector<std::string> here;
				for (const auto& player : RemotePlayers::List()) {
					here.push_back(player.name);
				}
				const auto listed = ChatFriends::List(list, here);
				if (list.empty()) {
					Note(Text::Get("chat.friend_none"));
				} else {
					Note(Text::Format("chat.friend_list", { { "online", listed.online.empty() ? std::string{ "-" } : ChatFriends::Joined(listed.online) },
						{ "offline", listed.offline.empty() ? std::string{ "-" } : ChatFriends::Joined(listed.offline) } }));
				}
				break;
			}
			case ChatFriends::Kind::kItem: {
				const auto               carried = Tradables();
				std::vector<std::string> names;
				for (const auto& item : carried) {
					names.push_back(item.name);
				}
				if (localId == 0) {
					Hud::Notify(Text::Get("party.not_in_session"));
				} else if (const auto found = ChatFriends::FindItem(names, parsed.rest)) {
					// What one of it weighs and is worth, where the game keeps those for the item.
					const auto form = RE::TESForm::GetFormByID(carried[*found].base);
					const auto weight = form ? form->As<RE::TESWeightForm>() : nullptr;
					const auto value = form ? form->As<RE::TESValueForm>() : nullptr;
					Send(ChatFriends::ItemLine(carried[*found].name, carried[*found].count, weight ? std::optional{ weight->GetFormWeight() } : std::nullopt,
						value ? std::optional{ value->GetFormValue() } : std::nullopt));
				} else {
					Note(Text::Get("chat.item_none"));
				}
				break;
			}
			case ChatFriends::Kind::kLocation: {
				const auto  player = Player();
				const auto  location = player ? player->currentLocation : nullptr;
				const char* place = location ? location->GetFullName() : nullptr;
				if (localId == 0) {
					Hud::Notify(Text::Get("party.not_in_session"));
				} else if (place && *place) {
					Send(ChatFriends::LocationLine(place, OwnSpot()));
				} else {
					Note(Text::Get("chat.loc_none"));
				}
				break;
			}
			case ChatFriends::Kind::kHelp:
				ChatHud::ShowHelp();
				break;
			}
			return true;
		}

		// An emote named in a line we sent (":cheer:"): ours to play (point, cheer, clap), or the server's to say (":wave:").
		void EmoteNamed(const std::string& a_text)
		{
			constexpr std::array<std::string_view, 12> KNOWN{ "point", "cheer", "clap", "wave", "dance", "salute", "laugh", "bow", "shrug", "thumbsup", "facepalm", "sit" };
			const auto word = ChatSocial::EmoteIn(a_text, KNOWN);
			if (!word) {
				return;
			}
			if (*word == "point" || *word == "cheer" || *word == "clap") {
				Party::PlayEmote(*word == "point" ? Protocol::ShotAction::kPoint : *word == "cheer" ? Protocol::ShotAction::kCheer : Protocol::ShotAction::kClap);
			}
			if (*word != "point" && *word != "clap") {
				Send("!" + *word);  // the server's emote line: "* amy waves."
			}
		}

		std::string NameOf(std::uint32_t a_player)
		{
			if (a_player == localId) {
				return Text::Get("online.you");
			}
			auto name = RemotePlayers::NameOf(a_player);
			return name.empty() ? std::format("#{}", a_player) : name;
		}

		bool Featured(const RE::TESForm* a_form)
		{
			const auto keywords = a_form ? a_form->As<RE::BGSKeywordForm>() : nullptr;
			return keywords && keywords->HasKeywordID(FEATURED_ITEM_KEYWORD);
		}

		// A form that trades: of the game or its add-ons (the same id in every game), and a plain stackable kind.
		bool TradesAs(const RE::TESForm* a_form)
		{
			if (!a_form || a_form->GetFormID() == CAPS || (a_form->GetFormID() >> 24) > 0x06 || Featured(a_form)) {
				return false;
			}
			const auto type = a_form->GetFormType();
			return type == RE::ENUM_FORM_ID::kMISC || type == RE::ENUM_FORM_ID::kAMMO || type == RE::ENUM_FORM_ID::kALCH;
		}

		std::uint32_t CountOf(std::uint32_t a_base)
		{
			const auto    player = Player();
			const auto    form = RE::TESForm::GetFormByID(a_base);
			std::uint32_t count = 0;
			if (player && form) {
				player->GetItemCount(count, form, false);
			}
			return count;
		}

		void Remove(std::uint32_t a_base, std::uint32_t a_count)
		{
			const auto player = Player();
			const auto form = RE::TESForm::GetFormByID(a_base);
			const auto object = form ? form->As<RE::TESBoundObject>() : nullptr;
			if (!player || !object || a_count == 0) {
				return;
			}
			RE::TESObjectREFR::RemoveItemData data{ object, static_cast<std::int32_t>(a_count) };
			player->RemoveItem(data);
		}

		void Add(std::uint32_t a_base, std::uint32_t a_count)
		{
			const auto player = Player();
			const auto form = RE::TESForm::GetFormByID(a_base);
			const auto object = form ? form->As<RE::TESBoundObject>() : nullptr;
			if (a_count == 0) {
				return;  // nothing to give (a trade without caps gives 0 caps): not worth a warning
			}
			if (!player || !object) {
				REX::WARN("Online: could not give {} of {:08X} (no such item here)", a_count, a_base);
				return;
			}
			player->AddObjectToContainer(object, nullptr, static_cast<std::int32_t>(a_count), nullptr, RE::ITEM_REMOVE_REASON::kNone);
		}

		// The take: all of it or nothing.
		bool TakeOut(std::uint32_t a_caps, const std::vector<Protocol::TradeItem>& a_items)
		{
			if (CountOf(CAPS) < a_caps) {
				return false;
			}
			for (const auto& item : a_items) {
				const auto form = RE::TESForm::GetFormByID(item.base);
				if (!TradesAs(form) || CountOf(item.base) < item.count) {
					return false;
				}
			}
			Remove(CAPS, a_caps);
			for (const auto& item : a_items) {
				Remove(item.base, item.count);
			}
			return true;
		}

		void PutIn(std::uint32_t a_caps, const std::vector<Protocol::TradeItem>& a_items)
		{
			Add(CAPS, a_caps);
			for (const auto& item : a_items) {
				Add(item.base, item.count);
			}
		}

		void GiveBackTaken(std::string_view a_why)
		{
			if (taken && !taken->settled) {
				REX::INFO("Online: trade {}: our offer given back ({})", taken->tradeId, a_why);
				PutIn(taken->caps, taken->items);
			}
			taken.reset();
		}

		std::string EndText(std::uint8_t a_reason)
		{
			switch (static_cast<Protocol::TradeEnd>(a_reason)) {
			case Protocol::TradeEnd::kLeft:
				return "online.trade_end_left";
			case Protocol::TradeEnd::kBusy:
				return "online.trade_end_busy";
			case Protocol::TradeEnd::kShort:
				return "online.trade_end_short";
			case Protocol::TradeEnd::kTimeout:
				return "online.trade_end_timeout";
			default:
				return "online.trade_end_cancelled";
			}
		}
	}

	void SetLocalPlayer(std::uint32_t a_id)
	{
		if (a_id == 0) {
			GiveBackTaken("left the session");
			trade.reset();
			asked.reset();
			invited.reset();
			lastWhisper.clear();
			badges.clear();
			typingHeard.clear();
		}
		localId = a_id;
		++serial;
	}

	void SendChat(const std::string& a_text)
	{
		if (ChatHud::Command(a_text) || Social(a_text) || Friendly(a_text) || Extras::Command(a_text)) {
			return;  // Fallout 4 Online 0.4.0: a /command
		}
		if (localId == 0) {
			Hud::Notify(Text::Get("party.not_in_session"));
			return;
		}
		if (a_text.find_first_not_of(' ') == std::string::npos) {
			return;
		}
		// "/p hello", "/w amy hello", "/r hello": a line for one channel. Else a plain line goes to the open tab's.
		if (const auto typed = ChatChannels::Parse(a_text)) {
			SendOn(typed->channel, typed->reply, typed->rest);
			return;
		}
		if (sendChannel != ChatChannels::Channel::kAll && a_text[0] != '!' && a_text[0] != '/') {
			SendOn(sendChannel, sendChannel == ChatChannels::Channel::kWhisper, a_text);
			return;
		}
		Send(a_text);
		if (a_text[0] != '!') {
			EmoteNamed(a_text);
		}
	}

	void SetChannel(ChatChannels::Channel a_channel)
	{
		sendChannel = a_channel;
	}

	void ApplyBadges(const Protocol::PlayerBadges& a_badges)
	{
		if (a_badges.flags == 0 && a_badges.tag.empty() && a_badges.title.empty()) {
			badges.erase(a_badges.playerId);
		} else {
			badges[a_badges.playerId] = a_badges;
		}
		++serial;  // the chat box and the players list show it
	}

	void ApplyTyping(const Protocol::ChatWho& a_who)
	{
		if (a_who.playerId == 0 || a_who.playerId == localId || Quiet().Hides(RemotePlayers::NameOf(a_who.playerId))) {
			return;
		}
		typingHeard[a_who.playerId] = Clock::now();
	}

	void ApplyRemove(const Protocol::ChatWho& a_who)
	{
		// The dialog's list and the chat box's lines go together, one of each for a line.
		for (std::size_t i = entries.size(); i-- > 0;) {
			if (a_who.playerId != 0 && entries[i].player == a_who.playerId) {
				entries.erase(entries.begin() + static_cast<std::ptrdiff_t>(i));
				if (i < chat.size()) {
					chat.erase(chat.begin() + static_cast<std::ptrdiff_t>(i));
				}
			}
		}
		++serial;
	}

	void ApplyRemoveLine(const Protocol::ChatLineGone& a_gone)
	{
		for (std::size_t i = entries.size(); i-- > 0;) {
			if (entries[i].player == a_gone.playerId && entries[i].key == a_gone.line) {
				entries.erase(entries.begin() + static_cast<std::ptrdiff_t>(i));
				if (i < chat.size()) {
					chat.erase(chat.begin() + static_cast<std::ptrdiff_t>(i));
				}
			}
		}
		++serial;
	}

	void Typing()
	{
		const auto now = Clock::now();
		if (localId == 0 || now - typingSaid < TYPING_SAID_EVERY) {
			return;
		}
		typingSaid = now;
		outgoing.push_back(Protocol::Encode(Protocol::ChatWho{ 0 }, Protocol::MessageType::kChatTyping));
	}

	std::vector<std::string> TypingNow()
	{
		std::vector<std::string> names;
		const auto               now = Clock::now();
		std::erase_if(typingHeard, [&](const auto& a_entry) { return now - a_entry.second >= TYPING_SHOWN; });
		for (const auto& [id, at] : typingHeard) {
			if (auto name = RemotePlayers::NameOf(id); !name.empty()) {
				names.push_back(std::move(name));
			}
		}
		return names;
	}

	bool IsAdmin()
	{
		const auto mine = badges.find(localId);
		return localId != 0 && mine != badges.end() && (mine->second.flags & ChatBadges::kAdmin) != 0;
	}

	std::uint32_t LocalId()
	{
		return localId;
	}

	ChatBadges::Badge BadgeOf(std::uint32_t a_player)
	{
		ChatBadges::Badge badge;
		if (const auto known = badges.find(a_player); known != badges.end()) {
			badge.admin = (known->second.flags & ChatBadges::kAdmin) != 0;
			badge.wanted = (known->second.flags & ChatBadges::kWanted) != 0;
			badge.lfg = (known->second.flags & ChatBadges::kLfg) != 0;
			badge.tag = known->second.tag;
			badge.title = known->second.title;
		}
		if (a_player == localId) {
			if (const auto self = Player()) {
				badge.level = static_cast<std::uint16_t>((std::max)(self->GetLevel(), std::int16_t{ 0 }));
			}
		} else {
			badge.level = Party::LevelOf(a_player);
			badge.party = QuestSync::InParty(a_player);
		}
		return badge;
	}

	void ApplyTagged(const Protocol::ChatTagged& a_line)
	{
		const auto channel = ChatChannels::FromWire(a_line.channel);
		if (channel == ChatChannels::Channel::kAll) {
			ApplyChat({ a_line.playerId, a_line.text });  // a channel this build doesn't know: plain talk
			return;
		}
		const bool server = a_line.playerId == 0;
		const bool self = !server && a_line.playerId == localId;
		// A friend coming or going is always shown, and marked as a line that names us is.
		const auto came = channel == ChatChannels::Channel::kEvent && ChatEvents::FromWire(a_line.kind) == ChatEvents::Kind::kJoin ? ChatFriends::CameOrWent(a_line.text) : std::nullopt;
		const bool friendNews = came && ChatFriends::Has(Friends(), came->name);
		if (channel == ChatChannels::Channel::kEvent && !friendNews && LeftOut(ChatEvents::FromWire(a_line.kind))) {
			return;  // a kind of world news our player turned off
		}
		const auto name = server ? std::string{} : RemotePlayers::NameOf(a_line.playerId);
		if (!server && !self && Quiet().Hides(name)) {
			return;  // muted or ignored: on any channel
		}
		const bool whisper = channel == ChatChannels::Channel::kWhisper;
		const auto who = server ? Text::Get("online.server") : NameOf(a_line.playerId);
		const auto to = whisper && self ? NameOf(a_line.toId) : std::string{};
		if (whisper && !self && !name.empty()) {
			lastWhisper = name;
		}
		// The dialog's list and the log say the channel in words; the chat box colors it (ChatHudRules).
		const auto label = whisper ? (self ? Text::Format("chat.whisper_to", { { "player", to } }) : Text::Format("chat.whisper_from", { { "player", who } }))
								   : channel == ChatChannels::Channel::kParty ? Text::Get("chat.label_party") + " " + who + ":"
								   : channel == ChatChannels::Channel::kClan ? Text::Get("chat.label_clan") + " " + who + ":"
								   : channel == ChatChannels::Channel::kTrade ? Text::Get("chat.label_trade") + " " + who + ":"
								   : who + ":";
		// A "/loc" line's mark of where they stand becomes how far and which way that is from our player.
		auto heard = a_line.text;
		if (const auto spot = server ? std::nullopt : ChatFriends::TakeSpot(heard); spot && !self) {
			heard += " " + ChatFriends::Away(OwnSpot(), *spot);
		}
		const auto line = label + " " + heard;
		chat.push_back(line);
		LogChat(label.substr(0, label.size() - 1), heard);
		const bool mention = friendNews || (!server && !self && !whisper && ChatNotices::Mentions(heard, Session::OwnName()));
		entries.push_back({ who, heard, server, Clock::now(), a_line.playerId, mention, false, channel, to, ChatModeration::LineKey(a_line.text) });
		while (chat.size() > CHAT_KEPT) {
			chat.pop_front();
			entries.pop_front();
		}
		++serial;
		ChatHud::Heard(server, self, mention, whisper);
		if (!ChatHud::Working()) {
			Hud::Notify(line);
		}
	}

	void ApplyChat(const Protocol::ChatLine& a_line)
	{
		if (a_line.playerId == 0 && Karma::OnServerLine(a_line.text)) {
			return;  // Fallout 4 Online karma: a line for our game alone, never shown
		}
		const bool server = a_line.playerId == 0;
		const bool self = !server && a_line.playerId == localId;
		// World news the server writes as its own talk ("[Event] ...", "[Daily] ..."): on the event channel, and left
		// out when our player turned its kind off.
		const auto news = server ? ChatEvents::KindOfLine(a_line.text) : ChatEvents::Kind::kNone;
		if (news != ChatEvents::Kind::kNone && LeftOut(news)) {
			return;
		}
		// A party invite: the chat box shows it with its buttons instead of the server's line (which says what to type).
		if (const auto inviter = server ? PartyInvite::InviterOf(a_line.text) : std::nullopt) {
			if (Quiet().Hides(*inviter)) {
				return;
			}
			if (ChatHud::Working()) {
				invited = std::pair{ *inviter, Clock::now() };
				++serial;
				ChatHud::Heard(false, false, true);
				return;
			}
		}
		if (!server && !self && Quiet().Hides(RemotePlayers::NameOf(a_line.playerId))) {
			return;  // muted or ignored: not shown, not heard, not logged
		}
		typingHeard.erase(a_line.playerId);  // their line is here
		const auto who = server ? Text::Get("online.server") : NameOf(a_line.playerId);
		// "/me waves" from any player is shown as what they did: "* amy waves".
		// The clan tag and title the server writes before a line show beside the name instead (ChatBadges).
		const auto known = server ? badges.end() : badges.find(a_line.playerId);
		auto       said = known != badges.end() ? ChatBadges::Strip(a_line.text, known->second.tag, known->second.title) : a_line.text;
		// A "/loc" line's mark of where they stand becomes how far and which way that is from our player.
		if (const auto spot = server ? std::nullopt : ChatFriends::TakeSpot(said); spot && !self) {
			said += " " + ChatFriends::Away(OwnSpot(), *spot);
		}
		const auto action = server ? std::nullopt : ChatSocial::ActionOf(said);
		const auto text = action ? *action : said;
		auto       line = action ? std::format("* {} {}", who, text) : std::format("{}: {}", who, text);
		chat.push_back(line);
		LogChat(action ? "* " + who : who, text);
		const bool mention = !server && !self && ChatNotices::Mentions(text, Session::OwnName());
		entries.push_back({ who, text, server, Clock::now(), a_line.playerId, mention, action.has_value(),
			news != ChatEvents::Kind::kNone ? ChatChannels::Channel::kEvent : ChatChannels::Channel::kAll, {}, ChatModeration::LineKey(a_line.text) });
		while (chat.size() > CHAT_KEPT) {
			chat.pop_front();
			entries.pop_front();
		}
		++serial;
		ChatHud::Heard(server, self, mention);
		// The chat box in the bottom-left corner shows it. Only where that box can't be drawn does it go to the HUD's
		// own message list at the top left, as every line once did.
		if (!ChatHud::Working()) {
			Hud::Notify(line);
		}
	}

	void Note(const std::string& a_text)
	{
		// In the chat box where there is one (in a session, on a HUD that draws it); else the HUD's own messages.
		if (localId == 0 || !ChatHud::Working()) {
			Hud::Notify(a_text);
			return;
		}
		const auto who = Text::Get("chat.note");
		chat.push_back(std::format("{}: {}", who, a_text));
		entries.push_back({ who, a_text, true, Clock::now(), 0 });
		while (chat.size() > CHAT_KEPT) {
			chat.pop_front();
			entries.pop_front();
		}
		++serial;
	}

	std::vector<ChatEntry> ChatEntries()
	{
		const auto             now = Clock::now();
		std::vector<ChatEntry> list;
		for (const auto& entry : entries) {
			list.push_back({ entry.who, entry.text, entry.server, std::chrono::duration<double>(now - entry.at).count(), entry.player, entry.player != 0 && entry.player == localId, entry.mention, entry.action, entry.channel, entry.to, entry.player != 0 ? BadgeOf(entry.player) : ChatBadges::Badge{}, entry.key });
		}
		return list;
	}

	std::vector<std::string> RecentChat()
	{
		return { chat.begin(), chat.end() };
	}

	std::vector<Tradable> Tradables()
	{
		std::vector<Tradable> out;
		const auto            player = Player();
		const auto            list = player ? player->inventoryList : nullptr;
		if (!list) {
			return out;
		}
		RE::BSAutoReadLock l{ list->rwLock };
		for (auto& item : list->data) {
			if (!TradesAs(item.object)) {
				continue;
			}
			std::uint32_t count = 0;
			for (auto stack = item.stackData.get(); stack; stack = stack->nextStack.get()) {
				count += stack->count;
			}
			if (count > 0) {
				out.push_back({ item.object->GetFormID(), ItemName(item.object->GetFormID()), count });
			}
		}
		std::ranges::sort(out, [](const Tradable& a_l, const Tradable& a_r) { return a_l.name < a_r.name; });
		return out;
	}

	std::uint32_t Caps()
	{
		return CountOf(CAPS);
	}

	std::uint32_t Count(std::uint32_t a_base)
	{
		return CountOf(a_base);
	}

	std::string ItemName(std::uint32_t a_base)
	{
		const auto  form = RE::TESForm::GetFormByID(a_base);
		const auto  full = form ? form->As<RE::TESFullName>() : nullptr;
		const char* name = full ? full->GetFullName() : nullptr;
		return name && *name ? std::string{ name } : std::format("{:08X}", a_base);
	}

	std::optional<TradeView> Trade()
	{
		return trade;
	}

	std::optional<std::pair<std::uint32_t, std::uint32_t>> Asked()
	{
		return asked;
	}

	void RequestTrade(std::uint32_t a_other)
	{
		if (localId == 0 || trade || taken) {
			return;
		}
		Protocol::TradeMsg msg;
		msg.op = Protocol::TradeOp::kRequest;
		msg.otherId = a_other;
		Send(msg);
		Hud::Notify(Text::Format("online.trade_asking", { { "player", NameOf(a_other) } }));
	}

	void AnswerAsked(bool a_accept)
	{
		if (!asked) {
			return;
		}
		Protocol::TradeMsg msg;
		msg.op = a_accept ? Protocol::TradeOp::kAccept : Protocol::TradeOp::kDecline;
		msg.tradeId = asked->first;
		Send(msg);
		asked.reset();
		++serial;
	}

	std::optional<std::string> Invited()
	{
		if (invited && std::chrono::duration<double>(Clock::now() - invited->second).count() >= PartyInvite::SECONDS) {
			invited.reset();
		}
		return invited ? std::optional{ invited->first } : std::nullopt;
	}

	void AnswerInvite(bool a_accept)
	{
		if (!invited) {
			return;
		}
		invited.reset();
		++serial;
		if (a_accept && localId != 0) {
			Send("!party accept");
		}
	}

	void BlockTrades(std::uint32_t a_other)
	{
		const auto name = RemotePlayers::NameOf(a_other);
		if (a_other == 0 || a_other == localId || name.empty()) {
			return;
		}
		tradeBlocked.insert(name);
		if (asked && asked->second == a_other) {
			AnswerAsked(false);
		}
		Hud::Notify(Text::Format("chat.trade_blocked", { { "player", name } }));
	}

	std::string PlayerName(std::uint32_t a_player)
	{
		return NameOf(a_player);
	}

	void Offer(std::uint32_t a_caps, std::vector<Protocol::TradeItem> a_items)
	{
		if (!trade || !trade->open || trade->committing) {
			return;
		}
		Protocol::TradeMsg msg;
		msg.op = Protocol::TradeOp::kOffer;
		msg.tradeId = trade->tradeId;
		msg.caps = (std::min)(a_caps, Caps());
		if (a_items.size() > Protocol::MAX_TRADE_ITEMS) {
			a_items.resize(Protocol::MAX_TRADE_ITEMS);
		}
		msg.mine = std::move(a_items);
		Send(msg);
	}

	void Confirm()
	{
		if (!trade || !trade->open || trade->committing) {
			return;
		}
		Protocol::TradeMsg msg;
		msg.op = Protocol::TradeOp::kConfirm;
		msg.tradeId = trade->tradeId;
		Send(msg);
	}

	void Cancel()
	{
		if (!trade || trade->committing) {
			return;
		}
		Protocol::TradeMsg msg;
		msg.op = Protocol::TradeOp::kCancel;
		msg.tradeId = trade->tradeId;
		Send(msg);
	}

	void ApplyTrade(const Protocol::TradeMsg& a_msg)
	{
		using Protocol::TradeOp;
		++serial;
		switch (a_msg.op) {
		case TradeOp::kAsked:
			asked = std::pair{ a_msg.tradeId, a_msg.otherId };
			if (tradeBlocked.contains(RemotePlayers::NameOf(a_msg.otherId)) || Quiet().Hides(RemotePlayers::NameOf(a_msg.otherId))) {
				AnswerAsked(false);  // blocked: declined, and nothing shown
			} else if (!ChatHud::Working()) {
				// The chat box shows the request over the talk, with its answers. Without the box, the HUD's messages.
				Hud::Notify(Text::Format("online.trade_asked", { { "player", NameOf(a_msg.otherId) } }));
			}
			break;
		case TradeOp::kState:
			if (!trade || trade->tradeId != a_msg.tradeId) {
				trade = TradeView{};
				trade->tradeId = a_msg.tradeId;
			}
			trade->otherId = a_msg.otherId;
			trade->open = (a_msg.flags & Protocol::TradeMsg::kOk) != 0;
			trade->caps = a_msg.caps;
			trade->mine = a_msg.mine;
			trade->theirCaps = a_msg.theirCaps;
			trade->theirs = a_msg.theirs;
			trade->mineConfirmed = (a_msg.flags & Protocol::TradeMsg::kMineConfirmed) != 0;
			trade->theirsConfirmed = (a_msg.flags & Protocol::TradeMsg::kTheirsConfirmed) != 0;
			break;
		case TradeOp::kTake:
			{
				Protocol::TradeMsg answer;
				answer.op = TradeOp::kTaken;
				answer.tradeId = a_msg.tradeId;
				if (!taken && TakeOut(a_msg.caps, a_msg.mine)) {
					taken = Taken{ a_msg.tradeId, a_msg.caps, a_msg.mine, false, Clock::now() };
					answer.flags = Protocol::TradeMsg::kOk;
				}
				REX::INFO("Online: trade {}: our offer {}", a_msg.tradeId, answer.flags ? "taken out" : "was not all there");
				if (trade) {
					trade->committing = true;
				}
				Send(answer);
			}
			break;
		case TradeOp::kGive:
			PutIn(a_msg.caps, a_msg.mine);
			if (taken && taken->tradeId == a_msg.tradeId) {
				taken->settled = true;
			}
			break;
		case TradeOp::kDone:
			taken.reset();
			trade.reset();
			Hud::Notify(Text::Format("online.trade_done", { { "player", NameOf(a_msg.otherId) } }));
			break;
		case TradeOp::kCancelled:
			if (taken && taken->tradeId == a_msg.tradeId) {
				GiveBackTaken("the trade was cancelled");
			}
			if (trade && (trade->tradeId == a_msg.tradeId || a_msg.tradeId == 0)) {
				trade.reset();
			}
			if (asked && asked->first == a_msg.tradeId) {
				asked.reset();
			}
			Hud::Notify(Text::Format(EndText(a_msg.reason), { { "player", NameOf(a_msg.otherId) } }));
			break;
		default:
			break;
		}
	}

	std::uint32_t Serial()
	{
		return serial;
	}

	void Frame()
	{
		if (taken && !taken->settled && Clock::now() - taken->at >= COMMIT_GIVE_UP) {
			GiveBackTaken("no word from the server");
			trade.reset();
			++serial;
		}
	}

	std::vector<std::vector<std::uint8_t>> TakeOutgoing()
	{
		return std::exchange(outgoing, {});
	}
}
