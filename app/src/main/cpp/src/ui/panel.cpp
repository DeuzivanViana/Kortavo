#include "ui/panel.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "base/hsv.h"
#include "ui/panels.h"

namespace kortavo::ui {
namespace {

constexpr float kTile = 66, kTileLabel = 20, kTileGap = 8, kDot = 28, kDotGap = 10;
constexpr int kRest = 22;              // pictures long
constexpr size_t kLater = 3;           // pictures, for each one after the first

constexpr std::array<uint32_t, 20> kColors{0xFFFFFF, 0xC9CDD3, 0x7A818B, 0x33373D, 0x000000, 0xFF5238, 0xFF8A3D, 0xFFC234, 0xFFE94D, 0xB6E34B,
                                           0x3CC46B, 0x18A999, 0x36C5F0, 0x2F7FF0, 0x4B4FE0, 0x8A56E8, 0xD158D6, 0xFF6FA5, 0x8C5A3C, 0x173A5E};

}  // namespace

void ClipPanel::tune(Painter& p, const Rect& rect, std::string_view text, float value, const SliderRange& range, std::string_view shown, Set set) const {
    studio::Session& session = this->session();
    p.slider(rect, text, value, range, shown,
             [&session, set = std::move(set), what = std::string(text)](float to) {
                 session.tweak(what, [&](timeline::Clip& clip, Micros local) { set(clip, local, to); });
             },
             [&session] { session.release(); });
}

void ClipPanel::animate(Painter& p, Column& rows, std::string_view id) const {
    const timeline::Property& property = timeline::property(id);
    if (property.fits(clip()) && PropertyView(property, clip()).exists()) animate(p, rows.row(), property);
}

void ClipPanel::animate(Painter& p, const Rect& rect, const timeline::Property& property) const {
    const timeline::Animated* value = property.of(clip());
    if (value == nullptr) return;
    const PropertyView view(property, clip());
    const float now = value->at(local());
    const bool isKey = value->keyAt(local()) != nullptr;
    Rect line = rect;
    p.iconButton(line.cutRight(p.u(30)).movedBy(p.u(4), 0), isKey ? Icon::KeyframeOn : Icon::Keyframe,
                 [this, &property, isKey] {
                     session().tweak(std::string("key ") + std::string(property.id), [&](timeline::Clip& changed, Micros at) { switchKey(*property.of(changed), at, !isKey); });
                     session().release();
                 },
                 value->isAnimated() ? color::key : color::faint);
    tune(p, line, view.label, view.toSlider(now), view.slider(), view.text(now), [&property, view](timeline::Clip& changed, Micros at, float to) { property.of(changed)->set(at, view.fromSlider(to)); });
}

void switchKey(timeline::Animated& value, Micros at, bool on) {
    if (on) value.addKey({at, value.at(at), {}});
    else value.removeKey(at);
}

void ClipPanel::toggle(Painter& p, const Rect& rect, std::string_view text, bool on, std::function<void(timeline::Clip&)> change) const {
    p.toggle(rect, text, on, [this, change = std::move(change)] { apply(change); });
}

void ClipPanel::apply(const std::function<void(timeline::Clip&)>& change) const {
    session().change([&](timeline::Project& project) {
        if (timeline::Clip* clip = project.clip(clip_)) change(*clip);
    });
}

Column::Column(Painter& p, const Rect& rect, Scroll& scroll, float& length) : p_(p), rect_(rect), length_(length), clipped_(p, rect) {
    p.scroll(rect, scroll, length, Axis::Down);
    top_ = y_ = rect.y - scroll.at;
}

Rect Column::row(float units) {
    const Rect place{rect_.x, y_, rect_.w, p_.u(units)};
    y_ += place.h;
    return place;
}

int momentAt(double seconds, size_t number, bool isLoop, bool backwards) {
    constexpr int kMoments = engine::Samples::kMoments;
    const auto tick = static_cast<int64_t>(seconds / kPictureTime);
    if (isLoop) return static_cast<int>(tick % kMoments);
    constexpr int kRound = kMoments + kRest;
    const int moment = std::min(static_cast<int>((tick + kRound - static_cast<int64_t>(number * kLater % kRound)) % kRound), kMoments - 1);
    return backwards ? kMoments - 1 - moment : moment;
}

int swingAt(double seconds) {
    constexpr int kLast = engine::Samples::kMoments - 1;
    const auto tick = static_cast<int>(static_cast<int64_t>(seconds / kPictureTime) % (2 * kLast));
    return tick <= kLast ? tick : 2 * kLast - tick;
}

void drawTiles(Painter& p, const Rect& rect, engine::Samples& samples, engine::SampleKind kind, const std::vector<Tile>& tiles, std::string_view current, bool none, Scroll& scroll,
               const std::function<void(const std::string&)>& pick, bool backwards, const std::function<void(const std::string&)>& more) {
    const bool isLoop = kind == engine::SampleKind::Loop, moves = engine::isFilm(kind);
    if (moves) p.lookAgainIn(kPictureTime);
    const auto pictureOf = [&](size_t number) { return static_cast<size_t>(engine::isBackdrop(kind) ? swingAt(p.seconds) : momentAt(p.seconds, number, isLoop, backwards)); };
    std::vector<Tile> all;
    if (none) all.push_back({"", "None"});
    all.insert(all.end(), tiles.begin(), tiles.end());
    const float gap = p.u(kTileGap);
    const auto columns = static_cast<size_t>(std::max(3.0f, (rect.w + gap) / (p.u(kTile) + gap)));
    const float side = (rect.w - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns), height = side + p.u(kTileLabel) + gap;
    const Painter::Clipped clipped = p.clip(rect);
    p.scroll(rect, scroll, static_cast<float>((all.size() + columns - 1) / columns) * height, Axis::Down);
    for (size_t i = 0; i < all.size(); i++) {
        const Rect box{rect.x + static_cast<float>(i % columns) * (side + gap), rect.y + static_cast<float>(i / columns) * height - scroll.at, side, side};
        const Rect whole{box.x, box.y, side, height};
        if (!p.visible(whole)) continue;
        const bool on = all[i].id == current;
        p.canvas.fill(box, color::raised, p.u(radius::medium));
        if (all[i].id.empty()) p.icon(box, Icon::Close, color::muted);
        else if (const auto film = samples.film(kind, all[i].id)) p.canvas.picture((*film)[film->size() > 1 ? pictureOf(i) : 0], box, p.u(radius::medium));
        if (on) p.canvas.outline(box, color::accent, p.u(radius::medium), p.u(2));
        p.label({box.x, box.bottom() + p.u(2), side, p.u(kTileLabel - 2)}, all[i].label, Font::Small, on ? color::text : color::muted, Side::Center);
        p.onTap(whole, [pick, id = std::string(all[i].id)] { pick(id); });
        if (!more) continue;
        const float button = p.u(30), disc = p.u(24);
        const Rect corner{box.right() - button, box.y, button, button};
        p.canvas.fill({corner.center().x - disc / 2, corner.center().y - disc / 2, disc, disc}, color::background.withAlpha(0.65f), disc / 2);
        p.iconButton(corner, Icon::More, [more, id = std::string(all[i].id)] { more(id); });
    }
}

void drawEntry(Painter& p, const Rect& row, Icon icon, std::string_view name, std::string_view about, Painter::Action action, bool leadsOn) {
    p.canvas.fill(row, color::raised, p.u(radius::medium));
    Rect inner = row.inset(p.u(12), p.u(7));
    p.icon(inner.cutLeft(p.u(26)), icon, color::accent);
    inner.cutLeft(p.u(12));
    if (leadsOn) p.icon(inner.cutRight(p.u(20)), Icon::Forward, color::faint, 16);
    p.label(inner.cutTop(inner.h / 2), name);
    p.label(inner, about, Font::Small, color::muted);
    p.onTap(row, std::move(action));
}

void drawWheel(Painter& p, const Rect& box, Color current, bool on) {
    static const auto wheel = [] {
        constexpr int kSide = 64;
        auto pixels = std::make_shared<Pixels>(Pixels::blank(kSide, kSide));
        for (int y = 0; y < kSide; y++) {
            for (int x = 0; x < kSide; x++) {
                const float angle = std::atan2(static_cast<float>(y) - kSide / 2 + 0.5f, static_cast<float>(x) - kSide / 2 + 0.5f);
                const Color color = Hsv{angle * 180 / std::numbers::pi_v<float> + 180, 0.85f, 1}.color();
                std::copy_n(std::array{color.r, color.g, color.b, color.a}.data(), 4, pixels->at(x, y));
            }
        }
        return std::shared_ptr<const Pixels>(std::move(pixels));
    }();
    p.canvas.picture(wheel, box, box.w / 2);
    const Rect middle = box.centered(box.w * 0.56f);
    p.canvas.fill(middle, current.withAlpha(1), middle.w / 2);
    p.canvas.outline(middle, color::onPicture, middle.w / 2, p.u(1.5f));
    if (on) p.canvas.outline(box.inset(-p.u(3), -p.u(3)), color::bright, box.w / 2 + p.u(3), p.u(2));
}

namespace {

std::vector<Color> colorsToChoose(const storage::Preferences& preferences) {
    std::vector<Color> colors;
    for (const uint32_t kept : preferences.colors) colors.push_back(Color::fromHex(kept));
    for (const uint32_t ready : kColors) {
        if (std::find(preferences.colors.begin(), preferences.colors.end(), ready) == preferences.colors.end()) colors.push_back(Color::fromHex(ready));
    }
    return colors;
}

}  // namespace

void drawKeptColors(Painter& p, const storage::Preferences& preferences, const Rect& rect, Color current, Scroll& scroll, const std::function<void(Color)>& pick) {
    const std::vector<Color> colors = colorsToChoose(preferences);
    const float dot = p.u(kDot), step = dot + p.u(kDotGap);
    const Painter::Clipped clipped = p.clip(rect);
    p.scroll(rect, scroll, step * static_cast<float>(colors.size()), Axis::Across);
    for (size_t i = 0; i < colors.size(); i++) {
        const Color color = colors[i];
        const Rect place{rect.x + p.u(4) + static_cast<float>(i) * step - scroll.at, rect.center().y - dot / 2, dot, dot};
        if (!p.visible(place)) continue;
        p.canvas.fill(place, color, dot / 2);
        const bool on = color == current.withAlpha(1);
        p.canvas.outline(on ? place.inset(-p.u(3), -p.u(3)) : place, on ? color::bright : color::line, dot / 2 + (on ? p.u(3) : 0), p.u(on ? 2 : 1));
        p.onTap(place.inset(-p.u(4), -p.u(4)), [pick, color] { pick(color); });
    }
}

void drawColors(Painter& p, Desk& desk, const Rect& rect, Color current, Scroll& scroll, const std::function<void(Color)>& pick) {
    const storage::Preferences& preferences = desk.session().tools().preferences.get();
    const std::vector<Color> colors = colorsToChoose(preferences);
    const bool isAnother = std::find(colors.begin(), colors.end(), current.withAlpha(1)) == colors.end();
    Rect rest = rect;
    const Rect wheel = rest.cutLeft(p.u(kDot + kDotGap));
    drawWheel(p, Rect{wheel.x + p.u(4), wheel.center().y - p.u(kDot) / 2, p.u(kDot), p.u(kDot)}, current, isAnother);
    p.onTap(wheel, [&desk, current, pick] { desk.open(panels::color(desk, current, pick)); });
    drawKeptColors(p, preferences, rest, current, scroll, pick);
}

}  // namespace kortavo::ui
