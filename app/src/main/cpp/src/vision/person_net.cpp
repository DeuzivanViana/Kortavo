#include "vision/person_net.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <optional>

#include "vision/convolution.h"

namespace kortavo::vision {
namespace {

constexpr char kMagic[] = {'K', 'P', 'M', '1'};
constexpr std::array<float, 3> kMean{0.485f, 0.456f, 0.406f}, kSpread{0.229f, 0.224f, 0.225f};  // of the pictures it learned from

// The mean of each layer decides how much the layer counts.
class Attention {
public:
    Attention(Numbers& numbers, int count, int inner) : first_(numbers, {count, inner}), second_(numbers, {inner, count}) {}

    void operator()(Planes& planes, Workers& workers) const;

private:
    Convolution first_, second_;
};

Planes meansOf(const Planes& planes, Workers& workers) {
    Planes means(planes.count, 1, 1);
    workers.share(planes.count, [&](int layer) {
        double sum = 0;
        const float* numbers = planes.at(layer);
        for (size_t i = 0; i < planes.area(); i++) sum += static_cast<double>(numbers[i]);
        *means.at(layer) = static_cast<float>(sum / static_cast<double>(planes.area()));
    });
    return means;
}

void scale(Planes& planes, const Planes& times, Workers& workers) {
    workers.share(planes.count, [&](int layer) {
        float* numbers = planes.at(layer);
        for (size_t i = 0; i < planes.area(); i++) numbers[i] *= *times.at(layer);
    });
}

void Attention::operator()(Planes& planes, Workers& workers) const {
    scale(planes, second_(first_(meansOf(planes, workers), Bend::Relu, workers), Bend::HardSigmoid, workers), workers);
}

struct BlockShape {
    int in, wide, out, side;
    int stride = 1, spread = 1;
    int attention = 0;  // its inner size; 0: none
    Bend bend = Bend::HardSwish;
};

// Of MobileNetV3: wider, a look around in each layer, and narrow again.
class Block {
public:
    Block(Numbers& numbers, const BlockShape& shape) : shape_(shape) {
        if (shape.wide != shape.in) widen_.emplace(numbers, Shape{shape.in, shape.wide});
        look_ = LayerwiseConvolution(numbers, shape.wide, shape.side, shape.stride, shape.spread);
        if (shape.attention > 0) attention_.emplace(numbers, shape.wide, shape.attention);
        narrow_ = Convolution(numbers, {shape.wide, shape.out});
    }

    Planes operator()(const Planes& in, Workers& workers) const {
        Planes planes = widen_ ? look_((*widen_)(in, shape_.bend, workers), shape_.bend, workers) : look_(in, shape_.bend, workers);
        if (attention_) (*attention_)(planes, workers);
        planes = narrow_(planes, Bend::None, workers);
        if (shape_.stride == 1 && shape_.in == shape_.out) {
            for (size_t i = 0; i < planes.numbers.size(); i++) planes.numbers[i] += in.numbers[i];
        }
        return planes;
    }

private:
    BlockShape shape_;
    std::optional<Convolution> widen_;
    LayerwiseConvolution look_;
    std::optional<Attention> attention_;
    Convolution narrow_;
};

constexpr BlockShape kBlocks[] = {
    {16, 16, 16, 3, 1, 1, 0, Bend::Relu},
    {16, 64, 24, 3, 2, 1, 0, Bend::Relu},
    {24, 72, 24, 3, 1, 1, 0, Bend::Relu},
    {24, 72, 40, 5, 2, 1, 24, Bend::Relu},
    {40, 120, 40, 5, 1, 1, 32, Bend::Relu},
    {40, 120, 40, 5, 1, 1, 32, Bend::Relu},
    {40, 240, 80, 3, 2},
    {80, 200, 80, 3},
    {80, 184, 80, 3},
    {80, 184, 80, 3},
    {80, 480, 112, 3, 1, 1, 120},
    {112, 672, 112, 3, 1, 1, 168},
    {112, 672, 160, 5, 1, 2, 168},
    {160, 960, 160, 5, 1, 2, 240},
    {160, 960, 160, 5, 1, 2, 240},
};
// After these blocks the picture is half, a quarter and an eighth as large, and is kept for the way back.
constexpr size_t kHalf = 0, kQuarter = 2, kEighth = 5;

// Remembers what it saw in the pictures before, and decides what of it still holds.
class Memory {
public:
    Memory(Numbers& numbers, int count) : count_(count), gates_(numbers, {2 * count, 2 * count, 3}), fresh_(numbers, {2 * count, count, 3}) {}

