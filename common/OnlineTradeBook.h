#pragma once

// Fallout 4 Online: trades between two players, as the server runs them. Free of the game and of the network: each call
// returns the messages to send (to whom, what), so tests/TradeBookTests.cpp runs all of it.
//
// A trade: A asks B (kRequest), B accepts (kAccept) or declines. Both put in an offer (kOffer: caps and plain items) as
// often as they like; any change clears both confirmations. When both have confirmed (kConfirm) the commit starts: each
// game is told to take its own offer out (kTake) and answers kTaken with ok or not. Only when both took theirs is each
// given the other's (kGive). If one could not (or did not answer in time, or left), whoever did take theirs out is given
// it back: nothing is made and nothing is lost. A player trades with one other player at a time.

#include "Protocol.h"

#include <chrono>
#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace OnlineTradeBook
{
	using Clock = std::chrono::steady_clock;
	inline constexpr auto ASK_WAIT = std::chrono::seconds{ 30 };     // an unanswered request ends
	inline constexpr auto OPEN_WAIT = std::chrono::minutes{ 10 };    // a trade nobody touches ends
	inline constexpr auto COMMIT_WAIT = std::chrono::seconds{ 10 };  // a game that doesn't answer kTake counts as short

	struct Out
	{
		std::uint32_t      to = 0;
		Protocol::TradeMsg msg;
	};

	class Book
	{
	public:
		enum class Stage
		{
			kAsked,
			kOpen,
			kTaking,
		};

		struct Side
		{
			std::uint32_t                    player = 0;
			std::uint32_t                    caps = 0;
			std::vector<Protocol::TradeItem> items;
			bool                             confirmed = false;
			std::optional<bool>              taken;  // kTaking: its answer
		};

		struct Trade
		{
			std::uint32_t     id = 0;
			Stage             stage = Stage::kAsked;
			Side              sides[2];
			Clock::time_point touched{};
		};

		// A message from player a_from. a_known: whether a player id is in the session (for kRequest's otherId).
		template <class Known>
		std::vector<Out> Handle(std::uint32_t a_from, const Protocol::TradeMsg& a_msg, Clock::time_point a_now, Known&& a_known)
		{
			using Protocol::TradeOp;
			std::vector<Out> out;
			if (a_msg.op == TradeOp::kRequest) {
				const auto other = a_msg.otherId;
				if (other == 0 || other == a_from || !a_known(other)) {
					return out;
				}
				if (Of(a_from) || Of(other)) {
					out.push_back(Ended(a_from, 0, other, Protocol::TradeEnd::kBusy));
					return out;
				}
				Trade trade;
				trade.id = ++lastId;
				trade.sides[0].player = a_from;
				trade.sides[1].player = other;
				trade.touched = a_now;
				trades[trade.id] = trade;
				Protocol::TradeMsg asked;
				asked.op = TradeOp::kAsked;
				asked.tradeId = trade.id;
				asked.otherId = a_from;
				out.push_back({ other, asked });
				out.push_back(StateFor(trades[trade.id], 0));
				return out;
			}
			const auto it = trades.find(a_msg.tradeId);
			if (it == trades.end()) {
				return out;
			}
			auto&      trade = it->second;
			const auto side = SideOf(trade, a_from);
			if (side < 0) {
				return out;
			}
			trade.touched = a_now;
			switch (a_msg.op) {
			case TradeOp::kAccept:
				if (trade.stage == Stage::kAsked && side == 1) {
					trade.stage = Stage::kOpen;
					States(trade, out);
				}
				break;
			case TradeOp::kDecline:
			case TradeOp::kCancel:
				if (trade.stage != Stage::kTaking) {
					EndAll(trade, Protocol::TradeEnd::kCancelled, out);
					trades.erase(it);
				}
				break;
			case TradeOp::kOffer:
				if (trade.stage == Stage::kOpen) {
					auto& mine = trade.sides[side];
					mine.caps = (std::min)(a_msg.caps, Protocol::MAX_TRADE_CAPS);
					mine.items = Merged(a_msg.mine);
					trade.sides[0].confirmed = trade.sides[1].confirmed = false;
					States(trade, out);
				}
				break;
			case TradeOp::kConfirm:
				if (trade.stage == Stage::kOpen) {
					trade.sides[side].confirmed = true;
					if (trade.sides[0].confirmed && trade.sides[1].confirmed) {
						trade.stage = Stage::kTaking;
						for (int i = 0; i < 2; ++i) {
							out.push_back({ trade.sides[i].player, Step(trade, Protocol::TradeOp::kTake, trade.sides[i]) });
						}
					} else {
						States(trade, out);
					}
				}
				break;
			case TradeOp::kTaken:
				if (trade.stage == Stage::kTaking && !trade.sides[side].taken) {
					trade.sides[side].taken = (a_msg.flags & Protocol::TradeMsg::kOk) != 0;
					if (trade.sides[0].taken && trade.sides[1].taken) {
						Settle(trade, out);
						trades.erase(it);
					}
				}
				break;
			default:
				break;
			}
			return out;
		}

		// A player left the session: their trade ends (a commit under way is settled with their side as not taken).
		std::vector<Out> Left(std::uint32_t a_player)
		{
			std::vector<Out> out;
			for (auto it = trades.begin(); it != trades.end();) {
				const auto side = SideOf(it->second, a_player);
				if (side < 0) {
					++it;
					continue;
				}
				auto& trade = it->second;
				if (trade.stage == Stage::kTaking) {
					// What they took out of their own game stays out: their game is gone from the session, and nothing of
					// theirs was given to anyone. The one who stays gets theirs back.
					trade.sides[side].taken = false;
					if (!trade.sides[1 - side].taken) {
						trade.sides[1 - side].taken = false;  // not answered yet: if it answers later there is no trade to answer
					}
					Settle(trade, out, Protocol::TradeEnd::kLeft, a_player);
				} else {
					out.push_back(Ended(trade.sides[1 - side].player, trade.id, a_player, Protocol::TradeEnd::kLeft));
				}
				it = trades.erase(it);
			}
			return out;
		}

		// Ends what waited too long. Every tick.
		std::vector<Out> Tick(Clock::time_point a_now)
		{
			std::vector<Out> out;
			for (auto it = trades.begin(); it != trades.end();) {
				auto&      trade = it->second;
				const auto wait = trade.stage == Stage::kAsked ? ASK_WAIT : trade.stage == Stage::kTaking ? COMMIT_WAIT : OPEN_WAIT;
				if (a_now - trade.touched < wait) {
					++it;
					continue;
				}
				if (trade.stage == Stage::kTaking) {
					// Whoever has not answered counts as not taken. A late kTaken (ok) finds no trade: that game is then
					// told nothing more, so it gives its own offer back itself (src/game/Online.cpp: a take unanswered by
					// a give or a cancel within the wait is undone).
					for (auto& side : trade.sides) {
						if (!side.taken) {
							side.taken = false;
						}
					}
					Settle(trade, out, Protocol::TradeEnd::kTimeout);
				} else {
					EndAll(trade, Protocol::TradeEnd::kTimeout, out);
				}
				it = trades.erase(it);
			}
			return out;
		}

		[[nodiscard]] std::size_t Count() const { return trades.size(); }
		[[nodiscard]] const Trade* Find(std::uint32_t a_id) const
		{
			const auto it = trades.find(a_id);
			return it == trades.end() ? nullptr : &it->second;
		}

	private:
		static int SideOf(const Trade& a_trade, std::uint32_t a_player)
		{
			return a_trade.sides[0].player == a_player ? 0 : a_trade.sides[1].player == a_player ? 1 : -1;
		}

		const Trade* Of(std::uint32_t a_player) const
		{
			for (const auto& [id, trade] : trades) {
				if (SideOf(trade, a_player) >= 0) {
					return &trade;
				}
			}
			return nullptr;
		}

		// One entry per base, counts added up, at most MAX_TRADE_ITEMS.
		static std::vector<Protocol::TradeItem> Merged(const std::vector<Protocol::TradeItem>& a_items)
		{
			std::map<std::uint32_t, std::uint64_t> counts;
			for (const auto& item : a_items) {
				if (item.base != 0 && item.count != 0) {
					counts[item.base] += item.count;
				}
			}
			std::vector<Protocol::TradeItem> out;
			for (const auto& [base, count] : counts) {
				if (out.size() == Protocol::MAX_TRADE_ITEMS) {
					break;
				}
				out.push_back({ base, static_cast<std::uint32_t>((std::min<std::uint64_t>)(count, Protocol::MAX_ITEM_COUNT)) });
			}
			return out;
		}

		static Protocol::TradeMsg Step(const Trade& a_trade, Protocol::TradeOp a_op, const Side& a_side)
		{
			Protocol::TradeMsg msg;
			msg.op = a_op;
			msg.tradeId = a_trade.id;
			msg.caps = a_side.caps;
			msg.mine = a_side.items;
			return msg;
		}

		static Out StateFor(const Trade& a_trade, int a_side)
		{
			const auto&        mine = a_trade.sides[a_side];
			const auto&        theirs = a_trade.sides[1 - a_side];
			Protocol::TradeMsg msg;
			msg.op = Protocol::TradeOp::kState;
			msg.tradeId = a_trade.id;
			msg.otherId = theirs.player;
			msg.caps = mine.caps;
			msg.mine = mine.items;
			msg.theirCaps = theirs.caps;
			msg.theirs = theirs.items;
			msg.flags = static_cast<std::uint8_t>((mine.confirmed ? Protocol::TradeMsg::kMineConfirmed : 0) | (theirs.confirmed ? Protocol::TradeMsg::kTheirsConfirmed : 0) |
			                                      (a_trade.stage == Stage::kOpen ? Protocol::TradeMsg::kOk : 0));
			return { mine.player, msg };
		}

		static void States(const Trade& a_trade, std::vector<Out>& a_out)
		{
			a_out.push_back(StateFor(a_trade, 0));
			a_out.push_back(StateFor(a_trade, 1));
		}

		static Out Ended(std::uint32_t a_to, std::uint32_t a_trade, std::uint32_t a_other, Protocol::TradeEnd a_reason)
		{
			Protocol::TradeMsg msg;
			msg.op = Protocol::TradeOp::kCancelled;
			msg.tradeId = a_trade;
			msg.otherId = a_other;
			msg.reason = static_cast<std::uint8_t>(a_reason);
			return { a_to, msg };
		}

		static void EndAll(const Trade& a_trade, Protocol::TradeEnd a_reason, std::vector<Out>& a_out)
		{
			a_out.push_back(Ended(a_trade.sides[0].player, a_trade.id, a_trade.sides[1].player, a_reason));
			a_out.push_back(Ended(a_trade.sides[1].player, a_trade.id, a_trade.sides[0].player, a_reason));
		}

		// Both have answered (or count as having): the swap, or each taker's own offer back. a_gone: a player who left
		// (told nothing).
		static void Settle(const Trade& a_trade, std::vector<Out>& a_out, Protocol::TradeEnd a_reason = Protocol::TradeEnd::kShort, std::uint32_t a_gone = 0)
		{
			const bool swap = *a_trade.sides[0].taken && *a_trade.sides[1].taken;
			for (int i = 0; i < 2; ++i) {
				const auto& side = a_trade.sides[i];
				if (side.player == a_gone) {
					continue;
				}
				if (swap) {
					a_out.push_back({ side.player, Step(a_trade, Protocol::TradeOp::kGive, a_trade.sides[1 - i]) });
					Protocol::TradeMsg done;
					done.op = Protocol::TradeOp::kDone;
					done.tradeId = a_trade.id;
					done.otherId = a_trade.sides[1 - i].player;
					a_out.push_back({ side.player, done });
				} else {
					if (*side.taken) {
						a_out.push_back({ side.player, Step(a_trade, Protocol::TradeOp::kGive, side) });  // its own back
					}
					a_out.push_back(Ended(side.player, a_trade.id, a_trade.sides[1 - i].player, a_reason));
				}
			}
		}

		std::map<std::uint32_t, Trade> trades;
		std::uint32_t                  lastId = 0;
	};
}
