#include "resources.h"

#include <windows.h>

#include <cctype>
#include <cstring>
#include <string>

namespace res {

bool load(int id, const void*& data, std::size_t& size) {
    data = nullptr;
    size = 0;
    HRSRC found = FindResourceA(nullptr, MAKEINTRESOURCEA(id), RT_RCDATA);
    if (!found) return false;
    HGLOBAL handle = LoadResource(nullptr, found);
    if (!handle) return false;
    const void* ptr = LockResource(handle);
    const DWORD bytes = SizeofResource(nullptr, found);
    if (!ptr || bytes == 0) return false;
    data = ptr;
    size = bytes;
    return true;
}

bool loadText(int id, std::string& out) {
    const void* data = nullptr;
    std::size_t size = 0;
    if (!load(id, data, size)) return false;
    out.assign(static_cast<const char*>(data), size);
    return true;
}

int fontByName(const char* name) {
    if (!name) return 0;
    std::string n(name);
    for (char& c : n) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    if (n.rfind("math", 0) == 0) return IDR_FONT_MATHILDA;
    return 0;
}

const char* fontDisplayName(int id) {
    switch (id) {
        case IDR_FONT_MATHILDA: return "mathilda  (Mathilda DEMO)";
        default:                return "unknown";
    }
}

}  // namespace res
