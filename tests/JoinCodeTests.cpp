#include "Test.h"

#include "JoinCode.h"

#include <cctype>

TEST("join code: a lobby id reads back, short for the usual lobby")
{
	const std::uint64_t usual = 0x0186000012345678ull;
	CHECK(JoinCode::Encode(usual).size() == 8u);  // 7 and a dash
	CHECK(JoinCode::Decode(JoinCode::Encode(usual)) == usual);
	const std::uint64_t other = 0x0170000312345678ull;
	CHECK(JoinCode::Decode(JoinCode::Encode(other)) == other);
	auto lower = JoinCode::Encode(usual);
	for (auto& c : lower) {
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	CHECK(JoinCode::Decode(lower) == usual);
	CHECK(!JoinCode::Decode("ABC"));
	CHECK(!JoinCode::Decode("UUUUUUU"));
	CHECK(!JoinCode::Decode(""));
}
