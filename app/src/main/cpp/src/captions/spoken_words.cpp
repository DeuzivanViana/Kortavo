#include "captions/spoken_words.h"

#include <algorithm>

#include "base/text.h"

namespace kortavo::captions {
namespace {

using timeline::TimedWord;

// The longest a word may last. Even a slow voice takes less.
constexpr Micros kOfWord = kSecond * 4 / 10, kOfLetter = kSecond / 10;
Micros longest(std::string_view word) { return kOfWord + kOfLetter * static_cast<Micros>(characterCount(word)); }

bool isWholeText(std::string_view text) { return validUtf8(text).size() == text.size(); }

// Marks such as commas are not said. What comes before one ends before the pause that it stands for.
bool isSaid(std::string_view text) {
    return std::any_of(text.begin(), text.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || static_cast<unsigned char>(c) >= 0x80; });
}

}  // namespace

std::vector<TimedWord> spokenWords(const std::vector<SpokenPiece>& pieces, Micros from, bool spaces) {
    std::vector<TimedWord> words;
    bool begins = true;
    Micros last = from;  // when all before this piece had been said
    for (const SpokenPiece& piece : pieces) {
        if (piece.text.empty()) continue;
        begins |= spaces ? piece.text.front() == ' ' : isWholeText(words.empty() ? "" : words.back().text);
        const Micros until = std::max(piece.until, last);
        if (begins) words.push_back({std::string(trimmed(piece.text)), last, until});
        else {
            words.back().text += piece.text;
            if (isSaid(piece.text)) words.back().end = until;
        }
        begins = false;
        last = until;
    }
    for (TimedWord& word : words) {
        word.text = validUtf8(word.text);
        word.start = std::max(word.start, word.end - longest(word.text));
    }
    std::erase_if(words, [](const TimedWord& word) { return word.text.empty(); });
    return words;
}

}  // namespace kortavo::captions
