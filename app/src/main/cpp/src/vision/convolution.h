#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "vision/planes.h"
#include "vision/workers.h"

namespace kortavo::vision {

// What is done with each number at the end.
enum class Bend { None, Relu, HardSwish, HardSigmoid, Sigmoid, Tanh };
void bend(float* numbers, size_t count, Bend how);

// Takes the numbers of a model from its file, one after the other. After the end it gives zeros and says so.
class Numbers {
public:
    explicit Numbers(std::span<const std::byte> bytes) : left_(bytes) {}

    std::vector<float> floats(size_t count);
    // `rows` times `each` numbers: a float for each row to multiply by, then a byte for every number.
    std::vector<float> weights(size_t rows, size_t each);
    bool ranOut() const { return ranOut_; }
    bool isAtEnd() const { return left_.empty(); }

private:
    bool take(void* to, size_t bytes);

    std::span<const std::byte> left_;
    bool ranOut_ = false;
};

struct Shape {
    int in = 0, out = 0;
    int side = 1;     // of the square that is looked at
    int stride = 1;
    bool biased = true;
};

// Every output is a sum over all layers of the input.
class Convolution {
public:
    Convolution() = default;
    Convolution(Numbers& numbers, const Shape& shape);
    Planes operator()(const Stack& in, Bend how, Workers& workers) const;

private:
    Shape shape_;
    std::vector<float> packed_, bias_;  // packed_: in the order in which they are multiplied
};

// Every output looks at one layer of the input only.
class LayerwiseConvolution {
public:
    LayerwiseConvolution() = default;
    LayerwiseConvolution(Numbers& numbers, int count, int side, int stride, int spread);
    Planes operator()(const Planes& in, Bend how, Workers& workers) const;

private:
    int count_ = 0, side_ = 1, stride_ = 1, spread_ = 1;  // spread_: how far apart the numbers it looks at are
    std::vector<float> weights_, bias_;
};

}  // namespace kortavo::vision
