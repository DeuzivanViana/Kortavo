#include "media/matte_file.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace kortavo::media {
namespace {

// The file: a head, the mattes, then for each of them its time and its place, and at the end where those begin.
struct Head {
    char magic[4] = {'K', 'M', 'A', '1'};
    int32_t width = 0, height = 0, unused = 0;
};
struct Tail {
    int64_t place = 0, count = 0;
};
static_assert(sizeof(Head) == 16 && sizeof(Tail) == 16);

constexpr int kLargestSide = 4096;
constexpr int64_t kMostMattes = 10'000'000;
constexpr size_t kMostOpen = 4;
constexpr Micros kTolerance = 2'000;  // times of pictures are rounded in files

// A piece begins with two bytes: what it is, and how many pixels it has.
enum Piece : unsigned { Empty = 0, Full = 1, Written = 2 };
constexpr unsigned kLongestPiece = (1 << 14) - 1;
constexpr uint8_t kAlmostEmpty = 3, kAlmostFull = 252;  // nobody sees the difference, and it takes far less room

Piece pieceOf(uint8_t alpha) { return alpha <= kAlmostEmpty ? Empty : alpha >= kAlmostFull ? Full : Written; }

std::vector<uint8_t> packed(const std::vector<uint8_t>& alpha) {
    std::vector<uint8_t> bytes;
    for (size_t i = 0; i < alpha.size();) {
        const Piece piece = pieceOf(alpha[i]);
        size_t end = i + 1;
        while (end < alpha.size() && end - i < kLongestPiece && pieceOf(alpha[end]) == piece) end++;
        const auto head = static_cast<unsigned>(piece << 14 | (end - i));
        bytes.push_back(static_cast<uint8_t>(head & 0xff));
        bytes.push_back(static_cast<uint8_t>(head >> 8));
        if (piece == Written) bytes.insert(bytes.end(), alpha.begin() + static_cast<ptrdiff_t>(i), alpha.begin() + static_cast<ptrdiff_t>(end));
        i = end;
    }
    return bytes;
}

// False when it does not fill `alpha` exactly: the file may come from anybody.
bool unpack(const std::vector<uint8_t>& bytes, std::vector<uint8_t>& alpha) {
    size_t at = 0, filled = 0;
    while (at + 2 <= bytes.size()) {
        const unsigned head = bytes[at] | static_cast<unsigned>(bytes[at + 1]) << 8;
        const size_t length = head & kLongestPiece;
        at += 2;
        if (length == 0 || length > alpha.size() - filled) return false;
        const auto to = alpha.begin() + static_cast<ptrdiff_t>(filled);
        if (head >> 14 == Written) {
            if (length > bytes.size() - at) return false;
            std::copy_n(bytes.begin() + static_cast<ptrdiff_t>(at), length, to);
            at += length;
        } else {
            std::fill_n(to, length, head >> 14 == Full ? uint8_t{255} : uint8_t{0});
        }
        filled += length;
    }
    return at == bytes.size() && filled == alpha.size();
}

bool readAt(std::FILE* file, int64_t place, void* to, size_t bytes) { return fseeko(file, static_cast<off_t>(place), SEEK_SET) == 0 && std::fread(to, 1, bytes, file) == bytes; }

}  // namespace

// ---------------------------------------------------------------- MatteWriter

MatteWriter::MatteWriter(const std::string& path, int width, int height) : file_(std::fopen(path.c_str(), "wb")) {
    Head head;
    head.width = width;
    head.height = height;
    write(&head, sizeof head);
}

MatteWriter::~MatteWriter() {
    if (file_ != nullptr) std::fclose(file_);
}

void MatteWriter::write(const void* from, size_t bytes) {
    failed_ = failed_ || file_ == nullptr || std::fwrite(from, 1, bytes, file_) != bytes;
    place_ += static_cast<int64_t>(bytes);
}

