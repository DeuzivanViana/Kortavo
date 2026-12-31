#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <utility>

#include "studio/importer.h"
#include "ui/panels.h"
#include "ui/tool_bar.h"

namespace kortavo::ui::panels {
namespace {

using studio::GalleryAccess;
using studio::GalleryItem;
using studio::ImportAs;

constexpr size_t kColumns = 4;
constexpr float kGap = 3, kBadge = 22, kWidest = 104;

// What can be added: the videos and photos of the phone, shown here, and backgrounds made by the program.
class MediaPanel final : public Panel {
public:
    MediaPanel(Desk& desk, ImportAs as) : Panel(desk), as_(as), replaced_(desk.session().selection()) {
        if (as != ImportAs::Replacement) backdrops_ = as == ImportAs::Overlay ? backdropsOver(desk) : backdrops(desk);
        host().gallery().refresh();
    }
    // To show in these places of the movie.
    MediaPanel(Desk& desk, std::vector<edit::Place> places) : Panel(desk), as_(ImportAs::Replacement), replaced_(timeline::ClipId::None), places_(std::move(places)) { host().gallery().refresh(); }

    std::string_view title() const override { return places_.size() > 1 ? "Choose in order" : as_ == ImportAs::Main ? "Add to the movie" : as_ == ImportAs::Overlay ? "Add over the movie" : "Replace with"; }
    float height() const override { return 450; }
    bool isAboutClip() const override { return as_ == ImportAs::Replacement && places_.empty(); }
    bool stillFits() const override { return !places_.empty() ? !done_ : as_ != ImportAs::Replacement || (session().selection() == replaced_ && session().selected() != nullptr); }

    void draw(Painter& p, Rect rect) override {
        if (backdrops_) {
            const std::array<std::string_view, 2> tabs{p.view.hasMouse ? "Computer" : "Phone", "Backgrounds"};
            const Rect bar = rect.cutTop(p.u(34));
            const float half = bar.w / 2;
            for (size_t i = 0; i < tabs.size(); i++) {
                const Rect tab{bar.x + half * static_cast<float>(i), bar.y, half, bar.h};
                const bool on = showsBackdrops_ == (i == 1);
                p.label(tab, tabs[i], Font::Body, on ? color::text : color::muted, Side::Center);
                p.canvas.fill({tab.x, tab.bottom() - p.u(on ? 2 : 1), tab.w, p.u(on ? 2 : 1)}, on ? color::accent : color::line, 0);
                p.onTap(tab, [this, i] { showsBackdrops_ = i == 1; });
            }
            rect.cutTop(p.u(8));
        }
        if (showsBackdrops_) backdrops_->draw(p, rect);
        else drawPhone(p, rect);
    }

private:
    // What is shown of the gallery; an album by its name.
    enum class Kind { All, Videos, Photos, Album };

    void import(std::vector<GalleryItem> items) {
        std::vector<studio::PickedFile> files;
        for (GalleryItem& item : items) files.push_back({std::move(item.source), std::move(item.name)});
        if (!places_.empty()) return fill(std::move(files));
        desk_.closePanel();
        studio::importFiles(session(), host().worker(), std::move(files), as_);
    }
    // And back to the panel this one lies over.
    void fill(std::vector<studio::PickedFile> files) {
        done_ = true;
        studio::fillPlaces(session(), host().worker(), std::move(files), places_);
    }
    void browse() {
        if (!places_.empty()) {
            session().tools().phone.pick(studio::PickKind::Visuals, places_.size() > 1, [this, alive = std::weak_ptr<const int>(alive_), life = session().life()](std::vector<studio::PickedFile> files) {
                if (!life.expired() && !alive.expired() && !done_) fill(std::move(files));
            });
            return;
        }
        desk_.closePanel();
        importFiles(desk_, as_);
    }

    void tap(const GalleryItem& item) {
        if (as_ == ImportAs::Replacement && places_.size() < 2) return import({item});
        const auto found = std::find(chosen_.begin(), chosen_.end(), item);
        if (found == chosen_.end() && !places_.empty() && chosen_.size() == places_.size()) host().say("There are only " + std::to_string(places_.size()) + " places");
        else if (found == chosen_.end()) chosen_.push_back(item);
        else chosen_.erase(found);
    }

    // ---------------------------------------------------------------- the phone

