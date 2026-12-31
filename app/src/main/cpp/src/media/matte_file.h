#pragma once

#include <cstdint>
#include <cstdio>
#include <list>
#include <memory>
#include <string>
#include <vector>

#include "base/status.h"
#include "base/time.h"

namespace kortavo::media {

// How much of each pixel of a picture stays: 255 all of it. Much smaller than the picture.
struct Matte {
    int width = 0, height = 0;
    std::vector<uint8_t> alpha;
};
using MattePtr = std::shared_ptr<const Matte>;

// The mattes of a video in one file, each with the time of its picture. Most of a matte is either all there or not at all,
// so runs of the same are written as their length, and any of them can be read by itself.
class MatteWriter {
public:
    MatteWriter(const std::string& path, int width, int height);
    ~MatteWriter();
    MatteWriter(const MatteWriter&) = delete;
    MatteWriter& operator=(const MatteWriter&) = delete;

    // Times must rise.
    void add(Micros time, const std::vector<uint8_t>& alpha);
    // The file is complete only after it.
    Status finish();

private:
    void write(const void* from, size_t bytes);

    struct Entry {
        int64_t time, place;
    };
    std::FILE* file_;
    int64_t place_ = 0;
    std::vector<Entry> entries_;
    bool failed_ = false;
};

class MatteReader {
public:
    explicit MatteReader(const std::string& path);
    ~MatteReader();
    MatteReader(const MatteReader&) = delete;
    MatteReader& operator=(const MatteReader&) = delete;

    // False when there is no such file, or it is damaged.
    bool isOpen() const { return !entries_.empty(); }
    // That of the picture that is shown at `time`, as a video shows one until the next comes: the same object as long as it is
    // the same one. Null when it cannot be read.
    MattePtr at(Micros time);

private:
    struct Entry {
        int64_t time, place;
    };
    MattePtr read(size_t index);

    std::FILE* file_;
    int width_ = 0, height_ = 0;
    int64_t end_ = 0;  // of the mattes
    std::vector<Entry> entries_;
    size_t last_ = 0;
    MattePtr matte_;
};

// The files that were asked for last, open.
class MatteShelf {
public:
    MattePtr find(const std::string& path, Micros time);

private:
    struct Open {
        std::string path;
        std::unique_ptr<MatteReader> reader;
    };
    std::list<Open> open_;  // the last used first
};

}  // namespace kortavo::media
