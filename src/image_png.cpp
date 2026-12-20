#include "image_png.h"

#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

std::uint32_t crcTable(std::uint32_t i) {
    std::uint32_t c = i;
    for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
    return c;
}

std::uint32_t crc32(const unsigned char* data, std::size_t len, std::uint32_t crc = 0xFFFFFFFFu) {
    static std::uint32_t table[256];
    static bool ready = false;
    if (!ready) {
        for (std::uint32_t i = 0; i < 256; ++i) table[i] = crcTable(i);
        ready = true;
    }
    for (std::size_t i = 0; i < len; ++i) crc = table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
    return crc;
}

std::uint32_t adler32(const unsigned char* data, std::size_t len) {
    std::uint32_t a = 1, b = 0;
    for (std::size_t i = 0; i < len; ++i) {
        a = (a + data[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

void pushBE32(std::vector<unsigned char>& out, std::uint32_t v) {
    out.push_back(static_cast<unsigned char>((v >> 24) & 0xFF));
    out.push_back(static_cast<unsigned char>((v >> 16) & 0xFF));
    out.push_back(static_cast<unsigned char>((v >> 8) & 0xFF));
    out.push_back(static_cast<unsigned char>(v & 0xFF));
}

void pushChunk(std::vector<unsigned char>& out, const char type[4],
               const std::vector<unsigned char>& data) {
    pushBE32(out, static_cast<std::uint32_t>(data.size()));
    const std::size_t typeStart = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    const std::uint32_t crc =
        crc32(out.data() + typeStart, data.size() + 4) ^ 0xFFFFFFFFu;
    pushBE32(out, crc);
}

}  // namespace

namespace png {

bool write(const std::string& path, int width, int height, const unsigned char* rgba,
           bool flipVertically) {
    if (width <= 0 || height <= 0 || rgba == nullptr) return false;

    // Scanlines with the "None" filter byte in front, as PNG requires.
    const std::size_t stride = static_cast<std::size_t>(width) * 3 + 1;
    std::vector<unsigned char> raw(stride * static_cast<std::size_t>(height));
    for (int y = 0; y < height; ++y) {
        const int src = flipVertically ? (height - 1 - y) : y;
        unsigned char* row = raw.data() + static_cast<std::size_t>(y) * stride;
        row[0] = 0;
        const unsigned char* in = rgba + static_cast<std::size_t>(src) * static_cast<std::size_t>(width) * 4;
        for (int x = 0; x < width; ++x) {
            row[1 + static_cast<std::size_t>(x) * 3 + 0] = in[static_cast<std::size_t>(x) * 4 + 0];
            row[1 + static_cast<std::size_t>(x) * 3 + 1] = in[static_cast<std::size_t>(x) * 4 + 1];
            row[1 + static_cast<std::size_t>(x) * 3 + 2] = in[static_cast<std::size_t>(x) * 4 + 2];
        }
    }

    // A zlib stream made of stored (uncompressed) deflate blocks: no external
    // compressor needed, and any PNG reader accepts it.
    std::vector<unsigned char> zlib;
    zlib.reserve(raw.size() + raw.size() / 65535 * 5 + 16);
    zlib.push_back(0x78);
    zlib.push_back(0x01);
    std::size_t offset = 0;
    while (offset < raw.size()) {
        const std::size_t block = (raw.size() - offset > 65535) ? 65535 : raw.size() - offset;
        const bool last = (offset + block) >= raw.size();
        zlib.push_back(last ? 1 : 0);
        zlib.push_back(static_cast<unsigned char>(block & 0xFF));
        zlib.push_back(static_cast<unsigned char>((block >> 8) & 0xFF));
        const std::uint16_t inv = static_cast<std::uint16_t>(~static_cast<std::uint16_t>(block));
        zlib.push_back(static_cast<unsigned char>(inv & 0xFF));
        zlib.push_back(static_cast<unsigned char>((inv >> 8) & 0xFF));
        zlib.insert(zlib.end(), raw.begin() + static_cast<std::ptrdiff_t>(offset),
                    raw.begin() + static_cast<std::ptrdiff_t>(offset + block));
        offset += block;
    }
    pushBE32(zlib, adler32(raw.data(), raw.size()));

    std::vector<unsigned char> out;
    const unsigned char signature[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    out.insert(out.end(), signature, signature + 8);

    std::vector<unsigned char> ihdr;
    pushBE32(ihdr, static_cast<std::uint32_t>(width));
    pushBE32(ihdr, static_cast<std::uint32_t>(height));
    ihdr.push_back(8);  // bit depth
    ihdr.push_back(2);  // colour type: truecolour RGB
    ihdr.push_back(0);  // deflate
    ihdr.push_back(0);  // adaptive filtering
    ihdr.push_back(0);  // no interlace
    pushChunk(out, "IHDR", ihdr);
    pushChunk(out, "IDAT", zlib);
    pushChunk(out, "IEND", {});

    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) {
        std::fprintf(stderr, "[png] cannot open '%s' for writing\n", path.c_str());
        return false;
    }
    const std::size_t written = std::fwrite(out.data(), 1, out.size(), f);
    std::fclose(f);
    return written == out.size();
}

}  // namespace png
