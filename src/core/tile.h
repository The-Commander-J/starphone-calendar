// Puts our tile where the phone's own calendar tile is.
//
// StarPhone Pro Max keeps its apps in one std::vector<OS::App*> (os/app.cpp, g_apps), in tile order. There is no
// API to hide a built-in app, so the vector is looked up in the writable memory of PhoneTest.dll, and only touched when
// everything about it is as expected: every element an object whose id (its second pointer) is a readable text, the
// built-in ids at the front, "calendar" and our own id once each, and exactly one such vector. Otherwise nothing is
// changed and the phone shows both calendars. Nothing is written to any file.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace Cal
{
	struct Memory
	{
		// copies a_size bytes from an address of this process; false if they cannot be read
		std::function<bool(const void* a_from, void* a_to, std::size_t a_size)> read;
	};

	// a list of apps that looks right
	struct TileList
	{
		std::uintptr_t* vec = nullptr;  // the vector's three pointers: first, last, end of the storage
		std::size_t     oldAt = 0, newAt = 0, count = 0;
	};
	// matches in one writable section of the module; a_found takes the last one
	int FindTiles(const Memory& a_mem, std::uintptr_t* a_data, std::size_t a_words, const std::string& a_oldId, const std::string& a_newId, TileList& a_found);
	// our app moves to the old one's place, the old one leaves the list
	void ReplaceTile(const TileList& a_list);
}
