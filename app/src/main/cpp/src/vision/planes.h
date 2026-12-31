#pragma once

#include <cstddef>
#include <vector>

namespace kortavo::vision {

// Numbers in layers that lie one after the other, each as a picture.
struct Planes {
    int count = 0, width = 0, height = 0;
    std::vector<float> numbers;

    Planes() = default;
    Planes(int layers, int w, int h) : count(layers), width(w), height(h), numbers(static_cast<size_t>(layers) * area()) {}

    size_t area() const { return static_cast<size_t>(width) * static_cast<size_t>(height); }
    float* at(int layer) { return numbers.data() + static_cast<size_t>(layer) * area(); }
    const float* at(int layer) const { return numbers.data() + static_cast<size_t>(layer) * area(); }
};

// Layers of the same size from several places, as if they lay in one.
struct Stack {
    int width = 0, height = 0;
    std::vector<const float*> layers;

    Stack() = default;
    Stack(const Planes& planes) { add(planes); }  // NOLINT: every Planes is one
    Stack& add(const Planes& planes, int first = 0, int count = -1) {
        width = planes.width;
        height = planes.height;
        for (int i = 0; i < (count < 0 ? planes.count - first : count); i++) layers.push_back(planes.at(first + i));
        return *this;
    }
};

}  // namespace kortavo::vision
