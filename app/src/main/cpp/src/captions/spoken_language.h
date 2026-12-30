// Which language is spoken, from what a recognizer thinks of a few parts of the sound.
#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "captions/transcriber.h"

namespace kortavo::captions {

// The choice between the two languages most of our users speak, "pt+en": surer than among a hundred, and it follows a movie
// that changes from one to the other.
inline constexpr std::string_view kPortugueseOrEnglish = "pt+en";
// The languages of such a choice, "pt" and "en"; one alone for any other code; none for "auto".
std::vector<std::string> candidatesOf(std::string_view code);

// A stretch of the sound, in samples.
struct Stretch {
    size_t from = 0, length = 0;

    bool operator==(const Stretch&) const = default;
};
// The sound in stretches of at most `longest` samples, cut where it is quietest, so that no word is.
std::vector<Stretch> stretchesOf(const Speech& speech, size_t longest);
// The loudest `count` of them, in order: somebody speaks there.
std::vector<Stretch> mostSpoken(const Speech& speech, std::vector<Stretch> stretches, size_t count);

using Likelihoods = std::map<std::string, float>;  // by language
// The likeliest of all together; empty when nothing was heard.
std::string likeliest(const std::vector<Likelihoods>& heard);

}  // namespace kortavo::captions
