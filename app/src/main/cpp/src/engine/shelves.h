#pragma once

#include "engine/file_shelf.h"
#include "media/lut.h"
#include "media/media_library.h"
#include "media/model.h"

namespace kortavo::engine {

using ModelShelf = FileShelf<media::Model>;
using LutShelf = FileShelf<media::Lut>;

inline ModelShelf modelShelf(media::MediaLibrary& library, std::function<void()> wake = {}) {
    return ModelShelf([&library](const std::string& path) {
        media::ModelPtr model;
        (void)media::loadModel(library, path, model);
        return model;
    }, std::move(wake));
}

inline LutShelf lutShelf(std::function<void()> wake = {}) {
    return LutShelf([](const std::string& path) {
        media::LutPtr lut;
        (void)media::loadLut(path, lut);
        return lut;
    }, std::move(wake));
}

}  // namespace kortavo::engine
