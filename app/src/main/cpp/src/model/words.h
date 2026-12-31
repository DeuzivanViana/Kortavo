// Lines and words of the text files that models come in.
#pragma once

#include <algorithm>
#include <cstdlib>
#include <string>
#include <string_view>

namespace kortavo::model {

// The next line, which is taken away from `text`.
inline std::string_view lineOf(std::string_view& text) {
    const size_t end = std::min(text.find('\n'), text.size());
    const std::string_view line = text.substr(0, end);
    text.remove_prefix(std::min(end + 1, text.size()));
    return line;
}

// The next word of a line, which is taken away from it. Empty at the end.
inline std::string_view wordOf(std::string_view& line) {
    const size_t begin = std::min(line.find_first_not_of(" \t\r"), line.size());
    const size_t end = std::min(line.find_first_of(" \t\r", begin), line.size());
    const std::string_view word = line.substr(begin, end - begin);
    line.remove_prefix(end);
    return word;
}

// All that is left of a line, which may be a name with spaces.
inline std::string_view restOf(std::string_view line) {
    const size_t begin = std::min(line.find_first_not_of(" \t\r"), line.size()), end = line.find_last_not_of(" \t\r");
    return begin == line.size() ? std::string_view() : line.substr(begin, end + 1 - begin);
}

// The C++ library of Android reads no floats from text without a copy.
inline float numberOf(std::string_view word) { return std::strtof(std::string(word.substr(0, 40)).c_str(), nullptr); }

}  // namespace kortavo::model
