#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "base/pixels.h"

namespace kortavo::vision {

// The model that comes with the program: Robust Video Matting, from tools/pack_person_model.py.
std::span<const std::byte> ownPersonModel();

// Finds people in the pictures of a video: how much of each pixel belongs to them. It remembers the pictures before, which
// keeps edges from trembling, so they have to come in their order.
class PersonNet {
public:
    explicit PersonNet(std::span<const std::byte> model);
    ~PersonNet();

    // False when the model is another one, or damaged. Then nothing may be asked of it.
    bool isReady() const;
    // Both sides of a picture must be a multiple of this.
    static constexpr int kGrain = 16;
    // A byte for each pixel, 255 for a person. All pictures must have the same size until forget().
    std::vector<uint8_t> next(const Pixels& picture);
    // What comes next has nothing to do with what came before.
    void forget();

private:
    struct Layers;
    std::unique_ptr<Layers> layers_;
};

}  // namespace kortavo::vision
