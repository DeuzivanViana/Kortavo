#include "captions/cue_layout.h"

#include <algorithm>
#include <string_view>

#include "base/text.h"
#include "captions/languages.h"

namespace kortavo::captions {
namespace {

using timeline::TimedWord;

bool endsSentence(std::string_view word) {
    while (!word.empty() && (word.back() == '"' || word.back() == '\'' || word.back() == ')')) word.remove_suffix(1);
    if (word.ends_with("。") || word.ends_with("？") || word.ends_with("！")) return true;
    return !word.empty() && std::string_view(".!?").find(word.back()) != std::string_view::npos;
}

constexpr Micros kShortestCue = kSecond * 15 / 100;  // a flash that nobody can read
constexpr size_t kLettersOfWord = 2;                   // about, where there are no spaces

// The words of one cue, in the times of the project.
using Group = std::vector<TimedWord>;

bool endsPhrase(const TimedWord& last, const TimedWord& next, const CueLimits& limits) { return endsSentence(last.text) || next.start - last.end >= limits.pause; }

size_t lengthOf(const Group& group, const CueLimits& limits) {
    size_t length = 0;
    for (const TimedWord& word : group) length += characterCount(word.text) + (limits.spaces ? 1 : 0);
    return length;
}

bool isFull(const Group& group, const TimedWord& next, const CueLimits& limits) {
    if (next.start - group.front().start < kShortestCue) return false;
    return next.end - group.front().start > limits.longest || group.size() >= limits.words || lengthOf(group, limits) + characterCount(next.text) > limits.characters;
}

// "One two three. Four" cut after three leaves nothing alone, "one two three | four" does: the one before gives a word.
void keepCompany(Group& before, Group& last, const CueLimits& limits) {
    if (last.size() != 1 || before.size() < 3 || lengthOf(last, limits) + characterCount(before.back().text) > limits.characters) return;
    last.insert(last.begin(), std::move(before.back()));
    before.pop_back();
}

std::vector<Group> groupsOf(const std::vector<TimedWord>& words, const CueLimits& limits) {
    std::vector<Group> groups;
    size_t phrase = 0;  // the first group of the phrase
    const auto endPhrase = [&] {
        if (limits.spaces && groups.size() - phrase >= 2) keepCompany(groups[groups.size() - 2], groups.back(), limits);
        phrase = groups.size();
    };
    for (const TimedWord& word : words) {
        const bool ends = !groups.empty() && endsPhrase(groups.back().back(), word, limits);
        if (ends) endPhrase();
        if (groups.empty() || ends || isFull(groups.back(), word, limits)) groups.emplace_back();
        groups.back().push_back(word);
    }
    if (!groups.empty()) endPhrase();
    return groups;
}

Cue cueOf(const Group& group, const CueLimits& limits) {
    Cue cue{group.front().start, group.back().end, {}, {}};
    for (const TimedWord& word : group) {
        if (!cue.text.empty() && limits.spaces) cue.text += ' ';
        cue.text += word.text;
        // What is on the screen as one word cannot light up in parts.
        if (limits.spaces) cue.words.push_back({word.text, word.start - cue.start, word.end - cue.start});
    }
    return cue;
}

std::vector<TimedWord> wordsIn(const Cue& cue) {
    std::vector<TimedWord> words = cue.words.empty() ? spreadWords(cue.text, cue.end - cue.start) : cue.words;
    for (TimedWord& word : words) {
        word.start += cue.start;
        word.end += cue.start;
    }
    return words;
}

}  // namespace

CueLimits limitsFor(std::string_view language, int wordsAtOnce) {
    CueLimits limits;
    if (!writesSpaces(language)) limits = {.characters = 16, .words = 16, .spaces = false};
    if (wordsAtOnce <= 0) return limits;
    const auto words = static_cast<size_t>(wordsAtOnce);
    if (limits.spaces) limits.words = std::min(limits.words, words);
    else limits.characters = std::min(limits.characters, words * kLettersOfWord);
    return limits;
}

std::vector<Cue> layOut(const std::vector<TimedWord>& words, const CueLimits& limits) {
    std::vector<Cue> cues;
    for (const Group& group : groupsOf(words, limits)) {
        // Without this it would flicker between words.
        if (!cues.empty() && group.front().start - cues.back().end < limits.pause) cues.back().end = group.front().start;
        cues.push_back(cueOf(group, limits));
    }
    return cues;
}

std::vector<Cue> reflow(const std::vector<Cue>& cues, const CueLimits& limits) {
    std::vector<Cue> all;
    for (const Cue& cue : cues) {
        // Cue by cue: what the author kept apart stays apart.
        for (Cue& part : layOut(wordsIn(cue), limits)) all.push_back(std::move(part));
    }
    return all;
}

std::vector<Cue> regroup(const std::vector<Cue>& cues, const CueLimits& limits) {
    std::vector<TimedWord> words;
    for (const Cue& cue : cues) {
        for (TimedWord& word : wordsIn(cue)) words.push_back(std::move(word));
    }
    return layOut(words, limits);
}

std::vector<TimedWord> spreadWords(std::string_view text, Micros duration) {
    std::vector<TimedWord> words;
    size_t total = 0;
    for (std::string& word : wordsOf(text)) {
        total += characterCount(word) + 1;
        words.push_back({std::move(word), 0, 0});
    }
    size_t before = 0;
    for (TimedWord& word : words) {
        word.start = duration * static_cast<Micros>(before) / static_cast<Micros>(total);
        before += characterCount(word.text) + 1;
        word.end = duration * static_cast<Micros>(before) / static_cast<Micros>(total);
    }
    return words;
}

}  // namespace kortavo::captions
