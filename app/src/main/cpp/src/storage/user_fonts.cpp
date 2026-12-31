#include "storage/user_fonts.h"

#include <algorithm>
#include <filesystem>
#include <nlohmann/json.hpp>

#include "base/files.h"
#include "base/font_file.h"
#include "base/sha256.h"

namespace kortavo::storage {
namespace {

using Json = nlohmann::json;

constexpr std::string_view kPrefix = "user-";
constexpr size_t kDigits = 16;  // of the hash
constexpr char kList[] = "fonts.json";

}  // namespace

bool isUserFont(std::string_view id) {
    return id.size() == kPrefix.size() + kDigits && id.starts_with(kPrefix) && id.substr(kPrefix.size()).find_first_not_of("0123456789abcdef") == std::string_view::npos;
}

std::set<std::string> userFontsOf(const timeline::Project& project) {
    std::set<std::string> fonts;
    timeline::forEachClip(project.tracks, [&](const timeline::Clip& clip) {
        const auto* text = clip.as<timeline::TextContent>();
        if (text != nullptr && isUserFont(text->style.font)) fonts.insert(text->style.font);
    });
    return fonts;
}

UserFonts::UserFonts(std::string folder) : folder_(std::move(folder)) {
    std::error_code error;
    std::filesystem::create_directories(folder_, error);
    const Json list = Json::parse(files::read(files::join(folder_, kList)).value_or(""), nullptr, false);
    if (!list.is_array()) return;
    for (const Json& font : list) {
        if (!font.is_object() || !font.contains("id") || !font["id"].is_string() || !font.contains("name") || !font["name"].is_string()) continue;
        UserFont kept{font["id"].get<std::string>(), font["name"].get<std::string>()};
        if (isUserFont(kept.id) && files::exists(placeOf(kept.id))) fonts_.push_back(std::move(kept));
    }
}

std::string UserFonts::placeOf(std::string_view id) const { return files::join(folder_, id); }

std::vector<UserFont> UserFonts::all() const {
    const std::lock_guard lock(mutex_);
    return fonts_;
}

std::string UserFonts::pathOf(std::string_view id) const {
    if (!isUserFont(id)) return {};
    std::string path = placeOf(id);
    return files::exists(path) ? path : std::string();
}

Status UserFonts::add(std::string_view file, const std::string& fileName, std::string& id) {
    if (file.size() > kLargestFont) return Status::failure("This font is too large");
    std::string name;
    if (Status status = readFontName(file, name); !status.ok()) return status;
    if (name.empty()) name = files::stemOf(files::safeName(fileName));

    const std::lock_guard lock(mutex_);
    const std::string incoming = files::join(folder_, "incoming");
    if (Status status = files::write(incoming, file); !status.ok()) return status;
    id = std::string(kPrefix) + sha256Of(incoming).substr(0, kDigits);
    std::error_code error;
    std::filesystem::rename(incoming, placeOf(id), error);
    if (error || !isUserFont(id)) return Status::failure("The font could not be kept: the storage may be full");
    if (std::any_of(fonts_.begin(), fonts_.end(), [&](const UserFont& font) { return font.id == id; })) return Status::success();
    std::vector<UserFont> next = fonts_;
    next.insert(next.begin(), {id, name});
    return keep(std::move(next));
}

Status UserFonts::remove(const std::string& id) {
    const std::lock_guard lock(mutex_);
    std::vector<UserFont> next = fonts_;
    if (std::erase_if(next, [&](const UserFont& font) { return font.id == id; }) == 0) return Status::success();
    if (Status status = keep(std::move(next)); !status.ok()) return status;
    std::error_code error;
    std::filesystem::remove(placeOf(id), error);
    return Status::success();
}

Status UserFonts::keep(std::vector<UserFont> next) {
    Json list = Json::array();
    for (const UserFont& font : next) list.push_back({{"id", font.id}, {"name", font.name}});
    Status written = files::write(files::join(folder_, kList), list.dump(1, ' ', false, Json::error_handler_t::replace));
    if (written.ok()) fonts_ = std::move(next);
    return written;
}

}  // namespace kortavo::storage
