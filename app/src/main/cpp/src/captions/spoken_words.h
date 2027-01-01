#pragma once

#include <string>
#include <vector>

#include "timeline/clip.h"

namespace kortavo::captions {

// A piece of a word, or a mark after one, as recognizers write them. A space in front begins a new word.
struct SpokenPiece {
    std::string text;
    Micros until = 0;  // when it had been said
};

// Puts pieces together into words, each with its time. Only the ends of pieces are known: a word begins where what was said
// before it ends, and at `from` the first does. But no word lasts longer than its letters take, so that none begins in the
// silence before it. Without `spaces` between words every whole letter is one.
std::vector<timeline::TimedWord> spokenWords(const std::vector<SpokenPiece>& pieces, Micros from, bool spaces);

}  // namespace kortavo::captions
