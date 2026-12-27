// Fallout 4 Online: trades between players (common/OnlineTradeBook.h): the swap happens only when both games took their offer
// out, and whoever took theirs out gets it back otherwise.

#include "Test.h"

#include "OnlineTradeBook.h"

using namespace std::chrono_literals;
using Protocol::TradeMsg;
using Protocol::TradeOp;

namespace
{
	constexpr std::uint32_t A = 1;
	constexpr std::uint32_t B = 2;
	constexpr std::uint32_t STIMPAK = 0x00023736;
	constexpr std::uint32_t AMMO = 0x0001F66A;

	TradeMsg Msg(TradeOp a_op, std::uint32_t a_trade, std::uint32_t a_other = 0)
	{
		TradeMsg msg;
		msg.op = a_op;
		msg.tradeId = a_trade;
		msg.otherId = a_other;
		return msg;
	}

	std::size_t Count(const std::vector<OnlineTradeBook::Out>& a_out, std::uint32_t a_to, TradeOp a_op)
	{
		std::size_t n = 0;
		for (const auto& out : a_out) {
			n += out.to == a_to && out.msg.op == a_op;
		}
		return n;
	}

	const auto known = [](std::uint32_t a_id) { return a_id == A || a_id == B; };

	// A trade A asked for, B accepted, both offered and confirmed: its id, with the takes sent.
	std::uint32_t Committing(OnlineTradeBook::Book& a_book, OnlineTradeBook::Clock::time_point a_now, std::vector<OnlineTradeBook::Out>& a_takes)
	{
		a_book.Handle(A, Msg(TradeOp::kRequest, 0, B), a_now, known);
		const auto id = a_book.Count() == 1 ? 1u : 0u;
		a_book.Handle(B, Msg(TradeOp::kAccept, id), a_now, known);
		auto offer = Msg(TradeOp::kOffer, id);
		offer.caps = 100;
		offer.mine = { { STIMPAK, 2 } };
		a_book.Handle(A, offer, a_now, known);
		offer.caps = 0;
		offer.mine = { { AMMO, 50 } };
		a_book.Handle(B, offer, a_now, known);
		a_book.Handle(A, Msg(TradeOp::kConfirm, id), a_now, known);
		a_takes = a_book.Handle(B, Msg(TradeOp::kConfirm, id), a_now, known);
		return id;
	}
}

TEST("online trade book: both confirm, both take, each is given the other's offer")
{
	OnlineTradeBook::Book            book;
	const auto                 now = OnlineTradeBook::Clock::now();
	std::vector<OnlineTradeBook::Out> takes;
	const auto                 id = Committing(book, now, takes);
	CHECK(id == 1);
	CHECK(Count(takes, A, TradeOp::kTake) == 1);
	CHECK(Count(takes, B, TradeOp::kTake) == 1);
	auto taken = Msg(TradeOp::kTaken, id);
	taken.flags = TradeMsg::kOk;
	CHECK(book.Handle(A, taken, now, known).empty());
	const auto out = book.Handle(B, taken, now, known);
	CHECK(Count(out, A, TradeOp::kGive) == 1);
	CHECK(Count(out, B, TradeOp::kGive) == 1);
	for (const auto& o : out) {
		if (o.msg.op == TradeOp::kGive && o.to == A) {
			CHECK(o.msg.mine.size() == 1 && o.msg.mine[0].base == AMMO && o.msg.mine[0].count == 50);
		}
		if (o.msg.op == TradeOp::kGive && o.to == B) {
			CHECK(o.msg.caps == 100 && o.msg.mine[0].base == STIMPAK);
		}
	}
	CHECK(book.Count() == 0);
}

TEST("online trade book: a game short of its offer makes the other one get its own back, nobody gets anything new")
{
	OnlineTradeBook::Book            book;
	const auto                 now = OnlineTradeBook::Clock::now();
	std::vector<OnlineTradeBook::Out> takes;
	const auto                 id = Committing(book, now, takes);
	auto                       ok = Msg(TradeOp::kTaken, id);
	ok.flags = TradeMsg::kOk;
	book.Handle(A, ok, now, known);
	const auto out = book.Handle(B, Msg(TradeOp::kTaken, id), now, known);  // B: short
	CHECK(Count(out, A, TradeOp::kGive) == 1);  // A's own back
	CHECK(Count(out, B, TradeOp::kGive) == 0);
	CHECK(Count(out, A, TradeOp::kCancelled) == 1);
	CHECK(Count(out, B, TradeOp::kCancelled) == 1);
	for (const auto& o : out) {
		if (o.msg.op == TradeOp::kGive) {
			CHECK(o.msg.caps == 100 && o.msg.mine[0].base == STIMPAK);
		}
	}
}

TEST("online trade book: a new offer clears both confirmations; an unanswered commit times out with refunds")
{
	OnlineTradeBook::Book book;
	const auto      now = OnlineTradeBook::Clock::now();
	book.Handle(A, Msg(TradeOp::kRequest, 0, B), now, known);
	book.Handle(B, Msg(TradeOp::kAccept, 1), now, known);
	book.Handle(A, Msg(TradeOp::kConfirm, 1), now, known);
	auto offer = Msg(TradeOp::kOffer, 1);
	offer.caps = 5;
	book.Handle(B, offer, now, known);
	CHECK(!book.Find(1)->sides[0].confirmed);
	book.Handle(A, Msg(TradeOp::kConfirm, 1), now, known);
	book.Handle(B, Msg(TradeOp::kConfirm, 1), now, known);
	auto ok = Msg(TradeOp::kTaken, 1);
	ok.flags = TradeMsg::kOk;
	book.Handle(A, ok, now, known);
	const auto out = book.Tick(now + OnlineTradeBook::COMMIT_WAIT + 1s);
	CHECK(Count(out, A, TradeOp::kGive) == 1);
	CHECK(Count(out, B, TradeOp::kGive) == 0);
	CHECK(book.Count() == 0);
}

TEST("online trade book: one trade at a time, and a player leaving ends theirs")
{
	OnlineTradeBook::Book book;
	const auto      now = OnlineTradeBook::Clock::now();
	book.Handle(A, Msg(TradeOp::kRequest, 0, B), now, known);
	const auto busy = book.Handle(B, Msg(TradeOp::kRequest, 0, A), now, known);
	CHECK(Count(busy, B, TradeOp::kCancelled) == 1);
	const auto left = book.Left(A);
	CHECK(Count(left, B, TradeOp::kCancelled) == 1);
	CHECK(book.Count() == 0);
}
