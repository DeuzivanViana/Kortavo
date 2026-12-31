#include "storage/backdrop_styles.h"

#include <algorithm>

#include "base/files.h"
#include "storage/project_json.h"

namespace kortavo::storage {
namespace {

auto placeOf(BackdropShelf& shelf, int id) {
    return std::find_if(shelf.styles.begin(), shelf.styles.end(), [id](const BackdropStyle& style) { return style.id == id; });
}

}  // namespace

BackdropStyles::BackdropStyles(std::string path) : path_(std::move(path)) {
    if (const auto text = files::read(path_)) (void)fromJson(*text, now_);
}

const BackdropStyle* BackdropStyles::find(int id) const {
    for (const BackdropStyle& style : now_.styles) {
        if (style.id == id) return &style;
    }
    return nullptr;
}

std::string BackdropStyles::freeName(const std::string& base) const {
    const auto isTaken = [this](const std::string& name) { return std::any_of(all().begin(), all().end(), [&](const BackdropStyle& style) { return style.name == name; }); };
    std::string name = base;
    for (int number = 2; isTaken(name); number++) name = base + ' ' + std::to_string(number);
    return name;
}

Status BackdropStyles::add(const std::string& name, timeline::BackdropContent content) {
    BackdropShelf next = now_;
    next.styles.insert(next.styles.begin(), {++next.lastId, name, std::move(content)});
    return keep(std::move(next));
}

Status BackdropStyles::rename(int id, const std::string& name) {
    BackdropShelf next = now_;
    if (const auto style = placeOf(next, id); style != next.styles.end()) style->name = name;
    return keep(std::move(next));
}

Status BackdropStyles::replace(int id, timeline::BackdropContent content) {
    BackdropShelf next = now_;
    if (const auto style = placeOf(next, id); style != next.styles.end()) *style = {++next.lastId, style->name, std::move(content)};
    return keep(std::move(next));
}

Status BackdropStyles::remove(int id) {
    BackdropShelf next = now_;
    std::erase_if(next.styles, [id](const BackdropStyle& style) { return style.id == id; });
    return keep(std::move(next));
}

Status BackdropStyles::keep(BackdropShelf next) {
    Status written = files::write(path_, toJson(next));
    if (written.ok()) now_ = std::move(next);
    return written;
}

}  // namespace kortavo::storage
