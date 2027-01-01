#include "studio/session.h"

#include <algorithm>
#include <utility>

#include "edit/operations.h"
#include "render/catalog.h"

namespace kortavo::studio {
namespace {

constexpr auto kWaitForPicture = std::chrono::milliseconds(1500);
constexpr auto kSaveAfter = std::chrono::milliseconds(1200);
constexpr auto kSaveAgain = std::chrono::seconds(10);  // when it did not work: there may be room by then

// Projects of earlier versions do not have all that effects can be set to. And a file nobody uses is deleted now: what was
// known about it must not be taken for another that gets its name.
timeline::Project prepared(timeline::Project project) {
    timeline::removeUnusedAssets(project);
    timeline::forEachClip(project.tracks, [](timeline::Clip& clip) {
        for (timeline::EffectUse& use : clip.look.effects) render::setStarts(use);
    });
    return project;
}

}  // namespace

Session::Session(Tools& tools, std::string id, timeline::Project project)
    : tools_(tools), id_(std::move(id)), editor_(prepared(std::move(project))), stage_(tools, tools.store.previewFolder(id_)), previews_(tools.library, tools.graphics, tools.store.previewFolder(id_), tools.wake),
      player_(tools.library, tools.output), saver_(tools.store, id_), savedRevision_(editor_.revision()) {
    tools_.store.removeUnusedMedia(id_, editor_.project());
    changed();
}

Session::~Session() {
    pause();
    save();
}

// ---------------------------------------------------------------- time

void Session::seek(Micros time) {
    const Micros to = std::clamp<Micros>(time, 0, project().duration());
    if (to == playhead_) return;
    pause();
    playhead_ = to;
}

void Session::play() {
    if (project().duration() == 0) return;
    look_.reset();
    if (playhead_ >= project().duration() - kSecond / 30) playhead_ = 0;
    if (playing()) return;
    starts_ = true;
    startsAt_ = Clock::now() + kWaitForPicture;
    previews_.allow(engine::AssetPreviews::Work::None);
    player_.prepare(playhead_);
    tools_.phone.keepAwake(true);
    startWhenReady();
}

void Session::startWhenReady() {
    const bool isReady = showsWhole() ? stage_.isReady(whole(), wholeTime(playhead_)) : stage_.isReady(project(), playhead_);
    if ((!isReady || !player_.isReady()) && Clock::now() < startsAt_) return;
    starts_ = false;
    stage_.setPlaying(true);
    player_.play(playhead_);
}

void Session::setQuiet(bool quiet) {
    stage_.setQuiet(quiet);
    using Work = engine::AssetPreviews::Work;
    previews_.allow(playing() ? Work::None : quiet ? Work::All : Work::Rough);
}

void Session::pause() {
    if (!playing()) return;
    tools_.phone.keepAwake(false);
    previews_.allow(engine::AssetPreviews::Work::Rough);
    player_.pause();
    if (std::exchange(starts_, false)) return;
    stage_.setPlaying(false);
    playhead_ = std::clamp<Micros>(player_.position(), 0, project().duration());
}

Micros Session::localTime(const timeline::Clip& clip) const { return std::clamp<Micros>(playhead_ - clip.start, 0, clip.duration); }

// ---------------------------------------------------------------- editing

void Session::changed() {
    if (editor_.revision() == seenRevision_) return;
    seenRevision_ = editor_.revision();
    saveAt_ = Clock::now() + kSaveAfter;
    look();
}

void Session::look() {
    // An undo may have taken the group away.
    while (!path_.empty()) {
        if (inside_ = edit::openGroup(whole(), path_); inside_) break;
        path_.pop_back();
    }
    if (path_.empty()) inside_.reset();
    player_.setProject(std::make_shared<timeline::Project>(project()));
    if (project().clip(selection_) == nullptr) selection_ = timeline::ClipId::None;
    std::erase_if(chosen_, [this](timeline::ClipId id) { return project().clip(id) == nullptr; });
    if (!player_.playing()) playhead_ = std::min(playhead_, project().duration());
}

// ---------------------------------------------------------------- several clips, and groups

void Session::startChoosing(std::vector<timeline::ClipId> first) {
    pause();
    choosing_ = true;
    chosen_ = std::move(first);
    selection_ = timeline::ClipId::None;
}

void Session::stopChoosing() {
    choosing_ = false;
    chosen_.clear();
}

bool Session::isChosen(timeline::ClipId clip) const { return std::find(chosen_.begin(), chosen_.end(), clip) != chosen_.end(); }

std::vector<timeline::ClipId> Session::targets() const {
    if (choosing_) return chosen_;
    return selected() == nullptr ? std::vector<timeline::ClipId>{} : std::vector{selection_};
}

bool Session::mayMove(timeline::ClipId clip) {
    if (!project().isLocked(clip)) return true;
    tools_.tick();
    say(std::string("This layer is locked. Tap Unlock to change its place"));
    return false;
}

void Session::toggleChosen(timeline::ClipId clip) {
    if (std::erase(chosen_, clip) == 0) chosen_.push_back(clip);
}

void Session::enterGroup(timeline::ClipId group) {
    const timeline::Clip* clip = project().clip(group);
    if (clip == nullptr || clip->as<timeline::GroupContent>() == nullptr) return;
    release();
    pause();
    stopChoosing();
    look_.reset();
    const Micros time = edit::timeInside(*clip, std::clamp<Micros>(playhead_, clip->start, clip->end() - 1));
    path_.push_back(group);
    selection_ = timeline::ClipId::None;
    playhead_ = time;
    visits_ += 1'000'000'000;  // never a number that was there before
    look();
}

void Session::leaveGroup() {
    if (path_.empty()) return;
    release();
    pause();
    stopChoosing();
    look_.reset();
    const timeline::ClipId group = path_.back();
    const bool isEmpty = project().duration() == 0;
    const Micros time = playhead_;
    path_.pop_back();
    visits_ += 1'000'000'000;
    look();
    if (const timeline::Clip* clip = project().clip(group)) playhead_ = std::clamp<Micros>(edit::timeOutside(*clip, time), 0, project().duration());
    selection_ = group;
    if (isEmpty) change([group](timeline::Project& project) { edit::remove(project, group); });
}

std::vector<const timeline::Clip*> Session::groups() const {
    std::vector<const timeline::Clip*> groups;
    const std::vector<timeline::Track>* tracks = &whole().tracks;
    for (const timeline::ClipId id : path_) {
        const size_t before = groups.size();
        for (const timeline::Track& track : *tracks) {
            for (const timeline::Clip& clip : track.clips) {
                if (clip.id == id) groups.push_back(&clip);
            }
        }
        if (groups.size() == before) break;
        tracks = &groups.back()->as<timeline::GroupContent>()->tracks;
    }
    return groups;
}

Micros Session::wholeTime(Micros inside) const {
    const std::vector<const timeline::Clip*> way = groups();
    for (auto group = way.rbegin(); group != way.rend(); ++group) inside = std::clamp<Micros>(edit::timeOutside(**group, inside), (*group)->start, (*group)->end() - 1);
    return std::max<Micros>(inside, 0);
}

Status Session::apply(timeline::Project& whole, const edit::Editor::Change& change) const {
    if (path_.empty()) return change(whole);
    std::optional<timeline::Project> inside = edit::openGroup(whole, path_);
    if (!inside) return Status::failure("This group is gone");
    if (Status status = change(*inside); !status.ok()) return status;
    edit::closeGroup(whole, path_, std::move(*inside));
    return Status::success();
}

bool Session::change(const edit::Editor::Change& change) {
    const edit::Editor::Change whole = [&](timeline::Project& project) { return apply(project, change); };
    const Status status = step_.empty() ? editor_.change(whole) : editor_.adjust(step_, whole);
    changed();
    say(status);
    return status.ok();
}

bool Session::change(const std::function<void(timeline::Project&)>& change) {
    return this->change(edit::Editor::Change([&](timeline::Project& project) {
        change(project);
        return Status::success();
    }));
}

void Session::inOneStep(const std::string& what, const std::function<void()>& work) {
    step_ = what;
    work();
    step_.clear();
}

void Session::tweak(const std::string& what, const std::function<void(timeline::Clip&, Micros)>& change) {
    tweakProject(what, [&](timeline::Project& project) {
        if (timeline::Clip* clip = project.clip(selection_)) change(*clip, localTime(*clip));
    });
}

void Session::tweakProject(const std::string& what, const std::function<void(timeline::Project&)>& change) {
    const Status status = editor_.adjust(what + ' ' + std::to_string(static_cast<uint32_t>(selection_)), [&](timeline::Project& project) {
        return apply(project, [&](timeline::Project& inside) {
            change(inside);
            return Status::success();
        });
    });
    changed();
    say(status);
}

void Session::drag(const edit::Editor::Change& change) {
    // A place where a clip cannot go is no news to a finger that is still moving.
    if (const Status status = editor_.drag([&](timeline::Project& project) { return apply(project, change); }); status.ok()) changed();
}

void Session::release() {
    editor_.release();
    changed();
}

void Session::undo() {
    pause();
    editor_.undo();
    changed();
}

void Session::redo() {
    pause();
    editor_.redo();
    changed();
}

// ---------------------------------------------------------------- messages and life

void Session::say(const Status& status) {
    if (!status.ok() && !status.wasCancelled()) message_ = status.message();
}

void Session::update() {
    if (starts_) {
        startWhenReady();
    } else if (player_.playing()) {
        playhead_ = std::max<Micros>(player_.position(), 0);
        if (playhead_ >= project().duration()) pause();
    }
    if (Clock::now() > saveAt_) saveChanges();
    takeProblem();
}

void Session::save() {
    saveChanges();
    saver_.finish();
    takeProblem();
}

void Session::saveChanges() {
    if (savedRevision_ == editor_.revision()) return;
    savedRevision_ = editor_.revision();
    saver_.save(whole());
}

void Session::takeProblem() {
    const Status problem = saver_.takeProblem();
    if (problem.ok()) return;
    say(problem);
    savedRevision_.reset();
    saveAt_ = Clock::now() + kSaveAgain;
}

}  // namespace kortavo::studio
