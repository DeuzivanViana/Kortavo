#include "storage/preferences.h"

#include <algorithm>
#include <nlohmann/json.hpp>

#include "base/files.h"

namespace kortavo::storage {
namespace {

using Json = nlohmann::json;

// The one list of the fields, for both directions. A name that changes brings a new start for everybody: "previewSpeed"
// and "frameLimit" were "preview" and "sixtyFrames" before both became careful with the battery.
template <typename P, typename Visit>
void describe(P& p, Visit visit) {
    visit("theme", p.theme); visit("previewSpeed", p.preview); visit("controls", p.controls); visit("vibration", p.vibration); visit("snapping", p.snapping);
    visit("thirds", p.thirds); visit("safeAreas", p.safeAreas); visit("scopes", p.scopes); visit("health", p.health); visit("ratioWidth", p.ratioWidth); visit("ratioHeight", p.ratioHeight);
    visit("formatOfFirst", p.formatOfFirst); visit("shortSide", p.shortSide); visit("framesPerSecond", p.framesPerSecond); visit("codec", p.codec); visit("quality", p.quality);
    visit("frameLimit", p.sixtyFrames); visit("layerSnapping", p.layerSnapping); visit("pointLens", p.pointLens); visit("pointSnapping", p.pointSnapping); visit("pointLock", p.pointLock); visit("colors", p.colors);
    visit("speechModel", p.speechModel); visit("speechLanguage", p.speechLanguage); visit("speechToEnglish", p.speechToEnglish); visit("captionWords", p.captionWords);
    visit("captionAudioLayers", p.captionAudioLayers); visit("silenceShortest", p.silenceShortest); visit("silenceAir", p.silenceAir);
}

template <typename T>
void read(const Json& json, T& value) {
    if constexpr (std::is_enum_v<T>) {
        if (json.is_number_integer() && json.get<int64_t>() >= 0 && json.get<int64_t>() <= 2) value = static_cast<T>(json.get<int>());
    } else if constexpr (std::is_same_v<T, bool>) {
        if (json.is_boolean()) value = json.get<bool>();
    } else if constexpr (std::is_arithmetic_v<T>) {
        if (json.is_number()) value = json.get<T>();
    } else if constexpr (std::is_same_v<T, std::vector<uint32_t>>) {
        for (const Json& item : json) {
            if (item.is_number_unsigned() && item.get<uint64_t>() <= 0xFFFFFF && value.size() < Preferences::kMostColors) value.push_back(item.get<uint32_t>());
        }
    } else {
        if (json.is_string()) value = json.get<std::string>();
    }
}

}  // namespace

PreferencesFile::PreferencesFile(std::string path) : path_(std::move(path)) {
    const Json json = Json::parse(files::read(path_).value_or(""), nullptr, false);
    if (!json.is_object()) return;
    describe(now_, [&json](const char* name, auto& value) {
        if (const auto found = json.find(name); found != json.end()) read(*found, value);
    });
    // Before there were themes, a number told one of two looks.
    if (const auto look = json.find("look"); !json.contains("theme") && look != json.end()) now_.theme = *look == 1 ? "dark" : *look == 2 ? "light" : "";
    now_.ratioWidth = std::clamp(now_.ratioWidth, 1, 100);
    now_.ratioHeight = std::clamp(now_.ratioHeight, 1, 100);
    now_.shortSide = std::clamp(now_.shortSide, 480, 2160);
    now_.framesPerSecond = std::clamp(now_.framesPerSecond, 24, 60);
    now_.codec = std::clamp(now_.codec, 0, 1);
    now_.quality = std::clamp(now_.quality, 0.0f, 1.0f);
    now_.silenceShortest = std::clamp(now_.silenceShortest, 0.1f, 2.0f);
    now_.silenceAir = std::clamp(now_.silenceAir, 0.0f, 0.3f);
}

std::string PreferencesFile::beside(const std::string& name) const {
    const size_t slash = path_.find_last_of('/');
    return slash == std::string::npos ? name : files::join(path_.substr(0, slash), name);
}

void PreferencesFile::save() const {
    Json json = Json::object();
    describe(now_, [&json](const char* name, const auto& value) {
        if constexpr (std::is_enum_v<std::decay_t<decltype(value)>>) json[name] = static_cast<int>(value);
        else json[name] = value;
    });
    (void)files::write(path_, json.dump(1, ' ', false, Json::error_handler_t::replace));
}

}  // namespace kortavo::storage
