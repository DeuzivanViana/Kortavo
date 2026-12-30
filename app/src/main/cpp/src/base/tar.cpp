#include "base/tar.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <numeric>
#include <vector>

#include "base/files.h"

namespace kortavo {
namespace {

constexpr int64_t kBlock = 512;
constexpr size_t kPiece = 1 << 20;
// Where the fields of a header are, and how long.
constexpr size_t kMode = 100, kOwner = 108, kGroup = 116, kSize = 124, kSizeLength = 12, kTime = 136, kSum = 148, kSumLength = 8, kKind = 156, kMagic = 257;
constexpr int64_t kLargestOctal = 077777777777;

using Header = std::array<unsigned char, kBlock>;

int64_t whole(int64_t size) { return (size + kBlock - 1) / kBlock * kBlock; }

void putOctal(Header& header, size_t at, size_t length, int64_t value) { std::snprintf(reinterpret_cast<char*>(header.data() + at), length, "%0*llo", static_cast<int>(length - 1), static_cast<unsigned long long>(value)); }

// Of all bytes, with its own place as spaces.
int64_t sumOf(Header header) {
    std::memset(header.data() + kSum, ' ', kSumLength);
    return std::accumulate(header.begin(), header.end(), int64_t{0});
}

// Octal digits, or a large number in bytes with the first bit set. -1 when it is neither.
int64_t numberAt(const Header& header, size_t at, size_t length) {
    int64_t value = 0;
    if ((header[at] & 0x80) != 0) {
        for (size_t i = 1; i < length; i++) {
            if (value > INT64_MAX >> 9) return -1;
            value = value << 8 | header[at + i];
        }
        return value;
    }
    bool any = false;
    for (size_t i = at; i < at + length; i++) {
        const unsigned char c = header[i];
        if (c == ' ' && !any) continue;
        if (c == 0 || c == ' ') break;
        if (c < '0' || c > '7') return -1;
        value = value << 3 | (c - '0');
        any = true;
    }
    return any ? value : -1;
}

const char kFull[] = "The storage is full";

}  // namespace

Status TarWriter::begin(const std::string& name, int64_t size) {
    if (name.empty() || name.size() >= kLongestName) return Status::failure("This name is too long: " + name);
    Header header{};
    std::memcpy(header.data(), name.data(), name.size());
    putOctal(header, kMode, 8, 0644);
    putOctal(header, kOwner, 8, 0);
    putOctal(header, kGroup, 8, 0);
    putOctal(header, kTime, 12, 0);
    if (size <= kLargestOctal) {
        putOctal(header, kSize, kSizeLength, size);
    } else {
        header[kSize] = 0x80;
        for (size_t i = 0; i < 8; i++) header[kSize + kSizeLength - 1 - i] = static_cast<unsigned char>(size >> (8 * i));
    }
    header[kKind] = '0';
    std::memcpy(header.data() + kMagic, "ustar\00000", 8);
    std::snprintf(reinterpret_cast<char*>(header.data() + kSum), kSumLength, "%06llo", static_cast<unsigned long long>(sumOf(header)));
    header[kSum + 7] = ' ';
    file_.write(reinterpret_cast<const char*>(header.data()), kBlock);
    return file_ ? Status::success() : Status::failure(kFull);
}

Status TarWriter::fill(int64_t size) {
    static constexpr std::array<char, kBlock> kNothing{};
    file_.write(kNothing.data(), whole(size) - size);
    return file_ ? Status::success() : Status::failure(kFull);
}

Status TarWriter::add(const std::string& name, std::string_view contents) {
    const auto size = static_cast<int64_t>(contents.size());
    if (Status status = begin(name, size); !status.ok()) return status;
    file_.write(contents.data(), size);
    return fill(size);
}

Status TarWriter::addFile(const std::string& name, const std::string& path, const TarStep& step) {
    std::ifstream from(path, std::ios::binary);
    if (!from) return Status::failure("\"" + files::nameOf(path) + "\" cannot be read");
    const int64_t size = files::sizeOf(path);
    if (Status status = begin(name, size); !status.ok()) return status;
    std::vector<char> piece(kPiece);
    for (int64_t left = size; left > 0;) {
        const int64_t length = std::min<int64_t>(left, static_cast<int64_t>(piece.size()));
        if (!from.read(piece.data(), length)) return Status::failure("\"" + files::nameOf(path) + "\" cannot be read to its end");
        file_.write(piece.data(), length);
        if (!file_) return Status::failure(kFull);
        left -= length;
        if (!step(length)) return Status::cancelled();
    }
    return fill(size);
}

Status TarWriter::finish() {
    const std::array<char, kBlock * 2> end{};
    file_.write(end.data(), end.size());
    file_.close();
    return file_ ? Status::success() : Status::failure(kFull);
}

TarReader::TarReader(const std::string& path) : file_(path, std::ios::binary), length_(files::sizeOf(path)) {}

std::optional<TarReader::Entry> TarReader::next() {
    if (failed_) return std::nullopt;
    Header header{};
    file_.clear();
    file_.seekg(after_);
    failed_ = true;  // until everything was looked at
    if (!file_.read(reinterpret_cast<char*>(header.data()), kBlock)) return std::nullopt;
    if (std::all_of(header.begin(), header.end(), [](unsigned char c) { return c == 0; })) {
        failed_ = false;
        after_ = length_;  // nothing comes behind the end
        return std::nullopt;
    }
    const int64_t size = numberAt(header, kSize, kSizeLength);
    if (numberAt(header, kSum, kSumLength) != sumOf(header) || size < 0) return std::nullopt;
    at_ = after_ + kBlock;
    if (size > length_ - at_) return std::nullopt;
    size_ = size;
    after_ = at_ + whole(size);
    failed_ = false;
    const auto end = std::find(header.begin(), header.begin() + TarWriter::kLongestName, 0);
    return Entry{std::string(header.begin(), end), size, header[kKind] == '0' || header[kKind] == 0};
}

std::optional<std::string> TarReader::read(int64_t most) {
    if (size_ > most) return std::nullopt;
    std::string contents(static_cast<size_t>(size_), '\0');
    file_.clear();
    file_.seekg(at_);
    if (!file_.read(contents.data(), size_)) return std::nullopt;
    return contents;
}

Status TarReader::extract(const std::string& path, const TarStep& step) {
    std::ofstream to(path, std::ios::binary | std::ios::trunc);
    file_.clear();
    file_.seekg(at_);
    std::vector<char> piece(kPiece);
    for (int64_t left = size_; left > 0;) {
        const int64_t length = std::min<int64_t>(left, static_cast<int64_t>(piece.size()));
        if (!file_.read(piece.data(), length)) return Status::failure("The file is damaged");
        to.write(piece.data(), length);
        left -= length;
        if (!to) return Status::failure(kFull);
        if (!step(length)) return Status::cancelled();
    }
    to.close();
    return to ? Status::success() : Status::failure(kFull);
}

}  // namespace kortavo
