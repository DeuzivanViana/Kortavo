#include "ui/storage_view.h"

#include <algorithm>

#include "ui/facts.h"

namespace kortavo::ui {
namespace {

constexpr float kPart = 62, kProject = 46, kHeading = 32, kEnd = 36;

}  // namespace

void StorageView::measure() {
    auto found = std::make_shared<Use>();
    const storage::ProjectStore& store = host_.tools().store;
    host_.background().run(
        "Measuring",
        [found, &store, &templates = host_.tools().templates](Progress& progress) {
            const auto isLarger = [](const Entry& a, const Entry& b) { return a.size.total() > b.size.total(); };
            for (const storage::ProjectSummary& project : store.list()) {
                if (progress.cancelled()) return Status::cancelled();
                found->projects.push_back({project.id, project.name, store.sizeOf(project.id)});
            }
            for (const storage::ProjectSummary& project : templates.list()) found->templates.push_back({project.id, project.name, templates.sizeOf(project.id)});
            std::stable_sort(found->projects.begin(), found->projects.end(), isLarger);
            std::stable_sort(found->templates.begin(), found->templates.end(), isLarger);
            found->exports = store.sizeOfExports();
            found->free = store.freeSpace();
            return Status::success();
        },
        [this, found, life = std::weak_ptr<const int>(life_)](const Status& status) {
            if (!life.expired() && status.ok()) use_ = found;
        });
}

std::string StorageView::sizeOf(const std::string& project) const {
    if (!use_) return {};
    for (const std::vector<Entry>* entries : {&use_->projects, &use_->templates}) {
        const auto entry = std::find_if(entries->begin(), entries->end(), [&](const Entry& one) { return one.id == project; });
        if (entry != entries->end()) return sizeText(entry->size.total());
    }
    return {};
}

void StorageView::draw(Painter& p, const Rect& rect) {
    if (!use_) return p.label({rect.x, rect.y, rect.w, p.u(40)}, "Measuring…", Font::Body, color::muted);
    const std::shared_ptr<const Use> use = use_;  // a tap may bring a new one
    int64_t all = 0, previews = 0;
    for (const Entry& project : use->projects) {
        all += project.size.total();
        previews += project.size.previews;
    }
    for (const Entry& one : use->templates) all += one.size.total();
    Column rows(p, rect, scroll_, length_);
    Rect line = rows.row(34);
    p.label(line.cutRight(line.w / 2), sizeText(use->free) + " free", Font::Body, color::muted, Side::Right);
    p.label(line, sizeText(all + use->exports) + " used");
    drawPart(p, rows.row(kPart), "Exported movies", use->exports, "Copies kept by the app. The gallery has its own.", [this] {
        host_.ask(Dialog::confirm("Clear the exported copies?", "Movies in your gallery stay. One that could not be put there, and that you did not save elsewhere, goes for good.", "Clear", [this] {
            after(host_.tools().store.clearExports(), "The copies are gone");
        }));
    });
    drawPart(p, rows.row(kPart), "Small copies for the preview", previews, "Made again when a project needs them.", [this, use] {
        std::vector<std::string> ids;
        for (const Entry& project : use->projects) ids.push_back(project.id);
        clearPreviews(ids);
    });
    p.label(rows.row(kHeading), "Projects, the largest first", Font::Small, color::muted);
    for (const Entry& project : use->projects) {
        Rect row = rows.row(kProject);
        if (!p.visible(row)) continue;
        p.canvas.fill({row.x, row.bottom() - p.u(0.8f), row.w, p.u(0.8f)}, color::line, 0);
        p.onTap(row, [this, project] { askFor(project); });
        p.icon(row.cutRight(p.u(24)), Icon::More, color::faint, 18);
        p.label(row.cutRight(p.u(84)), sizeText(project.size.total()), Font::Body, color::muted, Side::Right);
        p.label(row, project.name);
    }
    if (!use->templates.empty()) p.label(rows.row(kHeading), "Templates", Font::Small, color::muted);
    for (const Entry& one : use->templates) {
        Rect row = rows.row(kProject);
        if (!p.visible(row)) continue;
        p.canvas.fill({row.x, row.bottom() - p.u(0.8f), row.w, p.u(0.8f)}, color::line, 0);
        row.cutRight(p.u(24));
        p.label(row.cutRight(p.u(84)), sizeText(one.size.total()), Font::Body, color::muted, Side::Right);
        p.label(row, one.name);
    }
    rows.row(kEnd);
}

void StorageView::drawPart(Painter& p, const Rect& row, std::string_view name, int64_t bytes, std::string_view about, Painter::Action clear) const {
    Rect inner = row.inset(0, p.u(4));
    p.canvas.fill(inner, color::raised, p.u(radius::medium));
    inner = inner.inset(p.u(12), p.u(6));
    if (bytes > 0) p.button(inner.cutRight(p.u(64)).inset(0, p.u(5)), "Clear", std::move(clear));
    inner.cutRight(p.u(8));
    Rect top = inner.cutTop(inner.h / 2);
    p.label(top.cutRight(p.u(70)), bytes > 0 ? sizeText(bytes) : "Nothing", Font::Body, color::muted, Side::Right);
    p.label(top, name);
    p.label(inner, about, Font::Small, color::faint);
}

void StorageView::askFor(const Entry& project) {
    Dialog dialog = Dialog::menu(project.name, {{"Clear its small copies", Icon::Delete, [this, id = project.id] { clearPreviews({id}); }}});
    dialog.message = "Videos, photos and sound: " + sizeText(project.size.media) + "\nSmall copies for the preview: " + sizeText(project.size.previews);
    host_.ask(std::move(dialog));
}

void StorageView::clearPreviews(const std::vector<std::string>& projects) {
    Status status = Status::success();
    for (const std::string& id : projects) {
        if (const Status one = host_.tools().store.clearPreviews(id); !one.ok()) status = one;
    }
    after(status, "The small copies are gone");
}

void StorageView::after(const Status& status, std::string done) {
    host_.say(status.ok() ? std::move(done) : status.message());
    measure();
}

}  // namespace kortavo::ui
