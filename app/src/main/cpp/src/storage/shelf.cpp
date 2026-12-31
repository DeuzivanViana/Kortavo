#include "storage/shelf.h"

#include <algorithm>
#include <nlohmann/json.hpp>

#include "base/files.h"

namespace kortavo::storage {
namespace {

using Json = nlohmann::json;

constexpr char kFavorites[] = "favorites", kRecent[] = "recent";
constexpr size_t kMostFavorites = 500;  // a damaged file shall not fill the memory

std::vector<std::string> idsIn(const Json& json, const char* name, size_t most) {
    std::vector<std::string> ids;
    const auto list = json.find(name);
    if (list == json.end() || !list->is_array()) return ids;
    for (const Json& id : *list) {
        if (ids.size() == most) break;
        if (!id.is_string()) continue;
        auto text = id.get<std::string>();
        if (!text.empty() && std::find(ids.begin(), ids.end(), text) == ids.end()) ids.push_back(std::move(text));
    }
    return ids;
}

}  // namespace

Shelf::Shelf(std::string path) : path_(std::move(path)) {
    const Json json = Json::parse(files::read(path_).value_or(""), nullptr, false);
    if (!json.is_object()) return;
    for (const auto& [kind, kept] : json.items()) {
        if (kept.is_object()) kinds_[kind] = {idsIn(kept, kFavorites, kMostFavorites), idsIn(kept, kRecent, kMostRecent)};
    }
}

const Shelf::Kept* Shelf::find(std::string_view kind) const {
    const auto found = kinds_.find(kind);
    return found == kinds_.end() ? nullptr : &found->second;
}

bool Shelf::isFavorite(std::string_view kind, std::string_view id) const {
    const Kept* kept = find(kind);
    return kept != nullptr && std::find(kept->favorites.begin(), kept->favorites.end(), id) != kept->favorites.end();
}

bool Shelf::toggleFavorite(std::string_view kind, std::string_view id) {
    std::vector<std::string>& favorites = kinds_[std::string(kind)].favorites;
    const bool isNew = std::erase(favorites, id) == 0;
    if (isNew) favorites.emplace_back(id);
    save();
    return isNew;
}

void Shelf::use(std::string_view kind, std::string_view id) {
    if (id.empty()) return;
    std::vector<std::string>& recent = kinds_[std::string(kind)].recent;
    if (!recent.empty() && recent.front() == id) return;
    const std::string used(id);
    std::erase(recent, used);
    recent.insert(recent.begin(), used);
    if (recent.size() > kMostRecent) recent.resize(kMostRecent);
    save();
}

std::vector<std::string> Shelf::favorites(std::string_view kind) const { return find(kind) == nullptr ? std::vector<std::string>{} : find(kind)->favorites; }
std::vector<std::string> Shelf::recent(std::string_view kind) const { return find(kind) == nullptr ? std::vector<std::string>{} : find(kind)->recent; }

void Shelf::save() const {
    Json json = Json::object();
    for (const auto& [kind, kept] : kinds_) json[kind] = {{kFavorites, kept.favorites}, {kRecent, kept.recent}};
    (void)files::write(path_, json.dump(1, ' ', false, Json::error_handler_t::replace));
}

}  // namespace kortavo::storage
