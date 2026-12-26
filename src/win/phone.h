// The phone's module in memory (Windows only, no game headers).
#pragma once

#include <functional>
#include <string>

namespace Phone
{
	// our tile takes the place of a built-in one (see core/tile.h); false: nothing was changed
	bool TakeTile(const std::string& a_oldId, const std::string& a_newId, const std::function<void(const std::string&)>& a_log);
}
