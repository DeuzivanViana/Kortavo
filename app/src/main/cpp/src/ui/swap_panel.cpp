#include <algorithm>
#include <cstdio>
#include <optional>
#include <set>

#include "edit/places.h"
#include "ui/panels.h"

namespace kortavo::ui::panels {
namespace {

constexpr size_t kColumns = 4;
constexpr float kGap = 6, kHeading = 32, kText = 44, kBadge = 20;

std::string lengthText(Micros time) {
    char text[32];
    std::snprintf(text, sizeof text, "%.1f s", toSeconds(time));
    return text;
}

// The way from a template to a movie of one's own: every video, photo and text, to put another in its place.
class SwapPanel final : public Panel {
public:
    using Panel::Panel;

    std::string_view title() const override { return isWriting() ? "Text" : "Swap media"; }
    float height() const override { return isWriting() ? 190 : 340; }
    bool leavesLayers() const override { return true; }
    std::function<void()> pageBefore() override {
        if (!isWriting()) return {};
        return [this] { stopWriting(); };
    }

    bool wantsKeyboard() const override { return isWriting(); }
    void onText(std::string_view text) override {
        if (!isWriting()) return;
        field_.insert(text);
        store();
    }
    bool onKey(Key key) override {
        if (!isWriting()) return false;
        if (key == Key::Back) stopWriting();
        else if (field_.onKey(key)) store();
        else return false;
        return true;
    }

    void draw(Painter& p, Rect rect) override {
        if (isWriting()) return field_.draw(p, rect, "Type here");
        look();
        if (places_.empty() && texts_.empty()) return p.label(rect, "Nothing to swap here", Font::Body, color::muted, Side::Center);
        Column rows(p, rect, scroll_, length_);
        if (!places_.empty()) drawPlaces(p, rows, rect.w);
        if (!texts_.empty()) {
            p.label(rows.row(kHeading), "Texts", Font::Small, color::muted);
            for (size_t i = 0; i < texts_.size(); i++) drawText(p, rows.row(kText).inset(0, p.u(3)), i);
        }
        if (!hasCaptions_) return;
        Rect line = rows.row(kText + 6).inset(0, p.u(6));
        p.button(line.cutRight(p.u(84)), "Remove", [this] { session().change([](timeline::Project& project) { edit::removeCaptions(project); }); });
        p.label(line, "Captions of the old videos", Font::Body, color::muted);
    }

private:
    bool isWriting() const { return !written_.empty(); }

    void look() {
        if (revision_ == session().revision()) return;
        revision_ = session().revision();
        places_ = edit::placesOf(session().project());
        texts_ = edit::textPlacesOf(session().project());
        hasCaptions_ = edit::hasCaptions(session().project());
        if (!first_) {
            first_.emplace();
            for (const edit::Place& place : places_) first_->insert(place.asset);
        }
    }

    // It is seen while something is found for it.
    void show(Micros start) const {
        session().pause();
        session().seek(start);
    }

    void drawPlaces(Painter& p, Column& rows, float whole) {
        Rect line = rows.row(kHeading);
        if (places_.size() > 1) p.button(line.cutRight(p.u(92)).inset(0, p.u(2)), "Choose all", [this] { desk_.open(fillPlaces(desk_, places_)); }, ButtonStyle::Accent);
        p.label(line, "Videos and photos", Font::Small, color::muted);
        const float gap = p.u(kGap), side = (whole - gap * (kColumns - 1)) / kColumns;
        for (size_t i = 0; i < places_.size(); i += kColumns) {
            Rect row = rows.row(side / p.u(1) + kGap);
            for (size_t k = i; k < std::min(i + kColumns, places_.size()); k++) {
                const Rect cell = row.cutLeft(side);
                row.cutLeft(gap);
                if (p.visible(cell)) drawPlace(p, {cell.x, cell.y + p.u(2), side, side}, k);
            }
        }
    }

    void drawPlace(Painter& p, const Rect& box, size_t number) {
        const edit::Place& place = places_[number];
        const timeline::Asset& asset = *session().project().asset(place.asset);
        const float corner = p.u(radius::medium);
        p.canvas.fill(box, color::raised, corner);
        if (const auto picture = session().previews().thumbnail(asset, place.from)) p.canvas.picture(picture, box, corner);
        else p.icon(box, asset.kind == timeline::AssetKind::Video ? Icon::Film : Icon::Picture, color::faint);
        const auto badge = [&](const Rect& at, std::string_view text) {
            p.canvas.fill(at, color::dim, p.u(5));
            p.label(at, text, Font::Small, color::onPicture, Side::Center);
        };
        badge({box.x + p.u(4), box.y + p.u(4), p.u(kBadge), p.u(17)}, std::to_string(number + 1));
        const std::string length = lengthText(place.length());
        const float width = p.canvas.textWidth(Font::Small, length) + p.u(8);
        badge({box.right() - width - p.u(4), box.bottom() - p.u(21), width, p.u(17)}, length);
        if (!first_->contains(place.asset)) {
            const Rect mark{box.right() - p.u(kBadge + 4), box.y + p.u(4), p.u(kBadge), p.u(kBadge)};
            p.canvas.fill(mark, color::accent, mark.w / 2);
            p.icon(mark, Icon::Check, color::onAccent, 13);
        }
        p.onTap(box, [this, place] {
            show(place.start);
            desk_.open(fillPlaces(desk_, {place}));
        });
    }

    void drawText(Painter& p, const Rect& row, size_t number) {
        const edit::TextPlace& place = texts_[number];
        p.canvas.fill(row, color::raised, p.u(radius::medium));
        Rect inner = row.inset(p.u(12), 0);
        p.icon(inner.cutRight(p.u(22)), Icon::Edit, color::muted, 17);
        std::string line = place.text;
        std::replace(line.begin(), line.end(), '\n', ' ');
        p.label(inner, line);
        p.onTap(row, [this, place] {
            show(place.start);
            written_ = place.clips;
            field_ = TextField(place.text, true);
        });
    }

    void store() {
        session().tweakProject("write", [this](timeline::Project& project) { edit::writePlace(project, written_, field_.text()); });
    }
    void stopWriting() {
        session().release();
        written_.clear();
    }

    std::vector<edit::Place> places_;
    std::vector<edit::TextPlace> texts_;
    bool hasCaptions_ = false;
    std::optional<uint64_t> revision_;                     // what they are of
    std::optional<std::set<timeline::AssetId>> first_;     // the files when it was opened: all others are new
    std::vector<timeline::ClipId> written_;                // while a text is typed
    TextField field_;
    Scroll scroll_;
    float length_ = 0;
};

}  // namespace

PanelPtr swapMedia(Desk& desk) { return std::make_unique<SwapPanel>(desk); }

}  // namespace kortavo::ui::panels
