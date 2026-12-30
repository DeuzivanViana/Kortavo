#include "media/model.h"

#include "media/media_library.h"
#include "model/model_file.h"

namespace kortavo::media {
namespace {

constexpr size_t kFew = 4;
constexpr int kLongest = 2048, kLongestOfMany = 1024;  // pixels: they all stay in memory

}  // namespace

ModelPtr loadModel(MediaLibrary& library, const std::string& path) {
    auto loaded = std::make_shared<Model>();
    if (!model::load(path, loaded->mesh).ok()) return nullptr;
    for (const std::string& file : loaded->mesh.pictures) {
        const FramePtr frame = library.decodeImage(file, loaded->mesh.pictures.size() <= kFew ? kLongest : kLongestOfMany);
        loaded->pictures.push_back(frame && frame->pixels() != nullptr ? std::shared_ptr<const Pixels>(frame, frame->pixels()) : nullptr);
    }
    loaded->mesh.pictures = {};
    return loaded;
}

}  // namespace kortavo::media
