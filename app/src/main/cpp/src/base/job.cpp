#include "base/job.h"

#include <exception>
#include <utility>

namespace kortavo {

Job::Job(std::string title, Work work, Done done, std::function<void()> wake) : title_(std::move(title)), done_(std::move(done)) {
    thread_ = std::thread([this, work = std::move(work), wake = std::move(wake)] {
        try {
            result_ = work(progress_);
        } catch (const std::exception&) {  // it would end the program, and with it what else is open
            result_ = Status::failure("This needs more memory than there is. Close other apps and try again");
        }
        finished_.store(true, std::memory_order_release);  // publishes result_
        if (wake) wake();
    });
}

Job::~Job() {
    progress_.cancel();
    if (thread_.joinable()) thread_.join();
}

void Job::complete() {
    if (thread_.joinable()) thread_.join();
    if (const Done done = std::exchange(done_, nullptr)) done(result_);
}

}  // namespace kortavo
