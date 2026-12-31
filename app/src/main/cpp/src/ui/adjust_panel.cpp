#include <algorithm>
#include <array>
#include <cmath>

#include "base/hsv.h"
#include "edit/toning.h"
#include "studio/importer.h"
#include "ui/panels.h"

namespace kortavo::ui::panels {
namespace {

using timeline::Clip;
using timeline::Look;
using timeline::ToneCurve;
using timeline::ToneOf;

// Light and color: the usual numbers, curves, each hue by itself, and tables of colors out of files.
class AdjustPanel final : public ClipPanel {
public:
    using ClipPanel::ClipPanel;

    std::string_view title() const override { return "Adjust"; }
    float height() const override { return tab_ == Tab::Curves ? 384 : 300; }

    void draw(Painter& p, Rect rect) override {
        static constexpr std::array<std::string_view, 4> kTabs{"Basic", "Curves", "Colors", "LUT"};  // as Tab
        p.chips(rect.cutTop(p.u(34)), kTabs, static_cast<int>(tab_), tabs_, [this](int i) {
            tab_ = static_cast<Tab>(i);
            scroll_ = {};
        });
        rect.cutTop(p.u(6));
        switch (tab_) {
            case Tab::Basic: return drawBasic(p, rect);
            case Tab::Curves: return drawCurves(p, rect);
            case Tab::Colors: return drawHues(p, rect);
            case Tab::Luts: return drawLuts(p, rect);
        }
    }

    std::function<void()> forAll() override {
        return toItsTrack([](Look& look, const Look& like) {
            look.adjust = like.adjust;
            look.grading = like.grading;
        });
    }

private:
    enum class Tab { Basic, Curves, Colors, Luts };

    const timeline::GradingOf<timeline::Animated>& grading() const { return clip().look.grading; }

    void drawReset(Painter& p, const Rect& row, std::function<void(Look&)> reset) const {
        p.button(row.inset(0, p.u(3)), "Reset", [this, reset = std::move(reset)] { apply([&](Clip& c) { reset(c.look); }); }, ButtonStyle::Plain, Icon::Reset);
    }

    void drawBasic(Painter& p, const Rect& rect) {
        Column rows(p, rect, scroll_, length_);
        for (const std::string_view id : {"exposure", "contrast", "saturation", "temperature", "tint", "highlights", "shadows", "fade", "sharpness", "vignette", "grain"}) animate(p, rows, id);
        drawReset(p, rows.row(44), [](Look& look) { look.adjust = {}; });
    }

    // ---------------------------------------------------------------- curves

    // As ToneOf.
    static constexpr std::array<std::string_view, 4> kTones{"All", "Red", "Green", "Blue"};
    static constexpr std::array<uint32_t, 4> kInks{0xFFFFFF, 0xF0564E, 0x4FBF6B, 0x4F8DF0};

    const ToneCurve& curve() const { return grading().curves[static_cast<size_t>(tone_)]; }
    void changeCurve(const std::function<void(ToneCurve&)>& change) const {
        session().tweak("curve", [&, place = static_cast<size_t>(tone_)](Clip& c, Micros) { change(c.look.grading.curves[place]); });
    }

    void drawCurves(Painter& p, Rect rect) {
        p.chips(rect.cutTop(p.u(34)), kTones, static_cast<int>(tone_), tones_, [this](int i) {
            tone_ = static_cast<ToneOf>(i);
            point_ = kNoPoint;
        });
        rect.cutTop(p.u(6));
        if (point_ >= curve().size()) point_ = kNoPoint;  // undo may have taken it away
        Rect buttons = rect.cutRight(p.u(44));
        rect.cutRight(p.u(8));
        p.button(buttons.cutTop(p.u(44)), Icon::Reset, "Straight again", [this] {
            apply([place = static_cast<size_t>(tone_)](Clip& c) { c.look.grading.curves[place].clear(); });
        });
        if (edit::canRemoveTonePoint(curve(), point_)) {
            p.button(buttons.cutTop(p.u(44)), Icon::Delete, "Delete this point", [this] {
                changeCurve([this](ToneCurve& c) { edit::removeTonePoint(c, point_); });
                session().release();
                point_ = kNoPoint;
            });
        }
        drawGraph(p, rect);
    }

