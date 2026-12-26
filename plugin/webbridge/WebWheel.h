#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace WebWheel
{
	// Call Init from kDataLoaded. Call all four functions on the game thread.
	void Init();
	// Names are UTF-8. False means the caller should use its native fallback.
	// hasCurrent tells whether index is the current follower, whose name the center shows.
	bool Open(const std::vector<std::string>& names, std::size_t index, bool hasCurrent, std::string_view theme);
	void Select(std::size_t index);
	void Close();
}
