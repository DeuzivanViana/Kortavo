#include "captions/spoken_language.h"

#include <algorithm>
#include <cmath>

namespace kortavo::captions {
namespace {

constexpr size_t kPause = Speech::kRate / 5;  // looked for between two stretches

double powerOf(const Speech& speech, Stretch stretch) {
    double sum = 0;
    for (size_t i = stretch.from; i < stretch.from + stretch.length; i++) sum += static_cast<double>(speech.samples[i]) * speech.samples[i];
    return sum;
}

// The middle of the quietest fifth of a second between two places.
size_t quietest(const Speech& speech, size_t from, size_t to) {
    size_t best = to;
    double least = -1;
    for (size_t at = from; at + kPause <= to; at += kPause / 2) {
        const double power = powerOf(speech, {at, kPause});
        if (least >= 0 && power > least) continue;
        least = power;
        best = at + kPause / 2;
    }
    return best;
}

}  // namespace

std::vector<std::string> candidatesOf(std::string_view code) {
    std::vector<std::string> candidates;
    if (code == "auto") return candidates;
    for (size_t at = 0; at <= code.size();) {
        const size_t end = std::min(code.find('+', at), code.size());
        candidates.emplace_back(code.substr(at, end - at));
        at = end + 1;
    }
    return candidates;
}

std::vector<Stretch> stretchesOf(const Speech& speech, size_t longest) {
    std::vector<Stretch> stretches;
    for (size_t at = 0; at < speech.samples.size();) {
        const size_t left = speech.samples.size() - at;
        const size_t end = left <= longest ? speech.samples.size() : quietest(speech, at + longest * 2 / 3, at + longest);
        stretches.push_back({at, end - at});
        at = end;
    }
    return stretches;
}

std::vector<Stretch> mostSpoken(const Speech& speech, std::vector<Stretch> stretches, size_t count) {
    if (stretches.size() <= count) return stretches;
    std::vector<std::pair<double, Stretch>> loud;
    for (const Stretch stretch : stretches) loud.emplace_back(powerOf(speech, stretch), stretch);
    std::partial_sort(loud.begin(), loud.begin() + static_cast<std::ptrdiff_t>(count), loud.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    stretches.clear();
    for (size_t i = 0; i < count; i++) stretches.push_back(loud[i].second);
    std::sort(stretches.begin(), stretches.end(), [](Stretch a, Stretch b) { return a.from < b.from; });
    return stretches;
}

std::string likeliest(const std::vector<Likelihoods>& heard) {
    Likelihoods sums;
    for (const Likelihoods& one : heard) {
        for (const auto& [language, likelihood] : one) sums[language] += likelihood;
    }
    const auto best = std::max_element(sums.begin(), sums.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
    return best == sums.end() || best->second <= 0 ? "" : best->first;
}

}  // namespace kortavo::captions
