#include "base/font_file.h"

#include <cstdint>
#include <optional>

#include "base/text.h"

namespace kortavo {
namespace {

constexpr size_t kLongestName = 60;  // bytes

// Numbers have their high byte first. Beyond the end everything is 0.
uint32_t numberAt(std::string_view file, size_t at, size_t bytes) {
    uint32_t number = 0;
    for (size_t i = 0; i < bytes; i++) number = number << 8 | (at + i < file.size() ? static_cast<uint8_t>(file[at + i]) : 0);
    return number;
}

// One table of the font that begins at `font`; nothing when it is missing or cut off.
std::optional<std::string_view> tableOf(std::string_view file, size_t font, std::string_view tag) {
    const size_t count = numberAt(file, font + 4, 2);
    for (size_t i = 0; i < count; i++) {
        const size_t entry = font + 12 + 16 * i;
        if (entry + 16 > file.size()) return std::nullopt;
        if (file.substr(entry, 4) != tag) continue;
        const size_t at = numberAt(file, entry + 8, 4), size = numberAt(file, entry + 12, 4);
        if (size == 0 || at > file.size() || size > file.size() - at) return std::nullopt;
        return file.substr(at, size);
    }
    return std::nullopt;
}

std::string fromUtf16(std::string_view text) {
    std::string result;
    for (size_t i = 0; i + 1 < text.size(); i += 2) {
        uint32_t code = numberAt(text, i, 2);
        if (code >= 0xD800 && code < 0xDC00 && i + 3 < text.size()) {
            code = 0x10000 + ((code - 0xD800) << 10) + ((numberAt(text, i + 2, 2) - 0xDC00) & 0x3FF);
            i += 2;
        }
        if (code < 0x80) {
            result += static_cast<char>(code);
        } else if (code < 0x800) {
            result += static_cast<char>(0xC0 | code >> 6);
            result += static_cast<char>(0x80 | (code & 0x3F));
        } else if (code < 0x10000) {
            result += static_cast<char>(0xE0 | code >> 12);
            result += static_cast<char>(0x80 | (code >> 6 & 0x3F));
            result += static_cast<char>(0x80 | (code & 0x3F));
        } else {
            result += static_cast<char>(0xF0 | code >> 18);
            result += static_cast<char>(0x80 | (code >> 12 & 0x3F));
            result += static_cast<char>(0x80 | (code >> 6 & 0x3F));
            result += static_cast<char>(0x80 | (code & 0x3F));
        }
    }
    return result;
}

// Entries of the table "name": 1 is the family, 2 the style, and 16 and 17 the same for families of more than four.
std::string entryOf(std::string_view names, uint32_t wanted) {
    constexpr uint32_t kUnicode = 0, kMac = 1, kWindows = 3, kEnglish = 0x409;
    const size_t count = numberAt(names, 2, 2), texts = numberAt(names, 4, 2);
    std::string found;
    for (size_t i = 0; i < count && 6 + 12 * (i + 1) <= names.size(); i++) {
        const size_t entry = 6 + 12 * i;
        const uint32_t platform = numberAt(names, entry, 2), language = numberAt(names, entry + 4, 2);
        if (numberAt(names, entry + 6, 2) != wanted) continue;
        const size_t size = numberAt(names, entry + 8, 2), at = texts + numberAt(names, entry + 10, 2);
        if (at > names.size() || size > names.size() - at) continue;
        const std::string_view text = names.substr(at, size);
        if (platform == kWindows || platform == kUnicode) {
            if (found.empty() || language == kEnglish) found = fromUtf16(text);
            if (platform == kWindows && language == kEnglish) break;
        } else if (platform == kMac && found.empty()) {
            found = text;
        }
    }
    return found;
}

std::string plain(const std::string& name) {
    std::string kept;
    for (const char c : validUtf8(name)) {
        if (static_cast<unsigned char>(c) >= 32 && c != 127) kept += c;
    }
    if (kept.size() > kLongestName) kept.resize(characterStart(kept, kLongestName));
    return kept;
}

}  // namespace

Status readFontName(std::string_view file, std::string& name) {
    const std::string_view kind = file.substr(0, 4);
    if (kind == "wOFF" || kind == "wOF2") return Status::failure("This font is made for web pages. Choose its TTF or OTF file");
    const size_t font = kind == "ttcf" ? numberAt(file, 12, 4) : 0;  // the first of a collection
    const std::string_view begin = font < file.size() ? file.substr(font, 4) : std::string_view();
    if (begin != std::string_view("\0\1\0\0", 4) && begin != "OTTO" && begin != "true") return Status::failure("This is not a TTF or OTF font");
    const bool draws = tableOf(file, font, "glyf") || tableOf(file, font, "CFF ") || tableOf(file, font, "CFF2") || tableOf(file, font, "CBDT") || tableOf(file, font, "sbix");
    for (const std::string_view needed : {"head", "hhea", "hmtx", "maxp", "cmap"}) {
        if (!draws || !tableOf(file, font, needed)) return Status::failure("This font is damaged");
    }
    const std::string_view names = tableOf(file, font, "name").value_or(std::string_view());
    std::string family = plain(entryOf(names, 16)), style = plain(entryOf(names, 17));
    if (family.empty()) {
        family = plain(entryOf(names, 1));
        style = plain(entryOf(names, 2));
    }
    name = family;
    if (!family.empty() && !style.empty() && style != "Regular" && style != "Normal") name += ' ' + style;
    return Status::success();
}

}  // namespace kortavo
