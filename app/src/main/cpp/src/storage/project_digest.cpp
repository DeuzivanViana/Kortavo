#include "storage/project_digest.h"

#include <filesystem>
#include <nlohmann/json.hpp>

#include "base/files.h"
#include "storage/project_json.h"

namespace kortavo::storage {

using Json = nlohmann::json;

std::string stampOf(const std::string& projectFile) {
    std::error_code error;
    const auto changed = std::filesystem::last_write_time(projectFile, error);
    if (error) return "";
    // Android counts in a type of 128 bits, which to_string does not take.
    const auto ticks = static_cast<long long>(changed.time_since_epoch().count());
    // With the version that read it: what this one refuses may have been read by another.
    return std::to_string(files::sizeOf(projectFile)) + ' ' + std::to_string(ticks) + ' ' + std::to_string(kProjectVersion);
}

std::optional<ProjectDigest> readDigest(const std::string& path, const std::string& stamp) {
    const Json json = Json::parse(files::read(path).value_or(""), nullptr, false);
    if (stamp.empty() || !json.is_object() || json.value("of", Json()) != Json(stamp)) return std::nullopt;
    const auto name = json.find("name"), duration = json.find("duration");
    if (name == json.end() || !name->is_string() || duration == json.end() || !duration->is_number_integer()) return std::nullopt;
    return ProjectDigest{name->get<std::string>(), duration->get<Micros>()};
}

void writeDigest(const std::string& path, const std::string& stamp, const ProjectDigest& digest) {
    const Json json{{"of", stamp}, {"name", digest.name}, {"duration", digest.duration}};
    (void)files::write(path, json.dump(-1, ' ', false, Json::error_handler_t::replace));
}

}  // namespace kortavo::storage
