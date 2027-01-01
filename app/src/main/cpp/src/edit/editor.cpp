#include "edit/editor.h"

#include <algorithm>
#include <utility>

namespace kortavo::edit {
namespace {

constexpr size_t kMostSteps = 200, kFewestSteps = 20;
constexpr size_t kMostClips = 30'000;  // in all steps together, some 4 KB each: when every step changes them all there are fewer
constexpr char kDrag[] = "\1drag";  // no label looks like this

}  // namespace

Status Editor::change(const Change& change) {
    release();
    return apply(project_, change, false);
}

Status Editor::drag(const Change& change) {
    if (open_ != kDrag) {
        release();
        base_ = project_;
        remember(project_);  // release() takes it back when nothing changed
        open_ = kDrag;
    }
    return apply(*base_, change, true);
}

void Editor::release() {
    if (open_ == kDrag) {
        if (*base_ == project_) undo_.pop_back();
        else redo_.clear();
        base_.reset();
    }
    open_.clear();
}

Status Editor::adjust(const std::string& what, const Change& change) {
    const bool sameStep = open_ == what;
    if (!sameStep) release();
    const uint64_t before = revision_;
    Status status = apply(project_, change, sameStep);
    if (revision_ != before) open_ = what;
    return status;
}

Status Editor::apply(const timeline::Project& base, const Change& change, bool sameStep) {
    timeline::Project next = base;
    if (Status status = change(next); !status.ok()) return status;
    if (next == project_) return Status::success();
    if (!sameStep) {
        remember(std::move(project_));
        redo_.clear();
    }
    project_ = std::move(next);
    revision_++;
    return Status::success();
}

void Editor::remember(timeline::Project project) {
    undo_.emplace_back(std::move(project), undo_.empty() ? nullptr : &undo_.back());
    size_t clips = 0, steps = 0;
    const auto tooMuch = std::find_if(undo_.rbegin(), undo_.rend(), [&](const Snapshot& step) {
        clips += step.ownClips();
        return ++steps > kMostSteps || (steps > kFewestSteps && clips > kMostClips);
    });
    undo_.erase(undo_.begin(), tooMuch.base());
}

void Editor::undo() { step(undo_, redo_); }
void Editor::redo() { step(redo_, undo_); }

void Editor::step(std::vector<Snapshot>& from, std::vector<Snapshot>& to) {
    release();
    if (from.empty()) return;
    timeline::Project next = from.back().project();
    // Ids never come back: a new clip must not get the one of a clip that a redo would bring again.
    const uint32_t nextId = std::max(project_.nextId, next.nextId);
    to.emplace_back(std::exchange(project_, std::move(next)), &from.back());
    from.pop_back();
    project_.nextId = nextId;
    revision_++;
}

}  // namespace kortavo::edit
