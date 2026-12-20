// Identifiers for the data baked into the executable. These numbers are
// duplicated literally in resources.rc.in (the resource compiler does not see
// this header), so keep the two in step.
#pragma once

#include <cstddef>
#include <string>

#define IDR_MUSIC            101
#define IDR_LYRICS           102
#define IDR_FONT_MATHILDA    112

namespace res {

// Points `data`/`size` at a read-only resource baked into the exe. The memory
// belongs to the image and stays valid for the life of the process.
bool load(int id, const void*& data, std::size_t& size);

// Convenience for text resources, which are stored without a terminator.
bool loadText(int id, std::string& out);

// Maps a short font name to a resource id, or 0 if nothing matches. Only
// Mathilda is embedded; see CMakeLists.txt to add another.
int fontByName(const char* name);
const char* fontDisplayName(int id);

}  // namespace res
