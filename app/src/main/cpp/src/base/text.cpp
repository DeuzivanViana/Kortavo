#include "base/text.h"

#include <algorithm>
#include <iterator>

namespace kortavo {
namespace {

bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
bool isContinuation(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

// How many bytes the character that begins with `lead` has; 0 when none begins so.
size_t sequenceLength(unsigned char lead) {
    if (lead < 0x80) return 1;
    if (lead >= 0xC2 && lead < 0xE0) return 2;
    if (lead >= 0xE0 && lead < 0xF0) return 3;
    if (lead >= 0xF0 && lead < 0xF5) return 4;
    return 0;
}

// The number of a character of up to three bytes.
unsigned codeOf(std::string_view character) {
    const auto byte = [character](size_t i) { return static_cast<unsigned>(static_cast<unsigned char>(character[i])); };
    if (character.size() == 2) return (byte(0) & 0x1F) << 6 | (byte(1) & 0x3F);
    if (character.size() == 3) return (byte(0) & 0x0F) << 12 | (byte(1) & 0x3F) << 6 | (byte(2) & 0x3F);
    return byte(0);
}

void write(unsigned code, std::string& text) {
    const auto add = [&text](unsigned byte) { text += static_cast<char>(byte); };
    if (code < 0x80) return add(code);
    if (code < 0x800) {
        add(0xC0 | code >> 6);
    } else {
        add(0xE0 | code >> 12);
        add(0x80 | (code >> 6 & 0x3F));
    }
    add(0x80 | (code & 0x3F));
}

// The capital of a letter; itself when it has none of its own.
unsigned capitalOf(unsigned code) {
    enum class Way { Away, Even, Odd };  // it lies `by` before; or the capital is the even or the odd one of each pair
    struct Range {
        unsigned first, last;
        Way way;
        unsigned by = 0;
    };
    static constexpr Range kRanges[] = {
        {'a', 'z', Way::Away, 32}, {0xE0, 0xF6, Way::Away, 32}, {0xF8, 0xFE, Way::Away, 32},
        {0x131, 0x131, Way::Away, 0x131 - 'I'},  // without a dot
        {0x100, 0x12F, Way::Even}, {0x132, 0x137, Way::Even}, {0x139, 0x148, Way::Odd}, {0x14A, 0x177, Way::Even}, {0x179, 0x17E, Way::Odd},
        {0x1CD, 0x1DC, Way::Odd}, {0x1DE, 0x1EF, Way::Even}, {0x1F8, 0x21F, Way::Even}, {0x222, 0x233, Way::Even},
        {0x3AC, 0x3AC, Way::Away, 38}, {0x3AD, 0x3AF, Way::Away, 37}, {0x3C2, 0x3C2, Way::Away, 31}, {0x3B1, 0x3CB, Way::Away, 32}, {0x3CC, 0x3CC, Way::Away, 64}, {0x3CD, 0x3CE, Way::Away, 63},
        {0x430, 0x44F, Way::Away, 32}, {0x450, 0x45F, Way::Away, 80}, {0x460, 0x481, Way::Even}, {0x48A, 0x4BF, Way::Even}, {0x4C1, 0x4CE, Way::Odd}, {0x4D0, 0x52F, Way::Even},
        {0x561, 0x586, Way::Away, 48}, {0x1E00, 0x1E95, Way::Even}, {0x1EA0, 0x1EFF, Way::Even},
    };
    if (code == 0xFF) return 0x178;
    const auto range = std::find_if(std::begin(kRanges), std::end(kRanges), [code](const Range& r) { return code >= r.first && code <= r.last; });
    if (range == std::end(kRanges)) return code;
    switch (range->way) {
        case Way::Away: return code - range->by;
        case Way::Even: return code & ~1u;
        case Way::Odd: return code % 2 == 0 ? code - 1 : code;
    }
    return code;
}

}  // namespace

std::string_view trimmed(std::string_view text) {
    while (!text.empty() && isSpace(text.front())) text.remove_prefix(1);
    while (!text.empty() && isSpace(text.back())) text.remove_suffix(1);
    return text;
}

std::vector<std::string> wordsOf(std::string_view text) {
    std::vector<std::string> words;
    size_t at = 0;
    while (at < text.size()) {
        if (isSpace(text[at])) {
            at++;
            continue;
        }
        size_t end = at;
        while (end < text.size() && !isSpace(text[end])) end++;
        words.emplace_back(text.substr(at, end - at));
        at = end;
    }
    return words;
}

std::vector<std::string> linesOf(std::string_view text) {
    std::vector<std::string> lines;
    while (!text.empty()) {
        const size_t end = std::min(text.find_first_of("\r\n"), text.size());
        lines.emplace_back(text.substr(0, end));
        const bool pair = end + 1 < text.size() && text[end] == '\r' && text[end + 1] == '\n';
        text.remove_prefix(std::min(end + (pair ? 2 : 1), text.size()));
    }
    return lines;
}

size_t characterStart(std::string_view text, size_t at) {
    at = std::min(at, text.size());
    while (at > 0 && at < text.size() && isContinuation(text[at])) at--;
    return at;
}

size_t nextCharacter(std::string_view text, size_t at) {
    if (at >= text.size()) return text.size();
    do at++;
    while (at < text.size() && isContinuation(text[at]));
    return at;
}

size_t characterCount(std::string_view text) {
    return static_cast<size_t>(std::count_if(text.begin(), text.end(), [](char c) { return !isContinuation(c); }));
}

bool containsIgnoringCase(std::string_view text, std::string_view part) {
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
    return std::search(text.begin(), text.end(), part.begin(), part.end(), [&](char a, char b) { return lower(a) == lower(b); }) != text.end();
}

std::string capitals(std::string_view text) {
    std::string result;
    result.reserve(text.size());
    for (size_t at = 0; at < text.size();) {
        const size_t next = nextCharacter(text, at);
        const std::string_view letter = text.substr(at, next - at);
        // None of the letters with capitals takes four bytes, but those of scripts nobody writes with any more.
        if (letter.size() > 3) result += letter;
        else write(capitalOf(codeOf(letter)), result);
        at = next;
    }
    return result;
}

std::string validUtf8(std::string_view text) {
    std::string valid;
    valid.reserve(text.size());
    for (size_t at = 0; at < text.size();) {
        const size_t length = sequenceLength(static_cast<unsigned char>(text[at]));
        const std::string_view character = text.substr(at, std::max<size_t>(length, 1));
        const bool whole = length > 0 && character.size() == length && std::all_of(character.begin() + 1, character.end(), isContinuation);
        if (whole && character[0] != '\0') valid += character;
        at += whole ? length : 1;
    }
    return valid;
}

}  // namespace kortavo
