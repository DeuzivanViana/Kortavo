#pragma once

#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "ui/gestures.h"
#include "ui/screen.h"

namespace kortavo::ui {

class EditorScreen;

// The program as the window sees it: events go in, pictures come out. Shows one screen, and dialogs, progress and
// messages over it.
class App final : public Host {
public:
    explicit App(studio::Tools tools);
    ~App() override;

    // ---------------------------------------------------------------- from the window
    void resize(const Viewport& view);
    void onPointer(PointerAction action, Point at, uint64_t now, Pointer pointer = Pointer::Mouse) { gestures_.onPointer(action, at, now, pointer); }
    void onPinch(const Pinch& pinch) { gestures_.onPinch(pinch); }
    void onPinchEnd() { gestures_.onPinchEnd(); }
    void onWheel(const Wheel& wheel, Point at);
    // Where the pointer of a mouse is; nothing when it left the window.
    void onHover(std::optional<Point> at) { view_.pointer = at; }
    // The other button of a mouse.
    void onMenu(Point at);
    // Whether the key is held with which a click takes one more.
    void onAdding(bool held) { view_.addsToChoice = held; }
    void onDrop(std::vector<studio::PickedFile> files);
    // A letter or a sign that may be a shortcut: ui/shortcuts.h. True when it was one.
    bool onLetter(char letter, bool control, bool shift);
    void onKey(Key key);
    void onText(std::string_view text);
    void onPause();
    void onReturn() { gallery_.refresh(); }
    void onGraphicsLost();
    void onLowMemory();

    void update(uint64_t now);
    void draw(Canvas& canvas, uint64_t now);
    // In how many seconds a frame is due even when no event comes.
    float nextFrame() const { return gestures_.isWaiting() ? std::min(nextFrame_, 0.03f) : nextFrame_; }
    bool limitsFrames() const { return tools_.preferences.get().sixtyFrames; }
    bool isRunning() const { return running_; }
    bool wantsKeyboard() const;
    // Whether the user touched what is typed in since the last call.
    bool takeKeyboardRequest() { return std::exchange(asksKeyboard_, false); }

    // ---------------------------------------------------------------- Host
    void openProject(const std::string& id) override;
    void openFromTemplate(const std::string& id) override;
    void goHome() override;
    void ask(Dialog dialog) override;
    void say(std::string message) override;
    studio::Tools& tools() override { return tools_; }
    studio::Worker& worker() override { return worker_; }
    void showWork(std::unique_ptr<JobView> view) override {
        jobView_ = std::move(view);
        viewed_ = worker_.number();
    }
    studio::Worker& background() override { return background_; }
    engine::Samples& samples() override { return samples_; }
    studio::GalleryShelf& gallery() override { return gallery_; }
    bool isTouched() const override { return gestures_.isActive(); }

private:
    void show(std::unique_ptr<Screen> screen);
    void closeDialog();
    // Null when it cannot be read; then that is said.
    EditorScreen* openEditor(const std::string& id);
    void takeHandedOver();
    void updateSystemBars();
    void drawProgress(Painter& p, const Rect& safe);
    void drawMessage(Painter& p, const Rect& safe);
    void drawHint(Painter& p);

    studio::Tools tools_;
    engine::Samples samples_;
    studio::GalleryShelf gallery_;
    TouchMap touch_;
    Gestures gestures_{touch_};
    Viewport view_;
    std::unique_ptr<Screen> screen_;
    std::unique_ptr<Dialog> dialog_;
    // Closed, but a finger that is still down may point at them.
    std::vector<std::unique_ptr<Screen>> oldScreens_;
    std::vector<std::unique_ptr<Dialog>> oldDialogs_;
    std::unique_ptr<JobView> jobView_;  // null: the one for all jobs is made when it is drawn
    int viewed_ = 0;                    // the job it is for
    std::vector<studio::PickedFile> handedOver_;  // wait for a project of their own
    std::string message_, hint_;
    uint64_t hintSince_ = 0;
    uint64_t memoryAt_ = 0;  // when it is looked at again
    uint64_t messageUntil_ = 0, now_ = 0, lastDraw_ = 0;
    float nextFrame_ = 0;
    std::optional<std::pair<bool, Color>> bars_;  // as the phone was asked for them
    bool running_ = true, asksKeyboard_ = false;
    studio::Worker background_, worker_;  // last: their jobs end before what they use
};

}  // namespace kortavo::ui
