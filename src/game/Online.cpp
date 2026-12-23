#include "game/Online.h"
#include "game/ChatHud.h"
#include "game/ChatNotices.h"
#include "game/Extras.h"

#include "game/Hud.h"
#include "game/Karma.h"
#include "game/RemotePlayers.h"
#include "net/Session.h"
#include "Text.h"

#include <deque>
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
		};
		std::deque<Kept>                       entries;  // the same lines, for the chat box on the HUD
		// Players whose trade requests are declined unseen (BlockTrades), by name: an id is another player's after
		// they leave. Kept until the game is closed.
		std::set<std::string>                  tradeBlocked;
		std::vector<std::vector<std::uint8_t>> outgoing;
		std::optional<TradeView>               trade;
		std::optional<std::pair<std::uint32_t, std::uint32_t>> asked;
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

		void Send(const Protocol::TradeMsg& a_msg) { outgoing.push_back(Protocol::Encode(a_msg, Protocol::MessageType::kTrade)); }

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
		}
		localId = a_id;
		++serial;
	}

	void SendChat(const std::string& a_text)
	{
		if (ChatHud::Command(a_text) || Extras::Command(a_text)) {
			return;  // Fallout 4 Online 0.4.0: a /command
		}
		if (localId == 0) {
			Hud::Notify(Text::Get("party.not_in_session"));
			return;
		}
		if (a_text.find_first_not_of(' ') == std::string::npos) {
			return;
		}
		outgoing.push_back(Protocol::Encode(Protocol::ChatLine{ 0, a_text.substr(0, Protocol::MAX_CHAT_LENGTH) }, Protocol::MessageType::kChat));
	}

	void ApplyChat(const Protocol::ChatLine& a_line)
	{
		if (a_line.playerId == 0 && Karma::OnServerLine(a_line.text)) {
			return;  // Fallout 4 Online karma: a line for our game alone, never shown
		}
		const auto who = a_line.playerId == 0 ? Text::Get("online.server") : NameOf(a_line.playerId);
		auto       line = std::format("{}: {}", who, a_line.text);
		chat.push_back(line);
		const bool server = a_line.playerId == 0;
		const bool self = !server && a_line.playerId == localId;
		const bool mention = !server && !self && ChatNotices::Mentions(a_line.text, Session::OwnName());
		entries.push_back({ who, a_line.text, server, Clock::now(), a_line.playerId, mention });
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
			list.push_back({ entry.who, entry.text, entry.server, std::chrono::duration<double>(now - entry.at).count(), entry.player, entry.player != 0 && entry.player == localId, entry.mention });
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
			if (tradeBlocked.contains(RemotePlayers::NameOf(a_msg.otherId))) {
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
