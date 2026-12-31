#include "vision/convolution.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace kortavo::vision {
namespace {

// Four numbers that the processor works on at once; GCC and Clang know this type on every processor.
typedef float Four __attribute__((vector_size(16)));

// How many outputs and how many places are worked out together: as many as the registers hold.
#if defined(__aarch64__)
constexpr size_t kRows = 8;
#else
constexpr size_t kRows = 4;
#endif
constexpr size_t kFours = 2, kPlaces = kFours * 4;

Four load(const float* from) {
    Four four;
    std::memcpy(&four, from, sizeof four);
    return four;
}

// sums[row][place] = the sum over i of weights[i][row] * inputs[i][place].
void multiply(const float* weights, const float* inputs, size_t count, float* sums) {
    Four sum[kRows][kFours] = {};
    for (size_t i = 0; i < count; i++) {
        const Four a = load(inputs), b = load(inputs + 4);
        for (size_t row = 0; row < kRows; row++) {
            sum[row][0] += a * weights[row];
            sum[row][1] += b * weights[row];
        }
        weights += kRows;
        inputs += kPlaces;
    }
    std::memcpy(sums, sum, sizeof sum);
}

// e to the power of x, close enough for a float: a power of two, and a polynomial for what is left.
float power(float x) {
    x = std::clamp(x, -87.0f, 87.0f) * 1.44269504f;
    const auto whole = static_cast<int32_t>(x + 127.5f) - 127;  // the nearest
    const float rest = (x - static_cast<float>(whole)) * 0.693147181f;
    const float part = 1 + rest * (1 + rest * (0.5f + rest * (0.166666667f + rest * (0.0416666667f + rest * (0.00833333333f + rest * 0.00138888889f)))));
    const int32_t bits = (whole + 127) << 23;
    float times;
    std::memcpy(&times, &bits, sizeof times);
    return part * times;
}

}  // namespace

void bend(float* numbers, size_t count, Bend how) {
    switch (how) {
        case Bend::None: break;
        case Bend::Relu: for (size_t i = 0; i < count; i++) numbers[i] = std::max(numbers[i], 0.0f); break;
        case Bend::HardSwish: for (size_t i = 0; i < count; i++) numbers[i] *= std::clamp(numbers[i] / 6 + 0.5f, 0.0f, 1.0f); break;
        case Bend::HardSigmoid: for (size_t i = 0; i < count; i++) numbers[i] = std::clamp(numbers[i] / 6 + 0.5f, 0.0f, 1.0f); break;
        case Bend::Sigmoid: for (size_t i = 0; i < count; i++) numbers[i] = 1 / (1 + power(-numbers[i])); break;
        case Bend::Tanh: for (size_t i = 0; i < count; i++) numbers[i] = 2 / (1 + power(-2 * numbers[i])) - 1; break;
    }
}

bool Numbers::take(void* to, size_t bytes) {
    if (ranOut_ || bytes > left_.size()) {
        ranOut_ = true;
        return false;
    }
    std::memcpy(to, left_.data(), bytes);
    left_ = left_.subspan(bytes);
    return true;
}

std::vector<float> Numbers::floats(size_t count) {
    std::vector<float> floats(count);
    take(floats.data(), count * sizeof(float));
    return floats;
}

std::vector<float> Numbers::weights(size_t rows, size_t each) {
    const std::vector<float> times = floats(rows);
    std::vector<int8_t> bytes(rows * each);
    take(bytes.data(), bytes.size());
    std::vector<float> weights(bytes.size());
    for (size_t i = 0; i < weights.size(); i++) weights[i] = static_cast<float>(bytes[i]) * times[i / each];
    return weights;
}

// ---------------------------------------------------------------- Convolution

Convolution::Convolution(Numbers& numbers, const Shape& shape) : shape_(shape) {
    const auto out = static_cast<size_t>(shape.out), each = static_cast<size_t>(shape.in * shape.side * shape.side);
    const std::vector<float> weights = numbers.weights(out, each);
    bias_ = shape.biased ? numbers.floats(out) : std::vector<float>(out);
    const size_t blocks = (out + kRows - 1) / kRows;
    packed_.assign(blocks * kRows * each, 0);
    for (size_t row = 0; row < out; row++) {
        for (size_t i = 0; i < each; i++) packed_[(row / kRows * each + i) * kRows + row % kRows] = weights[row * each + i];
    }
}

