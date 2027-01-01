#include "media/lut.h"

#include <algorithm>
#include <cmath>

#include "base/files.h"
#include "model/words.h"

namespace kortavo::media {
namespace {

constexpr int64_t kLargestFile = 150 << 20;  // bytes
constexpr int kMostSteps = 65536;            // of a file with curves
constexpr int kFromCurves = 65;              // the size of the cube they become
constexpr float kFarthest = 16;              // tables for bright light go over 1

using Rgb = std::array<float, 3>;

bool isNumber(std::string_view word) { return !word.empty() && word.find_first_not_of("0123456789+-.eE") == std::string_view::npos && word.find_first_of("0123456789") != std::string_view::npos; }

bool readRgb(std::string_view line, Rgb& rgb) {
    for (float& value : rgb) {
        const std::string_view word = model::wordOf(line);
        if (!isNumber(word)) return false;
        value = model::numberOf(word);
        if (!std::isfinite(value)) return false;
        value = std::clamp(value, -kFarthest, kFarthest);
    }
    return true;
}

// What a line that is not a color says about the table.
struct Header {
    int cube = 0, steps = 0;
    Rgb from{0, 0, 0}, to{1, 1, 1};

    bool read(std::string_view word, std::string_view rest) {
        const auto whole = [&rest] {
            const float number = model::numberOf(model::wordOf(rest));
            return number > 0 ? static_cast<int>(std::min(number, 1e6f)) : 0;  // it may be "nan"
        };
        if (word == "LUT_3D_SIZE") cube = whole();
        else if (word == "LUT_1D_SIZE") steps = whole();
        else if (word == "DOMAIN_MIN") return readRgb(rest, from);
        else if (word == "DOMAIN_MAX") return readRgb(rest, to);
        else if (word == "LUT_3D_INPUT_RANGE" || word == "LUT_1D_INPUT_RANGE") {
            const std::string_view least = model::wordOf(rest), most = model::wordOf(rest);
            if (!isNumber(least) || !isNumber(most)) return false;
            from.fill(model::numberOf(least));
            to.fill(model::numberOf(most));
        }
        return true;  // a title, or something only one program knows
    }
};

// Each color by its own curve, for every color of a cube.
void fillFromCurves(const std::vector<float>& curves, int steps, Lut& lut) {
    lut.size = kFromCurves;
    std::array<std::array<float, kFromCurves>, 3> along{};
    for (size_t c = 0; c < 3; c++) {
        for (int i = 0; i < kFromCurves; i++) {
            const float place = static_cast<float>(i) / (kFromCurves - 1) * static_cast<float>(steps - 1);
            const auto before = static_cast<size_t>(place), after = std::min(before + 1, static_cast<size_t>(steps - 1));
            along[c][static_cast<size_t>(i)] = std::lerp(curves[before * 3 + c], curves[after * 3 + c], place - static_cast<float>(before));
        }
    }
    lut.rgb.reserve(static_cast<size_t>(kFromCurves) * kFromCurves * kFromCurves * 3);
    for (size_t blue = 0; blue < kFromCurves; blue++) {
        for (size_t green = 0; green < kFromCurves; green++) {
            for (size_t red = 0; red < kFromCurves; red++) lut.rgb.insert(lut.rgb.end(), {along[0][red], along[1][green], along[2][blue]});
        }
    }
}

}  // namespace

std::array<float, 3> Lut::colorAt(int red, int green, int blue) const {
    const auto place = (static_cast<size_t>(blue) * static_cast<size_t>(size) + static_cast<size_t>(green)) * static_cast<size_t>(size) + static_cast<size_t>(red);
    return {rgb[place * 3], rgb[place * 3 + 1], rgb[place * 3 + 2]};
}

Status readCube(std::string_view text, Lut& lut) {
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    Header header;
    std::vector<float> numbers;
    while (!text.empty()) {
        const std::string_view line = model::lineOf(text);
        std::string_view rest = line;
        const std::string_view word = model::wordOf(rest);
        if (word.empty() || word.front() == '#') continue;
        if (!isNumber(word)) {
            if (!header.read(word, rest)) return Status::failure("This LUT is damaged");
            continue;
        }
        if (header.cube > 0 && header.steps > 0) return Status::failure("LUTs with curves and a cube in one file cannot be read");
        if (header.cube == 0 && header.steps == 0) return Status::failure("This is not a .cube file");
        if (header.cube > kLargestLut || header.steps > kMostSteps) return Status::failure("This LUT is too large");
        Rgb rgb;
        if (!readRgb(line, rgb)) return Status::failure("This LUT is damaged");
        numbers.insert(numbers.end(), rgb.begin(), rgb.end());
    }
    const auto side = static_cast<size_t>(header.cube), steps = static_cast<size_t>(header.steps);
    if (side < 2 && steps < 2) return Status::failure("This is not a .cube file");
    if (numbers.size() != (side > 0 ? side * side * side : steps) * 3) return Status::failure("This LUT is damaged or was not copied to its end");
    Lut read;
    read.from = header.from;
    read.to = header.to;
    for (size_t c = 0; c < 3; c++) {
        if (!(read.to[c] > read.from[c])) return Status::failure("This LUT is damaged");
    }
    if (side > 0) {
        read.size = header.cube;
        read.rgb = std::move(numbers);
    } else {
        fillFromCurves(numbers, header.steps, read);
    }
    lut = std::move(read);
    return Status::success();
}

Status loadLut(const std::string& path, LutPtr& lut) {
    if (files::sizeOf(path) > kLargestFile) return Status::failure("This file is too large for a LUT");
    const std::optional<std::string> text = files::read(path);
    if (!text) return Status::failure("The file cannot be read");
    auto read = std::make_shared<Lut>();
    if (Status status = readCube(*text, *read); !status.ok()) return status;
    lut = std::move(read);
    return Status::success();
}

}  // namespace kortavo::media
