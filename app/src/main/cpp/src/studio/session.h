#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include "edit/editor.h"
#include "edit/groups.h"
#include "engine/asset_previews.h"
#include "engine/player.h"
#include "studio/saver.h"
#include "studio/stage.h"
#include "studio/tools.h"

namespace kortavo::studio {

// A project while it is open: what is edited, where the playhead is, what is selected, and saving on its own. It knows
// nothing of the screen.
class Session {
public:
    Session(Tools& tools, std::string id, timeline::Project project);
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    Tools& tools() { return tools_; }
    const std::string& id() const { return id_; }
    // What is being edited: all of it, or what is in the group that was entered, as a project of its own.
    const timeline::Project& project() const { return inside_ ? *inside_ : editor_.project(); }
    const timeline::Project& whole() const { return editor_.project(); }
    // Grows with every change, and with every way into a group and out of it.
    uint64_t revision() const { return editor_.revision() + visits_; }
    Stage& stage() { return stage_; }
    engine::AssetPreviews& previews() { return previews_; }

    // For answers that may come when the session is over: expired then.
    std::weak_ptr<const void> life() const { return life_; }

    // ---------------------------------------------------------------- time
    Micros playhead() const { return playhead_; }
    void seek(Micros time);
    // Shows another moment without going there, such as the edge being trimmed; nothing ends it.
    void lookAt(std::optional<Micros> time) { look_ = time; }
    Micros shownTime() const { return look_.value_or(playhead_); }
    bool playing() const { return starts_ || player_.playing(); }
    void play();
    void pause();
    engine::Player::Health soundHealth() const { return player_.health(); }
    // While somebody works here, work that can wait does.
    void setQuiet(bool quiet);

    // ---------------------------------------------------------------- the clip being worked on
    timeline::ClipId selection() const { return selection_; }
    void select(timeline::ClipId clip) { selection_ = clip; }
    const timeline::Clip* selected() const { return project().clip(selection_); }
    // The playhead from the start of the clip, inside of it.
    Micros localTime(const timeline::Clip& clip) const;

    // Asked before a finger moves, cuts short or deletes a clip. When it is locked, the user is told.
    bool mayMove(timeline::ClipId clip);

    // Several clips that are being chosen, to do something with all of them.
    bool choosing() const { return choosing_; }
    const std::vector<timeline::ClipId>& chosen() const { return chosen_; }
    void startChoosing(std::vector<timeline::ClipId> first);
    void stopChoosing();
    void toggleChosen(timeline::ClipId clip);
    bool isChosen(timeline::ClipId clip) const;

    // ---------------------------------------------------------------- groups
    void enterGroup(timeline::ClipId group);
    void leaveGroup();
    bool inGroup() const { return !path_.empty(); }
    // Those that were entered, the outermost first.
    std::vector<const timeline::Clip*> groups() const;
    // Whether the preview shows the whole movie while a group is edited, or only what is in it.
    bool showsWhole() const { return showsWhole_ && inGroup(); }
    void showWhole(bool on) { showsWhole_ = on; }
    // The playhead in the whole project.
    Micros wholeTime(Micros inside) const;

    // ---------------------------------------------------------------- editing
    // A change that ends at once. What went wrong is told to the user.
    bool change(const edit::Editor::Change& change);
    bool change(const std::function<void(timeline::Project&)>& change);
    // While `work` runs, all its changes belong to one step to undo, which goes on until release().
    void inOneStep(const std::string& what, const std::function<void()>& work);
    // Something of the selected clip that a slider moves: many calls, one step to undo.
    void tweak(const std::string& what, const std::function<void(timeline::Clip&, Micros local)>& change);
    void tweakProject(const std::string& what, const std::function<void(timeline::Project&)>& change);
    // A change that follows a finger and starts from the same project each time.
    void drag(const edit::Editor::Change& change);
    void release();
    void undo();
    void redo();
    bool canUndo() const { return editor_.canUndo(); }
    bool canRedo() const { return editor_.canRedo(); }

    // Effects taken from one clip, for another.
    void copyEffects(std::vector<timeline::EffectUse> effects) { copiedEffects_ = std::move(effects); }
    const std::vector<timeline::EffectUse>& copiedEffects() const { return copiedEffects_; }

    // The whole clip whose look was copied, for any part of it that others can have.
    void copyLook(const timeline::Clip& clip) { copiedLook_ = clip; }
    const std::optional<timeline::Clip>& copiedLook() const { return copiedLook_; }
    // What is done to clips now is done to: those being chosen, or the selected one.
    std::vector<timeline::ClipId> targets() const;

    // ---------------------------------------------------------------- messages and life
    void say(std::string message) { message_ = std::move(message); }
    void say(const Status& status);  // when it failed
    std::string takeMessage() { return std::exchange(message_, {}); }

    // With every frame: moves the playhead along with the sound, and saves after a while without changes.
    void update();
    // Now, and waits until it is done.
    void save();

private:
    using Clock = std::chrono::steady_clock;

    void changed();
    // Runs a change of what is being edited on the whole project.
    Status apply(timeline::Project& whole, const edit::Editor::Change& change) const;
    void look();  // into the group again, after a change
    // Plays as soon as the picture is there. Otherwise the sound would run ahead, and the picture would rush after it.
    void startWhenReady();

    Tools& tools_;
    std::string id_;
    edit::Editor editor_;
    Stage stage_;
    engine::AssetPreviews previews_;
    engine::Player player_;
    Saver saver_;
    Micros playhead_ = 0;
    std::optional<Micros> look_;
    bool starts_ = false;             // play() was called, and the picture is not there yet
    Clock::time_point startsAt_;      // then it plays without
    timeline::ClipId selection_ = timeline::ClipId::None;
    bool choosing_ = false;
    std::vector<timeline::ClipId> chosen_;
    edit::GroupPath path_;                    // the groups that were entered
    std::optional<timeline::Project> inside_;  // what is in the last of them
    uint64_t visits_ = 0;
    bool showsWhole_ = false;
    std::string message_;
    std::string step_;  // of inOneStep()
    std::vector<timeline::EffectUse> copiedEffects_;
    std::optional<timeline::Clip> copiedLook_;
    // Puts it on its way to the disk, when there is something new.
    void saveChanges();
    void takeProblem();
    std::optional<uint64_t> savedRevision_;  // none: the last time did not work
    uint64_t seenRevision_ = 0;
    Clock::time_point saveAt_;  // when there is something to save
    std::shared_ptr<const int> life_ = std::make_shared<const int>(0);
};

}  // namespace kortavo::studio