void MatteWriter::add(Micros time, const std::vector<uint8_t>& alpha) {
    entries_.push_back({time, place_});
    const std::vector<uint8_t> bytes = packed(alpha);
    write(bytes.data(), bytes.size());
}

Status MatteWriter::finish() {
    const Tail tail{place_, static_cast<int64_t>(entries_.size())};
    write(entries_.data(), entries_.size() * sizeof(Entry));
    write(&tail, sizeof tail);
    if (file_ != nullptr) failed_ |= std::fclose(std::exchange(file_, nullptr)) != 0;
    return failed_ ? Status::failure("The storage is full") : Status::success();
}

// ---------------------------------------------------------------- MatteReader

MatteReader::MatteReader(const std::string& path) : file_(std::fopen(path.c_str(), "rb")) {
    Head head;
    Tail tail;
    if (file_ == nullptr || !readAt(file_, 0, &head, sizeof head) || std::memcmp(head.magic, Head{}.magic, sizeof head.magic) != 0) return;
    if (head.width < 1 || head.height < 1 || head.width > kLargestSide || head.height > kLargestSide) return;
    if (fseeko(file_, 0, SEEK_END) != 0) return;
    const int64_t tailPlace = static_cast<int64_t>(ftello(file_)) - static_cast<int64_t>(sizeof tail);
    if (tailPlace < 0 || !readAt(file_, tailPlace, &tail, sizeof tail)) return;
    if (tail.count < 1 || tail.count > kMostMattes || tail.place != tailPlace - tail.count * static_cast<int64_t>(sizeof(Entry))) return;
    std::vector<Entry> entries(static_cast<size_t>(tail.count));
    if (!readAt(file_, tail.place, entries.data(), entries.size() * sizeof(Entry))) return;
    int64_t before = sizeof head;
    for (size_t i = 0; i < entries.size(); i++) {
        if (entries[i].place < before || entries[i].place > tail.place || (i > 0 && entries[i].time <= entries[i - 1].time)) return;
        before = entries[i].place;
    }
    width_ = head.width;
    height_ = head.height;
    end_ = tail.place;
    entries_ = std::move(entries);
}

MatteReader::~MatteReader() {
    if (file_ != nullptr) std::fclose(file_);
}

MattePtr MatteReader::at(Micros time) {
    if (entries_.empty()) return nullptr;
    auto found = std::upper_bound(entries_.begin(), entries_.end(), time + kTolerance, [](Micros wanted, const Entry& entry) { return wanted < entry.time; });
    if (found != entries_.begin()) --found;
    const auto index = static_cast<size_t>(found - entries_.begin());
    if (!matte_ || index != last_) {
        matte_ = read(index);
        last_ = index;
    }
    return matte_;
}

MattePtr MatteReader::read(size_t index) {
    const int64_t place = entries_[index].place, end = index + 1 < entries_.size() ? entries_[index + 1].place : end_;
    auto matte = std::make_shared<Matte>();
    matte->width = width_;
    matte->height = height_;
    matte->alpha.resize(static_cast<size_t>(width_) * static_cast<size_t>(height_));
    // No matte is longer than one with a piece for every pixel.
    if (end - place > static_cast<int64_t>(matte->alpha.size() * 3)) return nullptr;
    std::vector<uint8_t> bytes(static_cast<size_t>(end - place));
    return readAt(file_, place, bytes.data(), bytes.size()) && unpack(bytes, matte->alpha) ? matte : nullptr;
}

// ---------------------------------------------------------------- MatteShelf

MattePtr MatteShelf::find(const std::string& path, Micros time) {
    auto found = std::find_if(open_.begin(), open_.end(), [&path](const Open& open) { return open.path == path; });
    if (found == open_.end()) {
        open_.push_front({path, std::make_unique<MatteReader>(path)});
        if (open_.size() > kMostOpen) open_.pop_back();
    } else {
        open_.splice(open_.begin(), open_, found);
    }
    return open_.front().reader->at(time);
}

}  // namespace kortavo::media
