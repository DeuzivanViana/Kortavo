#pragma once

#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>

#include "base/progress.h"
#include "base/status.h"
#include "studio/phone.h"

namespace kortavo::studio {

// Tells outside of the program how far long work is, from its beginning to the end of this object. On a thread of its own:
// out of sight the screen stands still, and the work has better things to do.
class WorkNotice {
public:
    // `progress` must outlive it.
    WorkNotice(Phone& phone, const Progress& progress, std::string title);
    ~WorkNotice();

    // What stays to be read when it is over. Without a word, such as after a cancel, nothing does.
    void end(std::string title, std::string text);

private:
    void tell();

    Phone& phone_;
    const Progress& progress_;
    const std::string title_;
    std::string endTitle_, endText_;
    std::mutex mutex_;
    std::condition_variable ends_;
    bool over_ = false;
    std::thread thread_;  // last: it uses the others
};

}  // namespace kortavo::studio
