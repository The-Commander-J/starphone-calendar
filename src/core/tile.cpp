#include "core/tile.h"

namespace Cal
{
	namespace
	{
		constexpr std::size_t kMinApps = 8, kMaxApps = 128;
		constexpr std::size_t kIdOffset = 8;  // OS::App: the vtable, then AppInfo, whose first field is the id

		// the text at an address, "" if it is not a short printable one
		std::string ReadId(const Memory& m, std::uintptr_t a_at)
		{
			std::string s;
			for (std::size_t i = 0; i < 64; ++i) {
				char c = 0;
				if (!m.read(reinterpret_cast<const void*>(a_at + i), &c, 1)) return "";
				if (c == 0) return s;
				if (c < 0x20 || c > 0x7E) return "";
				s += c;
			}
			return "";
		}
	}

	int FindTiles(const Memory& m, std::uintptr_t* a_data, std::size_t a_words, const std::string& a_oldId, const std::string& a_newId, TileList& a_found)
	{
		int n = 0;
		for (std::size_t i = 0; i + 3 <= a_words; ++i) {
			const std::uintptr_t first = a_data[i], last = a_data[i + 1], cap = a_data[i + 2];
			if (first < 0x10000 || first % sizeof(void*) || last <= first || cap < last) continue;
			if ((last - first) % sizeof(void*) || (cap - first) % sizeof(void*)) continue;
			const std::size_t count = (last - first) / sizeof(void*);
			if (count < kMinApps || count > kMaxApps || (cap - first) / sizeof(void*) > 4 * kMaxApps) continue;
			std::size_t oldAt = count, newAt = count;
			bool        ok = true;
			for (std::size_t k = 0; ok && k < count; ++k) {
				std::uintptr_t app = 0, id = 0;
				ok = m.read(reinterpret_cast<const void*>(first + k * sizeof(void*)), &app, sizeof(app)) && app >= 0x10000 && app % sizeof(void*) == 0 &&
				     m.read(reinterpret_cast<const void*>(app + kIdOffset), &id, sizeof(id)) && id >= 0x10000;
				if (!ok) break;
				const std::string s = ReadId(m, id);
				if (s.empty() || (k == 0 && s != "messages")) ok = false;
				else if (s == a_oldId) ok = oldAt == count, oldAt = k;
				else if (s == a_newId) ok = newAt == count, newAt = k;
			}
			if (!ok || oldAt == count || newAt == count || newAt < oldAt) continue;
			a_found = { a_data + i, oldAt, newAt, count };
			++n;
		}
		return n;
	}

	void ReplaceTile(const TileList& l)
	{
		auto* apps = reinterpret_cast<std::uintptr_t*>(l.vec[0]);
		apps[l.oldAt] = apps[l.newAt];
		for (std::size_t k = l.newAt; k + 1 < l.count; ++k) apps[k] = apps[k + 1];
		l.vec[1] -= sizeof(void*);
	}
}
