#include "platform/text_artist.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include <optional>

#include "base/text.h"

namespace kortavo::platform {
namespace {

using timeline::Align;
using timeline::Karaoke;

constexpr size_t kMostRecent = 64, kMostBytes = 64 << 20;  // of the pictures that are kept: large ones are fewer
constexpr size_t kAlwaysKept = 8;                          // however large, or a moment that shows them all would draw them anew
constexpr int kLargestSide = 4096;                 // of a picture
constexpr int kSmallestSize = 6, kLargestSize = 600;  // of the letters, in pixels
constexpr float kSmallestPart = 0.001f;               // of the canvas height, for letters
constexpr float kSpokenGlow = 0.32f;  // around the word being said, as a part of the size
constexpr float kDimmed = 0.38f;      // the opacity of the words beside it
constexpr float kMarkRoom = 0.14f, kMostMarkRoom = kMarkRoom * 1.6f;  // around the word, as parts of the size

SDL_Color toSdl(Color color) { return {color.r, color.g, color.b, color.a}; }

// `color` over the pixel, both with alpha that is not multiplied in.
void blend(uint8_t* pixel, const uint8_t* color, unsigned alpha) {
    if (alpha == 0) return;
    const unsigned under = pixel[3] * (255 - alpha) / 255, total = alpha + under;
    for (int c = 0; c < 3; c++) pixel[c] = static_cast<uint8_t>((color[c] * alpha + pixel[c] * under) / total);
    pixel[3] = static_cast<uint8_t>(total);
}

// With `tint`, only the shape of the surface counts, in that color.
void stamp(Pixels& picture, const SDL_Surface* surface, int left, int top, const Color* tint) {
    if (surface == nullptr) return;
    const uint8_t shade[3] = {tint != nullptr ? tint->r : uint8_t{0}, tint != nullptr ? tint->g : uint8_t{0}, tint != nullptr ? tint->b : uint8_t{0}};
    for (int y = std::max(0, -top); y < surface->h && top + y < picture.height; y++) {
        const auto* row = static_cast<const uint8_t*>(surface->pixels) + y * surface->pitch;
        for (int x = std::max(0, -left); x < surface->w && left + x < picture.width; x++) {
            const uint8_t* source = row + x * 4;
            const unsigned alpha = tint != nullptr ? source[3] * tint->a / 255u : source[3];
            blend(picture.at(left + x, top + y), tint != nullptr ? shade : source, alpha);
        }
    }
}

// `line`: only the edge, this wide; 0: all of it.
void fillBox(Pixels& picture, float left, float top, float width, float height, float radius, Color color, float line = 0) {
    const uint8_t shade[3] = {color.r, color.g, color.b};
    const float middleX = left + width / 2, middleY = top + height / 2;
    radius = std::min({radius, width / 2, height / 2});
    for (int y = std::max(0, static_cast<int>(top)); y < std::min(picture.height, static_cast<int>(top + height) + 1); y++) {
        for (int x = std::max(0, static_cast<int>(left)); x < std::min(picture.width, static_cast<int>(left + width) + 1); x++) {
            const float dx = std::fabs(static_cast<float>(x) + 0.5f - middleX) - width / 2 + radius;
            const float dy = std::fabs(static_cast<float>(y) + 0.5f - middleY) - height / 2 + radius;
            const float distance = std::hypot(std::max(dx, 0.0f), std::max(dy, 0.0f)) + std::min(std::max(dx, dy), 0.0f) - radius;
            const float outside = line > 0 ? std::fabs(distance + line / 2) - line / 2 : distance;
            blend(picture.at(x, y), shade, static_cast<unsigned>(std::clamp(0.5f - outside, 0.0f, 1.0f) * static_cast<float>(color.a)));
        }
    }
}

struct Spot {
    float x = 0, y = 0;
};

// A round pen along `path`.
void drawLine(Pixels& picture, const std::vector<Spot>& path, float width, Color color) {
    // Where two pieces of the path meet, neither covers more than one alone.
    std::vector<uint8_t> cover(static_cast<size_t>(picture.width) * static_cast<size_t>(picture.height));
    const float reach = width / 2 + 1;
    const auto within = [](float value, int most) { return static_cast<int>(std::clamp(value, 0.0f, static_cast<float>(most))); };
    for (size_t i = 1; i < path.size(); i++) {
        const Spot a = path[i - 1], b = path[i];
        const float alongX = b.x - a.x, alongY = b.y - a.y, squared = std::max(alongX * alongX + alongY * alongY, 1e-6f);
        const int right = within(std::max(a.x, b.x) + reach, picture.width), bottom = within(std::max(a.y, b.y) + reach, picture.height);
        for (int y = within(std::min(a.y, b.y) - reach, picture.height); y < bottom; y++) {
            for (int x = within(std::min(a.x, b.x) - reach, picture.width); x < right; x++) {
                const float fromX = static_cast<float>(x) + 0.5f - a.x, fromY = static_cast<float>(y) + 0.5f - a.y;
                const float part = std::clamp((fromX * alongX + fromY * alongY) / squared, 0.0f, 1.0f);
                const float covered = std::clamp(width / 2 + 0.5f - std::hypot(fromX - alongX * part, fromY - alongY * part), 0.0f, 1.0f);
                uint8_t& known = cover[static_cast<size_t>(y) * static_cast<size_t>(picture.width) + static_cast<size_t>(x)];
                known = std::max(known, static_cast<uint8_t>(covered * 255));
            }
        }
    }
    const uint8_t paint[3] = {color.r, color.g, color.b};
    for (size_t i = 0; i < cover.size(); i++) blend(picture.rgba.data() + i * 4, paint, cover[i] * color.a / 255u);
}

// The part of the line by hand around or under a word, `drawn` from 0 to 1.
std::vector<Spot> lineByHand(Karaoke karaoke, float left, float top, float width, float height, float size, float markSize, float drawn) {
    constexpr int kSpots = 60;
    constexpr float kTurn = 2 * std::numbers::pi_v<float>;
    const float room = size * kMarkRoom * markSize;
    std::vector<Spot> path;
    if (drawn <= 0) return path;
    for (int i = 0; i <= kSpots; i++) {
        const float part = drawn * static_cast<float>(i) / kSpots;
        if (karaoke == Karaoke::Squiggle) {
            path.push_back({left + width * part, top + height * 0.93f + size * 0.045f * std::sin(part * width / (size * 0.32f) * kTurn)});
            continue;
        }
        // A little more than once around, and wider at the end, as a hand does.
        const float angle = kTurn * (part * 1.08f - 0.32f), wider = room * (0.7f + 0.5f * part);
        path.push_back({left + width / 2 + std::cos(angle) * (width / 2 + wider), top + height / 2 + std::sin(angle) * (height / 2 + wider * 0.35f)});
    }
    return path;
}

// Those whose letters take a color that is read on what lies under them.
bool changesInk(Karaoke karaoke) { return karaoke == Karaoke::Pill || karaoke == Karaoke::PillJump || karaoke == Karaoke::Slide; }

struct Mark {
    float left = 0, top = 0, width = 0, height = 0;
    float corner = 0;  // its radius, unless the user chose another
    float line = 0;    // only the edge, this wide; 0: all of it
};

// What lies under the word being said, whose letters take `width` and `height` from `left` and `top`.
std::optional<Mark> markUnder(Karaoke karaoke, float left, float top, float width, float height, float size, const timeline::TextStyle& style) {
    const float room = size * kMarkRoom * style.markSize;
    switch (karaoke) {
        case Karaoke::Box:
        case Karaoke::BoxTilt:
        case Karaoke::Slide: return Mark{left - room, top - room / 2, width + room * 2, height + room, size * 0.2f};
        case Karaoke::Pill:
        case Karaoke::PillJump: return Mark{left - room * 1.6f, top - room / 4, width + room * 3.2f, height + room / 2, height};
        case Karaoke::Frame: return Mark{left - room, top - room / 2, width + room * 2, height + room, size * 0.16f, size * 0.07f * style.markLine};
        case Karaoke::Underline: return Mark{left, top + height * 0.9f, width, size * 0.11f * style.markLine, size};
        case Karaoke::Swipe: {
            const float high = height * std::min(0.42f * style.markSize, 0.9f);
            return Mark{left - room * 0.7f, top + height * 0.67f - high / 2, width + room * 1.4f, high, size * 0.05f};
        }
        default: return std::nullopt;
    }
}

Mark between(const Mark& a, const Mark& b, float way) {
    const auto mix = [way](float from, float to) { return from + (to - from) * way; };
    return {mix(a.left, b.left), mix(a.top, b.top), mix(a.width, b.width), mix(a.height, b.height), b.corner, b.line};
}

void paintMark(Pixels& picture, const Mark& mark, Karaoke karaoke, const timeline::TextStyle& style) {
    const float corner = style.markCorner < 0 ? mark.corner : style.markCorner * mark.height / 2;
    fillBox(picture, mark.left, mark.top, mark.width, mark.height, corner, karaoke == Karaoke::Swipe ? style.highlight.withAlpha(0.9f) : style.highlight, mark.line);
}

// Letters that are read on this color.
Color inkOn(Color ground) { return ground.r * 299 + ground.g * 587 + ground.b * 114 > 140'000 ? Color::fromHex(0x121212) : Color::fromHex(0xFFFFFF); }

// The word the mark lies under: while it slides, the one it covers more of.
int markedWord(const render::TextSource& source) { return source.step * 2 < render::TextSource::kSteps ? source.spokenWord - 1 : source.spokenWord; }

// The color of a word that does not have that of the style. `after`: how many words after the one being said.
std::optional<Color> colorOf(int after, const render::TextSource& source) {
    const Color highlight = source.style.highlight;
    if (source.spokenWord < 0) return std::nullopt;
    if (source.karaoke == Karaoke::Slide) return after == markedWord(source) - source.spokenWord ? std::optional(inkOn(highlight)) : std::nullopt;
    if (source.karaoke == Karaoke::Trail) return after <= 0 ? std::optional(highlight) : std::nullopt;
    if (after != 0) return std::nullopt;
    switch (source.karaoke) {
        case Karaoke::Color:
        case Karaoke::Grow:
        case Karaoke::Spotlight:
        case Karaoke::Jump:
        case Karaoke::Tilt:
        case Karaoke::Turn:
        case Karaoke::Stamp:
        case Karaoke::Stretch:
        case Karaoke::Impact:
        case Karaoke::Glitch:
        case Karaoke::Ripple:
        case Karaoke::Typing:
        case Karaoke::Flip:
        case Karaoke::Heartbeat:
        case Karaoke::RiseFall:
        case Karaoke::Secret:
        case Karaoke::Slots:
        case Karaoke::Magnet:
        case Karaoke::Magnifier:
        case Karaoke::Rubber: return highlight;
        case Karaoke::Pill:
        case Karaoke::PillJump: return inkOn(highlight);
        default: return std::nullopt;
    }
}

// White letters in the colors of a line: `from` at its top, `to` at its bottom. Emoji keep their drawing.
void shade(SDL_Surface* surface, Color from, Color to) {
    if (surface == nullptr) return;
    for (int y = 0; y < surface->h; y++) {
        // The letters themselves are in the middle of the line.
        const float down = std::clamp((static_cast<float>(y) / static_cast<float>(std::max(surface->h - 1, 1)) - 0.22f) / 0.56f, 0.0f, 1.0f);
        const auto between = [down](uint8_t a, uint8_t b) { return static_cast<unsigned>(static_cast<float>(a) + (static_cast<float>(b) - static_cast<float>(a)) * down); };
        const unsigned row[4] = {between(from.r, to.r), between(from.g, to.g), between(from.b, to.b), between(from.a, to.a)};
        auto* pixel = static_cast<uint8_t*>(surface->pixels) + y * surface->pitch;
        for (int x = 0; x < surface->w * 4; x++) pixel[x] = static_cast<uint8_t>(pixel[x] * row[x % 4] / 255);
    }
}

// How much of the picture is covered, softened in one direction by the mean of `radius` neighbors on each side.
void soften(std::vector<uint8_t>& cover, int length, int lines, int step, int lineStep, int radius) {
    std::vector<uint8_t> line(static_cast<size_t>(length));
    for (int l = 0; l < lines; l++) {
        uint8_t* first = cover.data() + static_cast<ptrdiff_t>(l) * lineStep;
        for (int i = 0; i < length; i++) line[static_cast<size_t>(i)] = first[static_cast<ptrdiff_t>(i) * step];
        int sum = 0;
        for (int i = 0; i < std::min(radius, length); i++) sum += line[static_cast<size_t>(i)];
        for (int i = 0; i < length; i++) {
            if (i + radius < length) sum += line[static_cast<size_t>(i + radius)];
            if (i - radius - 1 >= 0) sum -= line[static_cast<size_t>(i - radius - 1)];
            first[static_cast<ptrdiff_t>(i) * step] = static_cast<uint8_t>(sum / (2 * radius + 1));
        }
    }
}

// Light around what `shapes` covers.
void shine(Pixels& picture, const Pixels& shapes, float reach, Color color) {
    std::vector<uint8_t> cover(static_cast<size_t>(shapes.width) * static_cast<size_t>(shapes.height));
    for (size_t i = 0; i < cover.size(); i++) cover[i] = shapes.rgba[i * 4 + 3];
    constexpr int kPasses = 3;  // close to a bell
    const int radius = std::max(1, static_cast<int>(reach / kPasses));
    for (int pass = 0; pass < kPasses; pass++) {
        soften(cover, shapes.width, shapes.height, 1, shapes.width, radius);
        soften(cover, shapes.height, shapes.width, shapes.width, 1, radius);
    }
    const uint8_t paint[3] = {color.r, color.g, color.b};
    for (size_t i = 0; i < cover.size(); i++) blend(picture.rgba.data() + i * 4, paint, std::min(255u, cover[i] * 2u) * color.a / 255);
}

// Latin, Greek and Cyrillic letters become capitals; that covers what has them on a keyboard.
std::string capitals(std::string_view text) {
    std::string result;
    for (size_t at = 0; at < text.size();) {
        const size_t next = nextCharacter(text, at);
        std::string letter(text.substr(at, next - at));
        if (letter.size() == 1 && letter[0] >= 'a' && letter[0] <= 'z') letter[0] = static_cast<char>(letter[0] - 32);
        if (letter.size() == 2) {
            unsigned code = (static_cast<unsigned char>(letter[0]) & 0x1Fu) << 6 | (static_cast<unsigned char>(letter[1]) & 0x3Fu);
            if ((code >= 0xE0 && code <= 0xFE && code != 0xF7) || (code >= 0x3B1 && code <= 0x3C9 && code != 0x3C2) || (code >= 0x430 && code <= 0x44F)) code -= 32;
            else if (code >= 0x450 && code <= 0x45F) code -= 80;
            else if (code >= 0x100 && code <= 0x137) code &= ~1u;
            letter = {static_cast<char>(0xC0 | code >> 6), static_cast<char>(0x80 | (code & 0x3F))};
        }
        result += letter;
        at = next;
    }
    return result;
}

}  // namespace

render::TextPicture TextArtist::paint(const render::TextSource& source, int canvasHeight) {
    const auto found = std::find_if(recent_.begin(), recent_.end(), [&](const Painted& p) { return p.canvasHeight == canvasHeight && p.source == source; });
    if (found != recent_.end()) {
        recent_.splice(recent_.begin(), recent_, found);
        return recent_.front().picture;
    }
    const Page page = pageOf(source, canvasHeight);
    recent_.push_front({source, canvasHeight, {std::make_shared<const Pixels>(draw(source, page)), page.density}});
    size_t count = 0, bytes = 0;
    const auto tooMuch = std::find_if(recent_.begin(), recent_.end(), [&](const Painted& p) {
        bytes += p.picture.pixels->rgba.size();
        return ++count > kMostRecent || (count > kAlwaysKept && bytes > kMostBytes);
    });
    recent_.erase(tooMuch, recent_.end());
    return recent_.front().picture;
}

std::vector<TextArtist::Line> TextArtist::layOut(const render::TextSource& source, const FontBook::Face& face, float maxWidth) {
    const auto widthOf = [&](std::string_view text) { return static_cast<float>(book_.width(face, text)); };
    const float space = widthOf(" ");
    std::vector<Line> lines;
    int number = 0;
    size_t characters = 0;
    for (const std::string& paragraph : linesOf(source.style.uppercase ? capitals(source.text) : source.text)) {
        Line* line = &lines.emplace_back();
        for (std::string& text : wordsOf(paragraph)) {
            const float width = widthOf(text);
            if (!line->words.empty() && line->width + space + width > maxWidth) line = &lines.emplace_back();
            const float x = line->words.empty() ? 0 : line->width + space;
            const size_t length = characterCount(text) + 1;
            line->words.push_back({std::move(text), number++, x, width, characters});
            line->width = x + width;
            characters += length;
        }
    }
    return lines;
}

float TextArtist::Page::left(const Line& line, Align align) const {
    const float free = widest - line.width;
    return pad + (align == Align::Left ? 0 : align == Align::Right ? free : free / 2);
}

TextArtist::Page TextArtist::pageOf(const render::TextSource& source, int canvasHeight) {
    int size = std::clamp(static_cast<int>(std::lround(source.style.size * static_cast<float>(canvasHeight * source.detail))), kSmallestSize, kLargestSize);
    for (;;) {
        Page page = pageWith(source, size);
        const int side = std::max(page.width, page.height);
        if (side <= kLargestSide) return page;
        if (size == kSmallestSize) return {};
        // Smaller letters for a picture that can be: it is drawn larger then, and only a little less sharp.
        size = std::clamp(static_cast<int>(static_cast<int64_t>(size) * kLargestSide / side), kSmallestSize, size - 1);
    }
}

TextArtist::Page TextArtist::pageWith(const render::TextSource& source, int letterSize) {
    const timeline::TextStyle& style = source.style;
    Page page;
    page.size = static_cast<float>(letterSize);
    page.density = page.size / std::max(style.size, kSmallestPart);
    page.face = {style.font, style.bold, style.italic, letterSize, 0};
    TTF_Font* font = book_.font(page.face);
    if (font == nullptr) return page;
    page.lines = layOut(source, page.face, source.maxWidth * page.density);
    page.outline = static_cast<int>(std::lround(style.outline * page.size));
    page.shadow = style.shadow * page.size;
    page.glow = std::ceil(std::max(style.glow, source.karaoke == Karaoke::Glow ? kSpokenGlow : 0.0f) * page.size);
    page.pad = std::ceil(page.size * 0.3f) + static_cast<float>(page.outline) + page.shadow + page.glow + std::ceil(std::max(style.markSize - 1, 0.0f) * kMostMarkRoom * page.size);
    page.letters = static_cast<float>(TTF_GetFontHeight(font));
    page.lineHeight = page.letters * style.lineSpacing;
    for (const Line& line : page.lines) page.widest = std::max(page.widest, line.width);
    page.width = static_cast<int>(std::ceil(page.widest + page.pad * 2));
    page.height = static_cast<int>(std::ceil(page.lineHeight * static_cast<float>(page.lines.size()) + page.pad * 2));
    if (page.widest <= 0) page.lines.clear();
    return page;
}

std::vector<render::TextPiece> TextArtist::pieces(const render::TextSource& source, int canvasHeight, bool letters) {
    const Page page = pageOf(source, canvasHeight);
    std::vector<render::TextPiece> pieces;
    int letter = 0;
    for (size_t i = 0; i < page.lines.size(); i++) {
        const std::vector<Word>& words = page.lines[i].words;
        const float left = page.left(page.lines[i], source.style.align), top = page.top(i);
        const float above = i == 0 ? 0 : page.pad + page.lineHeight * static_cast<float>(i);
        const float below = i + 1 == page.lines.size() ? static_cast<float>(page.height) : page.pad + page.lineHeight * static_cast<float>(i + 1);
        for (size_t w = 0; w < words.size(); w++) {
            const Word& word = words[w];
            const float begin = left + word.x, end = begin + word.width;
            // The space between two words is shared.
            const float from = w == 0 ? 0 : (left + words[w - 1].x + words[w - 1].width + begin) / 2;
            const float to = w + 1 == words.size() ? static_cast<float>(page.width) : (end + left + words[w + 1].x) / 2;
            const float middle = top + page.letters / 2;
            if (!letters) {
                pieces.push_back({word.number, -1, from, above, to, below, (begin + end) / 2, middle});
                continue;
            }
            float before = 0;
            for (size_t at = 0; at < word.text.size();) {
                const bool isFirst = at == 0;
                at = nextCharacter(word.text, at);
                const bool isLast = at >= word.text.size();
                const float after = isLast ? word.width : static_cast<float>(book_.width(page.face, std::string_view(word.text).substr(0, at)));
                pieces.push_back({word.number, letter++, isFirst ? from : begin + before, above, isLast ? to : begin + after, below, begin + (before + after) / 2, middle});
                before = after;
            }
        }
    }
    return pieces;
}

Pixels TextArtist::draw(const render::TextSource& source, const Page& page) {
    using Part = render::TextSource::Part;
    const timeline::TextStyle& style = source.style;
    if (page.lines.empty()) return {};
    const float size = page.size, letters = page.letters, shadow = page.shadow;
    const int outline = page.outline;
    const FontBook::Face& face = page.face;
    Pixels picture = Pixels::blank(page.width, page.height);
    if (style.box.a > 0 && source.part != Part::Letters) {
        fillBox(picture, page.glow, page.glow, static_cast<float>(page.width) - 2 * page.glow, static_cast<float>(page.height) - 2 * page.glow, size * 0.28f, style.box);
    }
    if (source.part == Part::Box) return picture;

    // Words that nobody may read yet.
    const auto isHidden = [&](const Word& word) { return source.karaoke == Karaoke::Redacted && word.number > source.spokenWord; };
    if (source.karaoke == Karaoke::Redacted) {
        for (size_t i = 0; i < page.lines.size(); i++) {
            const float left = page.left(page.lines[i], style.align);
            for (const Word& word : page.lines[i].words) {
                if (!isHidden(word) || word.firstCharacter >= source.characters) continue;
                const float room = size * 0.05f * style.markSize, high = letters * 0.62f + room * 2;
                fillBox(picture, left + word.x - room, page.top(i) + (letters - high) / 2, word.width + room * 2, high, std::max(style.markCorner, style.markCorner < 0 ? 0.1f : 0.0f) * high / 2, style.highlight);
            }
        }
    }

    // Calls `each(word, left, top)` for the words that are seen.
    const auto forEachWord = [&](auto each) {
        for (size_t i = 0; i < page.lines.size(); i++) {
            const float left = page.left(page.lines[i], style.align);
            for (const Word& word : page.lines[i].words) {
                if ((source.karaoke == Karaoke::OneByOne || source.karaoke == Karaoke::Typing) && word.number > source.spokenWord) continue;
                if (word.firstCharacter >= source.characters || isHidden(word)) continue;
                Word seen = word;
                size_t written = source.characters - word.firstCharacter;
                if (source.karaoke == Karaoke::Typing && word.number == source.spokenWord) written = std::min(written, source.spokenLetters);
                if (written < characterCount(word.text)) {
                    size_t end = 0;
                    for (size_t n = 0; n < written; n++) end = nextCharacter(word.text, end);
                    seen.text.resize(end);
                }
                if (seen.text.empty()) continue;
                // The space between lines is half above and half below each.
                each(seen, left + word.x, page.top(i));
            }
        }
    };

    const auto isSpoken = [&](const Word& word) { return word.number == source.spokenWord; };
    std::optional<Mark> from, under;
    forEachWord([&](const Word& word, float left, float top) {
        if (isSpoken(word)) under = markUnder(source.karaoke, left, top, word.width, letters, size, style);
        else if (word.number + 1 == source.spokenWord) from = markUnder(source.karaoke, left, top, word.width, letters, size, style);
    });
    if (under) paintMark(picture, from && source.step < render::TextSource::kSteps ? between(*from, *under, static_cast<float>(source.step) / render::TextSource::kSteps) : *under, source.karaoke, style);
    if (source.karaoke == Karaoke::Circled || source.karaoke == Karaoke::Squiggle) {
        forEachWord([&](const Word& word, float left, float top) {
            if (!isSpoken(word)) return;
            const float drawn = static_cast<float>(source.step) / render::TextSource::kSteps;
            drawLine(picture, lineByHand(source.karaoke, left, top, word.width, letters, size, style.markSize, drawn), size * 0.065f * style.markLine, style.highlight);
        });
    }
    // Letters that took the color for what lies under them need no other help to be read.
    const auto stands = [&](const Word& word) { return !(changesInk(source.karaoke) && word.number == markedWord(source)); };
    FontBook::Face around = face;
    around.outline = outline;
    const auto toPixel = [](float value) { return static_cast<int>(std::lround(value)); };
    if (page.glow > 0) {
        Pixels shapes = Pixels::blank(page.width, page.height);
        forEachWord([&](const Word& word, float left, float top) {
            stamp(shapes, book_.render(around, word.text, toSdl(style.glowColor)).get(), toPixel(left) - outline, toPixel(top) - outline, nullptr);
        });
        if (style.glow > 0) shine(picture, shapes, std::ceil(style.glow * size), style.glowColor);
        if (source.karaoke == Karaoke::Glow) {
            Pixels one = Pixels::blank(page.width, page.height);
            forEachWord([&](const Word& word, float left, float top) {
                if (isSpoken(word)) stamp(one, book_.render(around, word.text, toSdl(style.highlight)).get(), toPixel(left) - outline, toPixel(top) - outline, nullptr);
            });
            shine(picture, one, page.glow, style.highlight);
        }
    }
    if (shadow > 0) {
        forEachWord([&](const Word& word, float left, float top) {
            if (!stands(word)) return;
            stamp(picture, book_.render(around, word.text, toSdl(Color{})).get(), toPixel(left + shadow) - outline, toPixel(top + shadow) - outline, &style.shadowColor);
        });
    }
    if (outline > 0) {
        forEachWord([&](const Word& word, float left, float top) {
            if (!stands(word)) return;
            stamp(picture, book_.render(around, word.text, toSdl(style.outlineColor)).get(), toPixel(left) - outline, toPixel(top) - outline, &style.outlineColor);
        });
    }
    forEachWord([&](const Word& word, float left, float top) {
        const std::optional<Color> own = colorOf(word.number - source.spokenWord, source);
        const bool blends = style.second.a > 0 && !own;
        const SurfaceHandle letters = book_.render(face, word.text, toSdl(own ? *own : blends ? Color::fromHex(0xFFFFFF) : style.color));
        if (blends) shade(letters.get(), style.color, style.second);
        // Said later: there, but faint.
        const Color dimmed = style.color.withAlpha(kDimmed);
        if (source.karaoke == Karaoke::Spotlight && !isSpoken(word)) stamp(picture, letters.get(), toPixel(left), toPixel(top), &dimmed);
        else stamp(picture, letters.get(), toPixel(left), toPixel(top), nullptr);
        if (source.karaoke != Karaoke::Sweep || !isSpoken(word) || source.spokenLetters == 0) return;
        size_t end = 0;
        for (size_t n = 0; n < source.spokenLetters && end < word.text.size(); n++) end = nextCharacter(word.text, end);
        stamp(picture, book_.render(face, std::string_view(word.text).substr(0, end), toSdl(style.highlight)).get(), toPixel(left), toPixel(top), nullptr);
    });
    return picture;
}

}  // namespace kortavo::platform
