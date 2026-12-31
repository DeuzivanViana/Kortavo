#include "base/inflate.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace kortavo {
namespace {

constexpr int kLongestCode = 15;
constexpr size_t kLetters = 288, kDistances = 30, kEnd = 256;

// Bits come from the lowest of each byte on. Behind the end there are zeros, and it is remembered.
class Bits {
public:
    explicit Bits(std::string_view from) : from_(from) {}

    uint32_t peek(int count) {
        while (held_ < count) {
            if (at_ < from_.size()) bits_ |= static_cast<uint64_t>(static_cast<uint8_t>(from_[at_])) << held_;
            at_++;
            held_ += 8;
        }
        return static_cast<uint32_t>(bits_ & ((uint64_t{1} << count) - 1));
    }
    void skip(int count) {
        bits_ >>= count;
        held_ -= count;
    }
    uint32_t take(int count) {
        const uint32_t bits = peek(count);
        skip(count);
        return bits;
    }
    // Whole bytes, from the next one that begins.
    std::optional<std::string_view> bytes(size_t count) {
        skip(held_ % 8);
        const size_t begin = at_ - static_cast<size_t>(held_ / 8);
        if (begin > from_.size() || count > from_.size() - begin) return std::nullopt;
        at_ = begin + count;
        bits_ = 0;
        held_ = 0;
        return from_.substr(begin, count);
    }
    bool isBeyondEnd() const { return at_ - static_cast<size_t>(held_ / 8) > from_.size(); }

private:
    std::string_view from_;
    size_t at_ = 0;
    uint64_t bits_ = 0;
    int held_ = 0;
};

// Which letter a code stands for, looked up with as many bits as the longest one has.
class Codes {
public:
    // How long the code of each letter is; 0: it has none.
    explicit Codes(std::span<const uint8_t> lengths) : table_(size_t{1} << kLongestCode) {
        std::array<int, kLongestCode + 1> count{}, next{};
        for (const uint8_t length : lengths) count[length]++;
        count[0] = 0;
        int code = 0, left = 1;
        for (size_t length = 1; length <= kLongestCode; length++) {
            code = (code + count[length - 1]) << 1;
            next[length] = code;
            left = left * 2 - count[length];
            if (left < 0) return;  // more codes than there can be
        }
        for (size_t letter = 0; letter < lengths.size(); letter++) {
            const int length = lengths[letter];
            if (length == 0) continue;
            size_t turned = 0;  // codes come with their highest bit first
            for (int bit = 0, own = next[static_cast<size_t>(length)]++; bit < length; bit++) turned |= static_cast<size_t>(own >> bit & 1) << (length - 1 - bit);
            for (size_t at = turned; at < table_.size(); at += size_t{1} << length) table_[at] = static_cast<uint16_t>(letter << 4 | static_cast<size_t>(length));
        }
        valid_ = true;
    }