    void drawPhone(Painter& p, Rect rect) {
        studio::GalleryShelf& gallery = host().gallery();
        if (!gallery.exists()) return drawNote(p, rect, "Videos and photos", {"Choose them in the window of the phone"}, {});
        const GalleryAccess access = gallery.access();
        if (access == GalleryAccess::None) {
            chosen_.clear();
            return drawNote(p, rect, "Your videos and photos, right here", {"Kortavo needs your permission to show them.", "They stay on this phone."}, [&gallery] { gallery.ask(); });
        }
        follow(gallery.items());
        drawFilters(p, rect.cutTop(p.u(34)));
        rect.cutTop(p.u(8));
        if (access == GalleryAccess::Some) {
            Rect row = rect.cutTop(p.u(34));
            p.button(row.cutRight(p.u(104)).inset(0, p.u(2)), "Allow more", [&gallery] { gallery.ask(); });
            p.label(row, "Only what you allowed is here", Font::Small, color::muted);
            rect.cutTop(p.u(6));
        }
        if (!chosen_.empty()) {
            const std::string count = std::to_string(chosen_.size());
            Rect buttons = rect.cutBottom(p.u(size::button));
            p.button(buttons.cutLeft(p.u(84)), "Clear", [this] { chosen_.clear(); });
            buttons.cutLeft(p.u(8));
            p.button(buttons, places_.empty() ? "Add " + count : "Use " + count + " of " + std::to_string(places_.size()), [this] { import(std::exchange(chosen_, {})); }, ButtonStyle::Accent, places_.empty() ? Icon::Add : Icon::Check);
            rect.cutBottom(p.u(8));
        }
        drawGrid(p, rect);
    }

    // Instead of the pictures. With `allow` the first button asks for the permission.
    void drawNote(Painter& p, Rect rect, std::string_view title, std::initializer_list<std::string_view> about, Painter::Action allow) {
        rect.cutTop(p.u(28));
        p.icon(rect.cutTop(p.u(44)), Icon::Picture, color::muted, 36);
        p.label(rect.cutTop(p.u(28)), title, Font::Body, color::text, Side::Center);
        for (const std::string_view line : about) p.label(rect.cutTop(p.u(18)), line, Font::Small, color::muted, Side::Center);
        rect.cutTop(p.u(16));
        Rect buttons = rect.cutTop(p.u(size::button)).inset(p.u(24), 0);
        if (allow) {
            p.button(buttons.cutLeft((buttons.w - p.u(8)) / 2), "Allow", std::move(allow), ButtonStyle::Accent);
            buttons.cutLeft(p.u(8));
        }
        p.button(buttons, "Choose files", [this] { browse(); }, ButtonStyle::Plain, Icon::Import);
    }

    void drawFilters(Painter& p, Rect rect) {
        p.iconButton(rect.cutRight(p.u(38)), Icon::Import, [this] { browse(); });
        rect.cutRight(p.u(4));
        std::vector<std::string_view> names{"Recent", "Videos", "Photos"};
        for (const std::string& album : albums_) names.push_back(album);
        const auto place = std::find(albums_.begin(), albums_.end(), album_) - albums_.begin();
        p.chips(rect, names, kind_ == Kind::Album ? static_cast<int>(Kind::Album) + static_cast<int>(place) : static_cast<int>(kind_), filters_, [this](int i) {
            kind_ = static_cast<Kind>(std::min(i, static_cast<int>(Kind::Album)));
            album_ = kind_ == Kind::Album ? albums_[static_cast<size_t>(i) - static_cast<size_t>(Kind::Album)] : std::string();
            grid_ = {};
            filter();
        });
    }

    void follow(std::shared_ptr<const studio::GalleryShelf::Items> items) {
        if (items == items_) return;
        items_ = std::move(items);
        albums_.clear();
        if (items_) {
            for (const GalleryItem& item : *items_) {
                if (!item.album.empty() && std::find(albums_.begin(), albums_.end(), item.album) == albums_.end()) albums_.push_back(item.album);
            }
        }
        if (kind_ == Kind::Album && std::find(albums_.begin(), albums_.end(), album_) == albums_.end()) kind_ = Kind::All;
        // Some may be gone.
        std::erase_if(chosen_, [this](const GalleryItem& item) { return !items_ || std::find(items_->begin(), items_->end(), item) == items_->end(); });
        filter();
    }

    void filter() {
        shown_.clear();
        for (size_t i = 0; items_ && i < items_->size(); i++) {
            const GalleryItem& item = (*items_)[i];
            if (kind_ == Kind::All || (kind_ == Kind::Album ? item.album == album_ : item.isVideo == (kind_ == Kind::Videos))) shown_.push_back(i);
        }
    }

    // One is as wide as on a phone, and a wider window has more of them.
    static size_t columnsFor(const Painter& p, const Rect& rect) { return std::max(kColumns, static_cast<size_t>(rect.w / p.u(kWidest))); }

