// Files in one file, one after the other: the tar format, which any computer opens too.
#pragma once

#include <cstdint>
#include <fstream>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "base/status.h"

namespace kortavo {

// Gets the bytes of a piece that is done; false stops the work.
using TarStep = std::function<bool(int64_t bytes)>;

class TarWriter {
public:
    static constexpr size_t kLongestName = 100;

    explicit TarWriter(const std::string& path) : file_(path, std::ios::binary | std::ios::trunc) {}

    Status add(const std::string& name, std::string_view contents);
    Status addFile(const std::string& name, const std::string& path, const TarStep& step);
    // Without it the file counts as cut off.
    Status finish();

private:
    Status begin(const std::string& name, int64_t size);
    Status fill(int64_t size);

    std::ofstream file_;
};

// Trusts nothing: what makes no sense ends the reading with a failure. Names are only told; where a file goes, and whether,
// is the caller's to say.
class TarReader {
public:
    struct Entry {
        std::string name;
        int64_t size = 0;
        bool isFile = true;  // or a folder, a link
    };

    explicit TarReader(const std::string& path);

    // The next one; nothing at the end. After a mistake too, and then failed() says so.
    std::optional<Entry> next();
    bool failed() const { return failed_; }
    // The one that next() told last.
    std::optional<std::string> read(int64_t most);
    Status extract(const std::string& path, const TarStep& step);

private:
    std::ifstream file_;
    int64_t length_ = 0, at_ = 0, after_ = 0;  // of the file, of the contents told last, and of the header behind them
    int64_t size_ = 0;
    bool failed_ = false;
};

}  // namespace kortavo