    // -1 when there is no such code.
    int read(Bits& bits) const {
        const uint16_t found = table_[bits.peek(kLongestCode)];
        if (!valid_ || found == 0) return -1;
        bits.skip(found & 15);
        return found >> 4;
    }

private:
    std::vector<uint16_t> table_;
    bool valid_ = false;
};

struct Step {
    int base, bits;
};
constexpr std::array<Step, 29> kLengths{{{3, 0}, {4, 0}, {5, 0}, {6, 0}, {7, 0}, {8, 0}, {9, 0}, {10, 0}, {11, 1}, {13, 1}, {15, 1}, {17, 1}, {19, 2}, {23, 2}, {27, 2},
                                         {31, 2}, {35, 3}, {43, 3}, {51, 3}, {59, 3}, {67, 4}, {83, 4}, {99, 4}, {115, 4}, {131, 5}, {163, 5}, {195, 5}, {227, 5}, {258, 0}}};
constexpr std::array<Step, kDistances> kBack{{{1, 0}, {2, 0}, {3, 0}, {4, 0}, {5, 1}, {7, 1}, {9, 2}, {13, 2}, {17, 3}, {25, 3}, {33, 4}, {49, 4}, {65, 5}, {97, 5}, {129, 6},
                                              {193, 6}, {257, 7}, {385, 7}, {513, 8}, {769, 8}, {1025, 9}, {1537, 9}, {2049, 10}, {3073, 10}, {4097, 11}, {6145, 11},
                                              {8193, 12}, {12289, 12}, {16385, 13}, {24577, 13}}};

bool readLetters(Bits& bits, const Codes& letters, const Codes& distances, size_t size, std::string& out) {
    while (!bits.isBeyondEnd()) {
        const int letter = letters.read(bits);
        if (letter < 0) return false;
        if (letter == static_cast<int>(kEnd)) return true;
        if (letter < static_cast<int>(kEnd)) {
            if (out.size() >= size) return false;
            out += static_cast<char>(letter);
            continue;
        }
        const size_t step = static_cast<size_t>(letter) - kEnd - 1;
        if (step >= kLengths.size()) return false;
        const size_t length = static_cast<size_t>(kLengths[step].base) + bits.take(kLengths[step].bits);
        const int far = distances.read(bits);
        if (far < 0 || far >= static_cast<int>(kBack.size())) return false;
        const Step& way = kBack[static_cast<size_t>(far)];
        const size_t back = static_cast<size_t>(way.base) + bits.take(way.bits);
        if (back > out.size() || length > size - out.size()) return false;
        for (size_t i = 0; i < length; i++) out += out[out.size() - back];  // it may repeat what it writes itself
    }
    return false;
}

const Codes& usualLetters() {
    static const Codes codes = [] {
        std::array<uint8_t, kLetters> lengths{};
        for (size_t i = 0; i < lengths.size(); i++) lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
        return Codes(lengths);
    }();
    return codes;
}

const Codes& usualDistances() {
    static const Codes codes = [] {
        std::array<uint8_t, 32> lengths{};
        lengths.fill(5);
        return Codes(lengths);
    }();
    return codes;
}

// A block that brings its own codes, which are packed themselves.
bool readOwn(Bits& bits, size_t size, std::string& out) {
    constexpr std::array<uint8_t, 19> kOrder{16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    const size_t letters = bits.take(5) + 257, distances = bits.take(5) + 1, steps = bits.take(4) + 4;
    if (letters > kLetters) return false;
    std::array<uint8_t, 19> small{};
    for (size_t i = 0; i < steps; i++) small[kOrder[i]] = static_cast<uint8_t>(bits.take(3));
    const Codes codes(small);
    std::vector<uint8_t> lengths;
    while (lengths.size() < letters + distances) {
        const int code = codes.read(bits);
        if (code < 0 || bits.isBeyondEnd() || (code == 16 && lengths.empty())) return false;
        if (code < 16) {
            lengths.push_back(static_cast<uint8_t>(code));
            continue;
        }
        const uint8_t value = code == 16 ? lengths.back() : uint8_t{0};
        lengths.insert(lengths.end(), code == 16 ? bits.take(2) + 3 : code == 17 ? bits.take(3) + 3 : bits.take(7) + 11, value);
    }
    if (lengths.size() != letters + distances) return false;
    const std::span<const uint8_t> all(lengths);
    return readLetters(bits, Codes(all.first(letters)), Codes(all.subspan(letters)), size, out);
}

}  // namespace

std::optional<std::string> inflated(std::string_view packed, size_t size) {
    constexpr size_t kMostAtOnce = 1 << 20;  // the size may be a lie
    std::string out;
    out.reserve(std::min(size, kMostAtOnce));
    Bits bits(packed);
    for (bool isLast = false; !isLast;) {
        isLast = bits.take(1) != 0;
        const uint32_t kind = bits.take(2);
        if (kind == 0) {
            const auto head = bits.bytes(4);
            if (!head) return std::nullopt;
            const auto byte = [&head](size_t i) { return static_cast<size_t>(static_cast<uint8_t>((*head)[i])); };
            const size_t length = byte(0) | byte(1) << 8;
            const auto plain = bits.bytes(length);
            if (length != ((byte(2) | byte(3) << 8) ^ 0xFFFF) || !plain || length > size - out.size()) return std::nullopt;
            out += *plain;
        } else if (kind == 3 || !(kind == 1 ? readLetters(bits, usualLetters(), usualDistances(), size, out) : readOwn(bits, size, out))) {
            return std::nullopt;
        }
        if (bits.isBeyondEnd()) return std::nullopt;
    }
    if (out.size() != size) return std::nullopt;
    return out;
}

}  // namespace kortavo