    // There can be tens of thousands: only the rows that are seen are looked at.
    void drawGrid(Painter& p, const Rect& rect) {
        if (shown_.empty()) return p.label(rect, items_ ? "Nothing here" : "Looking...", Font::Body, color::muted, Side::Center);
        const size_t columns = columnsFor(p, rect);
        const float gap = p.u(kGap), side = (rect.w - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns), step = side + gap;
        const Painter::Clipped clipped = p.clip(rect);
        p.scroll(rect, grid_, static_cast<float>((shown_.size() + columns - 1) / columns) * step - gap, Axis::Down);
        const auto first = static_cast<size_t>(std::max(0.0f, std::floor(grid_.at / step))) * columns;
        const size_t end = std::min(shown_.size(), first + (static_cast<size_t>(std::ceil(rect.h / step)) + 1) * columns);
        for (size_t i = first; i < end; i++) {
            drawItem(p, {rect.x + static_cast<float>(i % columns) * step, rect.y + static_cast<float>(i / columns) * step - grid_.at, side, side}, (*items_)[shown_[i]]);
        }
    }

    void drawItem(Painter& p, const Rect& box, const GalleryItem& item) {
        const float corner = p.u(4);
        p.canvas.fill(box, color::raised, corner);
        if (const auto picture = host().gallery().picture(item)) p.canvas.picture(picture, box, corner);
        else p.icon(box, item.isVideo ? Icon::Film : Icon::Picture, color::faint);
        if (item.isVideo) {
            const std::string time = clockText(item.duration);
            const float width = p.canvas.textWidth(Font::Small, time) + p.u(8), height = p.u(17);
            const Rect badge{box.right() - width - p.u(4), box.bottom() - height - p.u(4), width, height};
            p.canvas.fill(badge, color::dim, p.u(4));
            p.label(badge, time, Font::Small, color::onPicture, Side::Center);
        }
        if (const auto found = std::find(chosen_.begin(), chosen_.end(), item); found != chosen_.end()) {
            p.canvas.outline(box, color::accent, corner, p.u(3));
            const float round = p.u(kBadge);
            const Rect badge{box.right() - round - p.u(5), box.y + p.u(5), round, round};
            p.canvas.fill(badge, color::accent, round / 2);
            p.label(badge, std::to_string(found - chosen_.begin() + 1), Font::Small, color::onAccent, Side::Center);
        }
        p.onTap(box, [this, item] { tap(item); });
        p.answer(box, corner);
        if (!p.view.hasMouse || as_ == ImportAs::Replacement) return;
        p.hint(box, item.name);
        // To a place on the timeline, with the others that are chosen.
        p.onDrag(box, {.begin = [this, item](Point) {
                           if (std::find(chosen_.begin(), chosen_.end(), item) == chosen_.end()) chosen_ = {item};
                       },
                       .move = [this, item](Point at, Point) { desk_.carryFiles(host().gallery().picture(item), at); },
                       .end = [this](Point) {
                           std::vector<studio::PickedFile> files;
                           for (const GalleryItem& one : chosen_) files.push_back({one.source, one.name});
                           if (desk_.dropFiles(std::move(files))) chosen_.clear();
                       }});
    }

    const ImportAs as_;
    const timeline::ClipId replaced_;
    const std::vector<edit::Place> places_;  // to fill; empty: something is added, or one clip replaced
    bool done_ = false;
    std::shared_ptr<const int> alive_ = std::make_shared<const int>(0);
    PanelPtr backdrops_;  // null where there is no place for one
    bool showsBackdrops_ = false;

    std::shared_ptr<const studio::GalleryShelf::Items> items_;
    std::vector<size_t> shown_;
    std::vector<std::string> albums_;  // the one with the newest first
    std::vector<GalleryItem> chosen_;  // in the order they were tapped, in which they are added
    Kind kind_ = Kind::All;
    std::string album_;
    Scroll filters_, grid_;
};

}  // namespace

PanelPtr addMedia(Desk& desk) { return std::make_unique<MediaPanel>(desk, ImportAs::Main); }
PanelPtr addOverlay(Desk& desk) { return std::make_unique<MediaPanel>(desk, ImportAs::Overlay); }
PanelPtr replaceMedia(Desk& desk) { return std::make_unique<MediaPanel>(desk, ImportAs::Replacement); }
PanelPtr fillPlaces(Desk& desk, std::vector<edit::Place> places) { return std::make_unique<MediaPanel>(desk, std::move(places)); }

}  // namespace kortavo::ui::panels
