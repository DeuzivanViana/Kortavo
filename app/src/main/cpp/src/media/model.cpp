#include "media/model.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "media/media_library.h"
#include "model/model_file.h"

namespace kortavo::media {
namespace {

// All of them stay in memory: the more there are, the smaller. The longest side, in pixels.
int longestOf(size_t pictures) { return pictures <= 6 ? 2048 : pictures <= 24 ? 1024 : 512; }

// Of heights, which are gray. Normals are mostly blue.
bool isGray(const Pixels& pixels) {
    constexpr int kSame = 12;
    for (size_t i = 0; i < pixels.rgba.size(); i += 4 * 97) {
        if (std::abs(pixels.rgba[i] - pixels.rgba[i + 2]) > kSame) return false;
    }
    return true;
}

// Which way the surface looks at each place of a picture of heights.
std::shared_ptr<const Pixels> normalsOf(const Pixels& heights) {
    constexpr float kSteep = 3;
    auto normals = std::make_shared<Pixels>(Pixels::blank(heights.width, heights.height));
    const auto at = [&heights](int x, int y) { return static_cast<float>(*heights.at((x + heights.width) % heights.width, (y + heights.height) % heights.height)) / 255; };
    for (int y = 0; y < heights.height; y++) {
        for (int x = 0; x < heights.width; x++) {
            const float right = (at(x - 1, y) - at(x + 1, y)) * kSteep, up = (at(x, y + 1) - at(x, y - 1)) * kSteep, length = std::sqrt(right * right + up * up + 1);
            uint8_t* const pixel = normals->at(x, y);
            const auto byte = [length](float part) { return static_cast<uint8_t>(std::lround((part / length * 0.5f + 0.5f) * 255)); };
            pixel[0] = byte(right);
            pixel[1] = byte(up);
            pixel[2] = byte(1);
            pixel[3] = 255;
        }
    }
    return normals;
}

}  // namespace

Status loadModel(MediaLibrary& library, const std::string& path, ModelPtr& model) {
    auto loaded = std::make_shared<Model>();
    if (Status status = model::load(path, loaded->mesh); !status.ok()) return status;
    std::vector<model::Picture> files = std::move(loaded->mesh.pictures);
    loaded->mesh.pictures.clear();
    loaded->missing = std::move(loaded->mesh.missing);
    for (size_t i = 0; i < files.size(); i++) {
        const FramePtr frame = files[i].file.empty() ? nullptr : library.decodeImage(files[i].file, longestOf(files.size()));
        std::shared_ptr<const Pixels> pixels = frame && frame->pixels() != nullptr && !frame->pixels()->empty() ? std::shared_ptr<const Pixels>(frame, frame->pixels()) : nullptr;
        if (!pixels) loaded->missing.push_back(files[i].name);
        const bool isRelief = std::any_of(loaded->mesh.parts.begin(), loaded->mesh.parts.end(), [i](const model::Part& part) { return part.map(model::Map::Normal).picture == static_cast<int>(i); });
        if (pixels && isRelief && isGray(*pixels)) pixels = normalsOf(*pixels);
        loaded->pictures.push_back(std::move(pixels));
        files[i].file = {};
    }
    model = std::move(loaded);
    return Status::success();
}

}  // namespace kortavo::media