Planes Convolution::operator()(const Stack& in, Bend how, Workers& workers) const {
    const int side = shape_.side, stride = shape_.stride, margin = side / 2;
    Planes out(shape_.out, (in.width + stride - 1) / stride, (in.height + stride - 1) / stride);
    const auto each = static_cast<size_t>(shape_.in * side * side);
    // Where only single places count, rows mean nothing and all of it is one long row.
    const bool isFlat = side == 1 && stride == 1;
    const int width = isFlat ? out.width * out.height : out.width, rows = isFlat ? 1 : out.height;
    constexpr int kPlacesNow = static_cast<int>(kPlaces);
    const int panels = (width + kPlacesNow - 1) / kPlacesNow;
    constexpr int kPanelsAtOnce = 16;
    const int perRow = (panels + kPanelsAtOnce - 1) / kPanelsAtOnce;

    // The numbers all outputs need for the places from (x, y) on, in the order of the weights; zero beyond the edges.
    const auto gather = [&](int x, int y, int places, float* to) {
        for (const float* layer : in.layers) {
            for (int down = 0; down < side; down++) {
                const int fromY = y * stride + down - margin;
                const float* row = layer + static_cast<ptrdiff_t>(fromY) * in.width;
                for (int across = 0; across < side; across++, to += kPlaces) {
                    const int fromX = x * stride + across - margin;
                    if (isFlat && places == kPlacesNow) {
                        std::memcpy(to, layer + x, sizeof(float) * kPlaces);
                    } else if (!isFlat && (fromY < 0 || fromY >= in.height)) {
                        std::fill_n(to, kPlaces, 0.0f);
                    } else if (!isFlat && stride == 1 && fromX >= 0 && fromX + kPlacesNow <= in.width) {
                        std::memcpy(to, row + fromX, sizeof(float) * kPlaces);
                    } else {
                        const int end = isFlat ? width : in.width;
                        for (int i = 0; i < kPlacesNow; i++) {
                            const int at = fromX + i * stride;
                            to[i] = i < places && at >= 0 && at < end ? row[at] : 0.0f;
                        }
                    }
                }
            }
        }
    };

    workers.share(rows * perRow, [&](int part) {
        const int y = part / perRow, first = part % perRow * kPanelsAtOnce;
        thread_local std::vector<float> inputs;
        inputs.resize(each * kPlaces);
        float sums[kRows * kPlaces];
        for (int panel = first; panel < std::min(first + kPanelsAtOnce, panels); panel++) {
            const int x = panel * kPlacesNow, places = std::min(kPlacesNow, width - x);
            gather(x, y, places, inputs.data());
            for (size_t row = 0; row < bias_.size(); row += kRows) {
                multiply(packed_.data() + row * each, inputs.data(), each, sums);
                for (size_t i = 0; i < std::min(kRows, bias_.size() - row); i++) {
                    float* to = out.at(static_cast<int>(row + i)) + static_cast<size_t>(y) * static_cast<size_t>(width) + x;
                    for (int place = 0; place < places; place++) to[place] = sums[i * kPlaces + static_cast<size_t>(place)] + bias_[row + i];
                    bend(to, static_cast<size_t>(places), how);
                }
            }
        }
    });
    return out;
}

// ---------------------------------------------------------------- LayerwiseConvolution

LayerwiseConvolution::LayerwiseConvolution(Numbers& numbers, int count, int side, int stride, int spread) : count_(count), side_(side), stride_(stride), spread_(spread) {
    weights_ = numbers.weights(static_cast<size_t>(count), static_cast<size_t>(side * side));
    bias_ = numbers.floats(static_cast<size_t>(count));
}

Planes LayerwiseConvolution::operator()(const Planes& in, Bend how, Workers& workers) const {
    Planes out(count_, (in.width + stride_ - 1) / stride_, (in.height + stride_ - 1) / stride_);
    const int margin = side_ / 2 * spread_, wide = in.width + 2 * margin;
    workers.share(count_, [&](int layer) {
        thread_local std::vector<float> roomy;  // the layer with zeros around it
        roomy.assign(static_cast<size_t>(wide) * static_cast<size_t>(in.height + 2 * margin), 0);
        for (int y = 0; y < in.height; y++) std::copy_n(in.at(layer) + static_cast<ptrdiff_t>(y) * in.width, in.width, roomy.data() + static_cast<ptrdiff_t>(y + margin) * wide + margin);
        const float* weights = weights_.data() + static_cast<ptrdiff_t>(layer) * side_ * side_;
        for (int y = 0; y < out.height; y++) {
            float* const to = out.at(layer) + static_cast<ptrdiff_t>(y) * out.width;
            std::fill_n(to, out.width, bias_[static_cast<size_t>(layer)]);
            for (int down = 0; down < side_; down++) {
                const float* const row = roomy.data() + static_cast<ptrdiff_t>(y * stride_ + down * spread_) * wide;
                for (int across = 0; across < side_; across++) {
                    const float weight = weights[down * side_ + across];
                    const float* const from = row + across * spread_;
                    if (stride_ == 1) for (int x = 0; x < out.width; x++) to[x] += weight * from[x];
                    else for (int x = 0; x < out.width; x++) to[x] += weight * from[x * stride_];
                }
            }
            bend(to, static_cast<size_t>(out.width), how);
        }
    });
    return out;
}

}  // namespace kortavo::vision
