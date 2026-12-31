#include "model/materials.h"

#include <array>
#include <cctype>
#include <cmath>
#include <optional>
#include <utility>

#include "base/text.h"
#include "model/words.h"

namespace kortavo::model {
namespace {

constexpr size_t kMostPictures = 128;
constexpr float kBlack = 0.004f;

std::string low(std::string_view text) {
    std::string small(text);
    std::transform(small.begin(), small.end(), small.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return small;
}

// Its place in the mesh; one that is not there keeps its name, to be told.
int pictureNamed(std::string_view name, const Bundle& others, Mesh& mesh) {
    if (name.empty()) return -1;
    const std::string wanted = validUtf8(name);
    for (size_t i = 0; i < mesh.pictures.size(); i++) {
        if (mesh.pictures[i].name == wanted) return static_cast<int>(i);
    }
    if (mesh.pictures.size() >= kMostPictures) return -1;
    mesh.pictures.push_back({wanted, others.find(name).value_or("")});
    return static_cast<int>(mesh.pictures.size()) - 1;
}

struct Named {
    std::string_view file;
    float strength = 1;
};

// "-bm 0.5 -s 1 1 1 my car.png": options first, each with some words of its own.
Named namedIn(std::string_view line) {
    Named named;
    while (restOf(line).starts_with('-')) {
        std::string_view after = line;
        const std::string option = low(wordOf(after));
        const bool hasWords = option == "-s" || option == "-o" || option == "-t";
        const int words = hasWords ? 3 : option == "-mm" ? 2 : 1;
        for (int i = 0; i < words; i++) {
            std::string_view next = after;
            const std::string_view word = wordOf(next);
            // These may have fewer than three.
            if (hasWords && word.find_first_not_of("0123456789.+-eE") != std::string_view::npos) break;
            if (option == "-bm") named.strength = numberOf(word);
            after = next;
        }
        line = after;
    }
    named.file = restOf(line);
    return named;
}

std::array<float, 3> colorOf(std::string_view line) {
    const float red = numberOf(wordOf(line));
    const std::string_view green = wordOf(line), blue = wordOf(line);
    return {red, green.empty() ? red : numberOf(green), blue.empty() ? red : numberOf(blue)};  // one number is a gray
}

float partOf(std::string_view line) {
    const float number = numberOf(wordOf(line));
    return std::isfinite(number) ? std::clamp(number, 0.0f, 1.0f) : 0;
}

struct Reading {
    Part look{.isPhysical = true};
    std::array<float, 3> color{1, 1, 1};
    std::string holes;                    // the picture with them
    std::optional<float> shininess;       // the older way to say how rough
    bool hasRoughness = false, hasGlow = false;

    void finish(std::string_view colorPicture) {
        // Some programs write black under a picture and mean the picture.
        const bool isBlack = std::max({color[0], color[1], color[2]}) < kBlack;
        if (isBlack && look.map(Map::Color).picture >= 0) color = {1, 1, 1};
        for (size_t i = 0; i < 3; i++) look.color[i] = shown(color[i]);
        if (!hasRoughness) look.roughness = shininess ? std::clamp(std::sqrt(2 / (std::max(*shininess, 0.0f) + 2)), 0.05f, 1.0f) : 0.7f;
        if (look.map(Map::Glow).picture >= 0 && !hasGlow) look.glow = {1, 1, 1};
        // Holes in the picture of the color itself; those in another one are not drawn.
        if (!holes.empty() && holes == colorPicture) look.cutoff = 0.5f;
        look.isSeeThrough = look.color[3] < 1;
        look.shine = 1 - look.roughness;
    }
};

}  // namespace

void readMaterials(std::string_view file, const Bundle& others, Mesh& mesh, Materials& materials) {
    std::string name, colorPicture;
    std::optional<Reading> now;
    const auto finish = [&] {
        if (!now) return;
        now->finish(colorPicture);
        materials.insert_or_assign(name, now->look);
    };
    while (!file.empty()) {
        std::string_view line = lineOf(file);
        const std::string kind = low(wordOf(line));
        if (kind == "newmtl") {
            finish();
            now.emplace();
            name = restOf(line);
            colorPicture.clear();
            continue;
        }
        if (!now) continue;
        Part& look = now->look;
        const auto take = [&](Map which) {
            const Named named = namedIn(line);
            look.map(which) = {pictureNamed(named.file, others, mesh), 0};
            return named;
        };
        if (kind == "kd") {
            now->color = colorOf(line);
        } else if (kind == "ke") {
            look.glow = colorOf(line);
            for (float& light : look.glow) light = std::isfinite(light) ? std::clamp(light, 0.0f, 100.0f) : 0;
            now->hasGlow = std::max({look.glow[0], look.glow[1], look.glow[2]}) > kBlack;
        } else if (kind == "ns") {
            now->shininess = numberOf(wordOf(line));
        } else if (kind == "d") {
            look.color[3] = partOf(line);
        } else if (kind == "tr") {
            look.color[3] = 1 - partOf(line);
        } else if (kind == "pr") {
            look.roughness = partOf(line);
            now->hasRoughness = true;
        } else if (kind == "pm") {
            look.metal = partOf(line);
        } else if (kind == "map_kd") {
            colorPicture = take(Map::Color).file;
        } else if (kind == "map_ke") {
            take(Map::Glow);
        } else if (kind == "map_pr") {
            take(Map::Roughness);
            look.roughness = 1;
            now->hasRoughness = true;
        } else if (kind == "map_pm") {
            take(Map::Metal);
            look.metal = 1;
        } else if (kind == "map_ao" || kind == "map_ka") {
            // Most write the picture of the color there again, which is no shade.
            if (kind == "map_ao") take(Map::Occlusion);
        } else if (kind == "norm" || kind == "map_kn" || kind == "map_bump" || kind == "bump") {
            const float strength = take(Map::Normal).strength;
            look.relief = std::isfinite(strength) ? std::clamp(strength, -8.0f, 8.0f) : 1;
        } else if (kind == "map_d") {
            now->holes = namedIn(line).file;
        }
    }
    finish();
}

bool guessMaps(const Bundle& others, Mesh& mesh, Part& look) {
    constexpr std::pair<std::string_view, Map> kWords[] = {
        {"basecolor", Map::Color}, {"base_color", Map::Color}, {"albedo", Map::Color}, {"diffuse", Map::Color}, {"_col", Map::Color}, {"_diff", Map::Color},
        {"normal", Map::Normal}, {"_nor", Map::Normal}, {"_nrm", Map::Normal}, {"rough", Map::Roughness}, {"occlusion", Map::Occlusion},
        {"_ao", Map::Occlusion}, {"emissi", Map::Glow}, {"metal", Map::Metal}};
    std::vector<std::string> pictures;
    for (const std::string_view ending : {".png", ".jpg", ".jpeg", ".webp", ".tga", ".bmp"}) {
        for (std::string& name : others.namesWith(ending)) pictures.push_back(std::move(name));
    }
    std::array<std::string_view, kMaps> found{};
    for (const std::string& picture : pictures) {
        const std::string small = low(picture.substr(picture.find_last_of("/\\") + 1));
        for (const auto& [word, map] : kWords) {
            if (small.find(word) == std::string::npos) continue;
            std::string_view& slot = found[static_cast<size_t>(map)];
            // Of two kinds of normals, those of DirectX go the other way.
            if (slot.empty() || low(slot).find("dx") != std::string::npos) slot = picture;
            break;
        }
    }
    // One alone can only be the color.
    if (pictures.size() == 1) found = {pictures.front()};
    if (found[static_cast<size_t>(Map::Color)].empty()) return false;
    look = {.isPhysical = true, .roughness = 0.7f};
    for (size_t i = 0; i < kMaps; i++) look.maps[i].picture = pictureNamed(found[i], others, mesh);
    if (look.map(Map::Roughness).picture >= 0) look.roughness = 1;
    if (look.map(Map::Metal).picture >= 0) look.metal = 1;
    if (look.map(Map::Glow).picture >= 0) look.glow = {1, 1, 1};
    return true;
}

}  // namespace kortavo::model
