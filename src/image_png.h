// Tiny dependency-free PNG writer, used for --screenshot output.
#pragma once

#include <string>

namespace png {
// `rgba` is width*height*4 bytes. Writes an 8-bit RGB PNG (alpha dropped).
bool write(const std::string& path, int width, int height, const unsigned char* rgba,
           bool flipVertically);
}  // namespace png