    // Looks at the layers from `first` on.
    const Planes& operator()(const Planes& in, int first, Workers& workers) {
        if (held_.numbers.empty()) held_ = Planes(count_, in.width, in.height);
        const Planes gates = gates_(Stack().add(in, first).add(held_), Bend::Sigmoid, workers);
        Planes kept = held_;
        for (size_t i = 0; i < kept.numbers.size(); i++) kept.numbers[i] *= gates.numbers[i];
        const Planes fresh = fresh_(Stack().add(in, first).add(kept), Bend::Tanh, workers);
        const float* const renew = gates.at(count_);
        for (size_t i = 0; i < held_.numbers.size(); i++) held_.numbers[i] += renew[i] * (fresh.numbers[i] - held_.numbers[i]);
        return held_;
    }
    void forget() { held_ = {}; }

private:
    int count_;
    Convolution gates_, fresh_;
    Planes held_;
};

Planes halved(const Planes& in) {
    Planes out(in.count, in.width / 2, in.height / 2);
    for (int layer = 0; layer < in.count; layer++) {
        float* to = out.at(layer);
        for (int y = 0; y < out.height; y++) {
            const float *a = in.at(layer) + static_cast<ptrdiff_t>(2 * y) * in.width, *b = a + in.width;
            for (int x = 0; x < out.width; x++) *to++ = (a[2 * x] + a[2 * x + 1] + b[2 * x] + b[2 * x + 1]) / 4;
        }
    }
    return out;
}

// Twice as large; between the middles of four numbers it goes smoothly from one to the other.
Planes doubled(const Planes& first, int count, const Planes& second, Workers& workers) {
    const Stack in = Stack().add(first, 0, count).add(second);
    Planes out(static_cast<int>(in.layers.size()), in.width * 2, in.height * 2);
    workers.share(out.count, [&](int layer) {
        const float* from = in.layers[static_cast<size_t>(layer)];
        for (int y = 0; y < out.height; y++) {
            const int near = y / 2, far = std::clamp(y % 2 == 0 ? near - 1 : near + 1, 0, in.height - 1);
            const float *a = from + static_cast<ptrdiff_t>(near) * in.width, *b = from + static_cast<ptrdiff_t>(far) * in.width;
            float* to = out.at(layer) + static_cast<ptrdiff_t>(y) * out.width;
            const auto mixed = [&](int x) { return a[x] * 0.75f + b[x] * 0.25f; };
            for (int x = 0; x < in.width; x++) {
                const float here = mixed(x) * 0.75f;
                to[2 * x] = here + mixed(std::max(x - 1, 0)) * 0.25f;
                to[2 * x + 1] = here + mixed(std::min(x + 1, in.width - 1)) * 0.25f;
            }
        }
    });
    return out;
}

}  // namespace

// In the order of the file.
struct PersonNet::Layers {
    explicit Layers(Numbers& n)
        : first(n, {3, 16, 3, 2}), blocks(blocksOf(n)), last(n, {160, 960}), seen(n, {960, 128}), counts(n, {960, 128, 1, 1, false}),
          memory4(n, 64), join3(n, {171, 80, 3}), memory3(n, 40), join2(n, {107, 40, 3}), memory2(n, 20), join1(n, {59, 32, 3}), memory1(n, 16),
          join0(n, {35, 16, 3}), smooth(n, {16, 16, 3}), matte(n, {16, 4}) {}

