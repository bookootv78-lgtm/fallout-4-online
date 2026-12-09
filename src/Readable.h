#pragma once

#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <Windows.h>

#include <cstddef>
#include <cstdint>

// Fallout 4 Online: whether a_size bytes at a_address can be read, asked of Windows (VirtualQuery) instead of reading and
// catching the fault. A guarded read (__try) alone was not enough: in the shipped build the compiler folded one such
// read into its caller, without the guard, and a quest alias's fill word that was a form ID, not an address, crashed every
// game that joined the home server (2026-12-08). Committed, readable and not a guard page, the whole range.
namespace Readable
{
	inline bool At(std::uintptr_t a_address, std::size_t a_size)
	{
		constexpr DWORD READABLE = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
		if (a_address < 0x10000 || a_address + a_size < a_address) {
			return false;
		}
		std::uintptr_t at = a_address;
		const std::uintptr_t end = a_address + a_size;
		while (at < end) {
			MEMORY_BASIC_INFORMATION info{};
			if (VirtualQuery(reinterpret_cast<const void*>(at), &info, sizeof(info)) != sizeof(info) || info.State != MEM_COMMIT ||
				(info.Protect & READABLE) == 0 || (info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) {
				return false;
			}
			at = reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
		}
		return true;
	}
}
