#include "studio/work_notice.h"

#include <chrono>
#include <cmath>

namespace kortavo::studio {
namespace {

constexpr std::chrono::seconds kEvery{1};  // Android drops what comes much faster

}  // namespace

WorkNotice::WorkNotice(Phone& phone, const Progress& progress, std::string title) : phone_(phone), progress_(progress), title_(std::move(title)), thread_([this] { tell(); }) {}

WorkNotice::~WorkNotice() {
    {
        const std::lock_guard lock(mutex_);
        over_ = true;
    }
    ends_.notify_all();
    thread_.join();
    phone_.endWork(endTitle_, endText_);
}

void WorkNotice::end(std::string title, std::string text) {
    endTitle_ = std::move(title);
    endText_ = std::move(text);
}

void WorkNotice::tell() {
    int told = -1;
    std::unique_lock lock(mutex_);
    while (!over_) {
        const int percent = static_cast<int>(std::floor(progress_.fraction() * 100));
        if (percent != told) phone_.showWork(title_, told = percent);
        ends_.wait_for(lock, kEvery, [this] { return over_; });
    }
}

}  // namespace kortavo::studio