    static std::vector<Block> blocksOf(Numbers& numbers) {
        std::vector<Block> blocks;
        for (const BlockShape& shape : kBlocks) blocks.emplace_back(numbers, shape);
        return blocks;
    }

    // The way back up at one size: what is known from the smaller one, what was seen at this one on the way down, and the
    // picture. The first half of the layers goes on by itself, the other through the memory.
    Planes joined(const Convolution& join, Memory& memory, const Planes& known, const Planes& before, const Planes& picture) {
        const Planes planes = join(Stack(known).add(before).add(picture), Bend::Relu, workers);
        return doubled(planes, planes.count / 2, memory(planes, planes.count / 2, workers), workers);
    }

    Planes matteOf(const Planes& picture) {
        Planes even = picture;
        for (int layer = 0; layer < even.count; layer++) {
            const auto i = static_cast<size_t>(layer);
            for (float* at = even.at(layer); at != even.at(layer) + even.area(); at++) *at = (*at - kMean[i]) / kSpread[i];
        }
        Planes planes = first(even, Bend::HardSwish, workers), half, quarter, eighth;
        for (size_t i = 0; i < blocks.size(); i++) {
            planes = blocks[i](planes, workers);
            if (i == kHalf) half = planes;
            if (i == kQuarter) quarter = planes;
            if (i == kEighth) eighth = planes;
        }
        planes = last(planes, Bend::HardSwish, workers);
        Planes deep = seen(planes, Bend::Relu, workers);
        scale(deep, counts(meansOf(planes, workers), Bend::Sigmoid, workers), workers);

        const Planes picture2 = halved(picture), picture4 = halved(picture2), picture8 = halved(picture4);
        planes = doubled(deep, deep.count / 2, memory4(deep, deep.count / 2, workers), workers);
        planes = joined(join3, memory3, planes, eighth, picture8);
        planes = joined(join2, memory2, planes, quarter, picture4);
        planes = joined(join1, memory1, planes, half, picture2);
        planes = smooth(join0(Stack(planes).add(picture), Bend::Relu, workers), Bend::Relu, workers);
        return matte(planes, Bend::None, workers);
    }

    Workers workers{Workers::usual()};
    Convolution first;
    std::vector<Block> blocks;
    Convolution last, seen, counts;
    Memory memory4;
    Convolution join3;
    Memory memory3;
    Convolution join2;
    Memory memory2;
    Convolution join1;
    Memory memory1;
    Convolution join0, smooth, matte;
};

PersonNet::PersonNet(std::span<const std::byte> model) {
    if (model.size() < sizeof kMagic || std::memcmp(model.data(), kMagic, sizeof kMagic) != 0) return;
    Numbers numbers(model.subspan(sizeof kMagic));
    layers_ = std::make_unique<Layers>(numbers);
    if (numbers.ranOut() || !numbers.isAtEnd()) layers_.reset();
}

PersonNet::~PersonNet() = default;

bool PersonNet::isReady() const { return layers_ != nullptr; }

std::vector<uint8_t> PersonNet::next(const Pixels& picture) {
    Planes planes(3, picture.width, picture.height);
    for (size_t i = 0; i < planes.area(); i++) {
        for (int c = 0; c < 3; c++) planes.at(c)[i] = static_cast<float>(picture.rgba[i * 4 + static_cast<size_t>(c)]) / 255;
    }
    const Planes found = layers_->matteOf(planes);
    std::vector<uint8_t> matte(planes.area());
    constexpr int kMatte = 3;  // before it comes the color of the person, which nobody needs
    std::transform(found.at(kMatte), found.at(kMatte) + matte.size(), matte.begin(), [](float part) { return static_cast<uint8_t>(std::lround(std::clamp(part, 0.0f, 1.0f) * 255)); });
    return matte;
}

void PersonNet::forget() {
    for (Memory* memory : {&layers_->memory4, &layers_->memory3, &layers_->memory2, &layers_->memory1}) memory->forget();
}

}  // namespace kortavo::vision
