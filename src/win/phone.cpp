#include "win/phone.h"

#include "core/tile.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace
{
	bool ReadMemory(const void* a_from, void* a_to, std::size_t a_size)
	{
		SIZE_T n = 0;
		return ReadProcessMemory(GetCurrentProcess(), a_from, a_to, a_size, &n) && n == a_size;
	}
}

namespace Phone
{
	bool TakeTile(const std::string& a_oldId, const std::string& a_newId, const std::function<void(const std::string&)>& a_log)
	{
		const HMODULE module = GetModuleHandleW(L"PhoneTest.dll");
		if (!module) return false;
		auto* const base = reinterpret_cast<std::uint8_t*>(module);
		const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
		if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
		const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
		const auto* section = IMAGE_FIRST_SECTION(nt);

		const Cal::Memory memory{ &ReadMemory };
		Cal::TileList     list;
		int               found = 0;
		for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
			constexpr DWORD kWanted = IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE;
			if ((section->Characteristics & kWanted) != kWanted) continue;
			found += Cal::FindTiles(memory, reinterpret_cast<std::uintptr_t*>(base + section->VirtualAddress), section->Misc.VirtualSize / sizeof(std::uintptr_t),
				a_oldId, a_newId, list);
		}
		if (found != 1) {
			a_log("tile: the phone's app list was not recognised (" + std::to_string(found) + " matches): both calendars stay");
			return false;
		}
		Cal::ReplaceTile(list);
		a_log("tile: took place " + std::to_string(list.oldAt) + " of " + std::to_string(list.count) + " from the phone's own calendar");
		return true;
	}
}
