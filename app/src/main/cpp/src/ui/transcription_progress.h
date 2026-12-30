#pragma once

#include <memory>
#include <string>
#include <vector>

#include "captions/transcription_watch.h"
#include "ui/facts.h"
#include "ui/job_view.h"

namespace kortavo::ui {

// What is shown while captions are written: the sound and how far it was heard, the text as it comes, and the numbers for
// who wants to know.
class TranscriptionProgress final : public JobView {
public:
    using Watch = captions::TranscriptionWatch;

    // `writesText` is false for a recognizer that only finds when somebody speaks.
    TranscriptionProgress(std::shared_ptr<const Watch> watch, bool writesText) : watch_(std::move(watch)), writesText_(writesText) {}

    float height(const Painter& p) const override;
    void draw(Painter& p, Rect rect) override;

private:
    std::vector<Fact> factsOf(const Watch::State& state, double seconds);
    size_t factRows() const { return writesText_ ? 5 : 2; }

    std::shared_ptr<const Watch> watch_;
    bool writesText_;
    double started_ = -1, passStarted_ = -1;  // seconds
    int pass_ = -1;
};

}  // namespace kortavo::ui