    // What the light is, from left to right, and what becomes of it, from the bottom up.
    void drawGraph(Painter& p, const Rect& rect) {
        p.canvas.fill(rect, color::raised, p.u(radius::medium));
        const Rect box = rect.inset(p.u(12), p.u(12));
        const auto placeOf = [&box](float x, float y) { return Point{box.x + x * box.w, box.bottom() - y * box.h}; };
        for (int i = 0; i <= 4; i++) {
            const float at = static_cast<float>(i) / 4;
            p.canvas.line(placeOf(at, 0), placeOf(at, 1), color::line.withAlpha(0.5f), p.u(1));
            p.canvas.line(placeOf(0, at), placeOf(1, at), color::line.withAlpha(0.5f), p.u(1));
        }
        p.canvas.line(placeOf(0, 0), placeOf(1, 1), color::line, p.u(1));
        // The others faintly, so that one sees all that is done.
        for (size_t i = 0; i < kTones.size(); i++) {
            if (i != static_cast<size_t>(tone_) && !grading().curves[i].empty()) drawLine(p, placeOf, grading().curves[i], inkOf(i).withAlpha(0.35f), 1.2f);
        }
        const Color ink = inkOf(static_cast<size_t>(tone_));
        drawLine(p, placeOf, curve(), ink, 2);
        for (size_t i = 0; i < curve().size(); i++) {
            const Point at = placeOf(curve()[i].x, curve()[i].y);
            const float side = p.u(i == point_ ? 15 : 11);
            const Rect dot{at.x - side / 2, at.y - side / 2, side, side};
            p.canvas.fill(dot, i == point_ ? ink : color::background, side / 2);
            p.canvas.outline(dot, ink, side / 2, p.u(2));
        }
        const float reach = p.u(24);
        p.onTouch(rect, [this, box, reach](Point at) {
            take(box, reach, at);
            session().release();
        });
        p.onDrag(rect, {.begin = [this, box, reach](Point at) {
                            session().pause();
                            take(box, reach, at);
                            if (point_ < curve().size()) start_ = curve()[point_];
                        },
                        .move = [this, box](Point, Point delta) {
                            changeCurve([&](ToneCurve& c) { edit::moveTonePoint(c, point_, {start_.x + delta.x / box.w, start_.y - delta.y / box.h}); });
                        },
                        .end = [this](Point) { session().release(); }});
    }

    static Color inkOf(size_t tone) { return tone == 0 ? color::text : Color::fromHex(kInks[tone]); }

    template <typename PlaceOf>
    static void drawLine(Painter& p, const PlaceOf& placeOf, const ToneCurve& curve, Color ink, float units) {
        constexpr int kSteps = 48;
        const auto at = [&](int i) {
            const float x = static_cast<float>(i) / kSteps;
            return placeOf(x, timeline::toneAt(curve, x));
        };
        for (int i = 1; i <= kSteps; i++) p.canvas.line(at(i - 1), at(i), ink, p.u(units));
    }

    // The point under the finger, or a new one there.
    void take(const Rect& box, float reach, Point at) {
        const timeline::TonePoint wanted{(at.x - box.x) / box.w, (box.bottom() - at.y) / box.h};
        changeCurve([&](ToneCurve& c) {
            if (c.size() < 2) c = {{0, 0}, {1, 1}};
            const auto away = [&](const timeline::TonePoint& point) { return std::hypot((point.x - wanted.x) * box.w, (point.y - wanted.y) * box.h); };
            const auto nearest = std::min_element(c.begin(), c.end(), [&](const auto& a, const auto& b) { return away(a) < away(b); });
            point_ = away(*nearest) <= reach ? static_cast<size_t>(nearest - c.begin()) : edit::addTonePoint(c, wanted);
        });
    }

