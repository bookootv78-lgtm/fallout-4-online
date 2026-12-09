#pragma once

#include <cstddef>
#include <cstdint>

// Fallout 4 Online: whether a_size bytes at a_address can be read, asked of Windows (VirtualQuery) instead of reading and
// catching the fault. A guarded read (__try) alone was not enough: in the shipped build the compiler folded one such
// read into its caller, without the guard, and a quest alias's fill word that was a form ID, not an address, crashed every
// game that joined the home server (2026-12-08). Committed, readable and not a guard page, the whole range.
namespace Readable
{
	bool At(std::uintptr_t a_address, std::size_t a_size);
}