    // ---------------------------------------------------------------- each hue by itself

    void drawHues(Painter& p, Rect rect) {
        Rect dots = rect.cutTop(p.u(44));
        const float step = dots.w / static_cast<float>(timeline::kHues.size()), dot = p.u(28);
        for (size_t i = 0; i < timeline::kHues.size(); i++) {
            const Rect place = dots.cutLeft(step), circle = place.centered(dot);
            const bool on = i == hue_;
            p.canvas.fill(circle, Hsv{timeline::kHues[i], 0.78f, 0.92f}.color(), dot / 2);
            p.canvas.outline(on ? circle.inset(-p.u(3), -p.u(3)) : circle, on ? color::bright : color::line, dot / 2 + (on ? p.u(3) : 0), p.u(on ? 2 : 1));
            if (grading().hues[i] != timeline::HueShiftOf<timeline::Animated>{}) p.canvas.fill(circle.centered(p.u(8)), color::onPicture, p.u(4));  // changed
            p.onTap(place, [this, i] { hue_ = i; });
        }
        rect.cutTop(p.u(4));
        Column rows(p, rect, scroll_, length_);
        for (const size_t number : {0, 1, 2}) animate(p, rows.row(), timeline::hueShift(hue_, number));
        drawReset(p, rows.row(44), [](Look& look) { look.grading.hues = {}; });
    }

    // ---------------------------------------------------------------- tables of colors

    void drawLuts(Painter& p, Rect rect) {
        const timeline::AssetId current = grading().lut;
        p.button(rect.cutBottom(p.u(44)).inset(0, p.u(3)), "Open a .cube file", [this] { openLut(); }, ButtonStyle::Accent, Icon::Import);
        if (current != timeline::AssetId::None) animate(p, rect.cutTop(p.u(Column::kRow)), timeline::property("lut"));
        Column rows(p, rect, scroll_, length_);
        bool any = false;
        for (const timeline::Asset& asset : session().project().assets) {
            if (asset.kind != timeline::AssetKind::Lut) continue;
            if (!any) drawLut(p, rows.row(42), "None", timeline::AssetId::None);
            any = true;
            drawLut(p, rows.row(42), asset.name, asset.id);
        }
        if (!any) p.paragraph(rows.row(60).inset(p.u(2), p.u(6)), "A LUT gives the picture the colors of a ready look, or turns flat log footage into normal colors.", Font::Small, color::muted);
    }

    void drawLut(Painter& p, const Rect& row, std::string_view name, timeline::AssetId id) const {
        const Rect face = row.inset(0, p.u(3));
        const bool on = grading().lut == id;
        p.canvas.fill(face, color::raised, p.u(radius::medium));
        if (on) p.canvas.outline(face, color::accent, p.u(radius::medium), p.u(2));
        p.label(face.inset(p.u(12), 0), name, Font::Body, on ? color::text : color::muted);
        p.onTap(face, [this, id] { apply([id](Clip& c) { c.look.grading.lut = id; }); });
    }

    void openLut() const {
        session().pause();
        session().tools().phone.pick(studio::PickKind::Luts, false, [&worker = host().worker(), &session = session(), life = session().life()](std::vector<studio::PickedFile> files) {
            if (!life.expired()) studio::importFiles(session, worker, std::move(files), studio::ImportAs::Lut);
        });
    }

    static constexpr size_t kNoPoint = static_cast<size_t>(-1);

    Tab tab_ = Tab::Basic;
    ToneOf tone_ = ToneOf::All;
    size_t point_ = kNoPoint;     // of the curve, the last one touched
    timeline::TonePoint start_;   // where it was when the finger came down
    size_t hue_ = 0;
    Scroll tabs_, tones_, scroll_;
    float length_ = 0;
};

}  // namespace

PanelPtr adjust(Desk& desk) { return std::make_unique<AdjustPanel>(desk); }

}  // namespace kortavo::ui::panels
