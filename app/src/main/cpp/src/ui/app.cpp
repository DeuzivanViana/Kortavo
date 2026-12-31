#include "ui/app.h"

#include <iterator>
#include <utility>

#include "base/memory.h"
#include "studio/new_project.h"
#include "ui/editor_screen.h"
#include "ui/home_screen.h"
#include "ui/job_facts.h"
#include "ui/shortcuts.h"

namespace kortavo::ui {
namespace {

constexpr uint64_t kMessageMs = 3500, kMemoryEvery = 5000, kHintMs = 450;
constexpr float kProgressEvery = 0.08f;

float hintWidth(Painter& p, const std::string& text) { return p.canvas.textWidth(Font::Small, text) + p.u(16); }

}  // namespace

App::App(studio::Tools tools)
    : tools_(std::move(tools)), samples_(tools_.graphics, tools_.wake), gallery_(tools_.phone.gallery(), tools_.wake), background_(tools_.wake), worker_(tools_.wake) {
    screen_ = std::make_unique<HomeScreen>(*this);
}

App::~App() = default;

// ---------------------------------------------------------------- events

void App::resize(const Viewport& view) {
    const std::optional<Point> pointer = view_.pointer;
    view_ = view;
    view_.pointer = view.hasMouse ? pointer : std::nullopt;
    view_.addsToChoice = false;
    gestures_.setUnit(view.unit);
}

void App::onKey(Key key) {
    if (key == Key::Paste) {
        if (wantsKeyboard()) onText(tools_.phone.clipboard());
        return;
    }
    if (worker_.busy()) {
        if (key == Key::Back) worker_.cancel();
        return;
    }
    if (dialog_) {
        if (key == Key::Back) closeDialog();
        else if (!(dialog_->field && dialog_->field->onKey(key)) && key == Key::Enter) acceptDialog(*dialog_, [this] { closeDialog(); });
        return;
    }
    // A computer has other ways to close a window.
    if (!screen_->onKey(key) && key == Key::Back && !view_.hasMouse) running_ = false;
}

bool App::onLetter(char letter, bool control, bool shift) {
    const std::optional<Key> key = shortcutOf(letter, control, shift);
    if (!key || (!control && wantsKeyboard())) return false;  // it is typed
    onKey(*key);
    return true;
}

void App::onWheel(const Wheel& wheel, Point at) {
    gestures_.onWheel(wheel, at);
}

void App::onMenu(Point at) {
    if (gestures_.isActive()) return;
    if (const auto open = touch_.menuAt(at)) open(at);
}

void App::onDrop(std::vector<studio::PickedFile> files) {
    if (files.empty()) return;
    if (worker_.busy() || dialog_ || screen_->isAtWork()) return say("Drop the files again when this is done");
    if (!screen_->takeFiles(files)) std::move(files.begin(), files.end(), std::back_inserter(handedOver_));
}

void App::onText(std::string_view text) {
    if (dialog_ && dialog_->field) dialog_->field->insert(text);
    else if (!dialog_) screen_->onText(text);
}

void App::onPause() {
    gestures_.onPointer(PointerAction::Cancel, {}, now_);  // nobody will tell that the finger is gone
    gestures_.onPinchEnd();
    screen_->onPause();
    gallery_.forgetAll();
    samples_.forgetAll();  // out of sight, a program with little in memory is the last to be ended
}

void App::onLowMemory() {
    samples_.forgetUnseen();
    gallery_.forgetUnseen();
    screen_->onLowMemory();
}

void App::onGraphicsLost() { screen_->onGraphicsLost(); }

bool App::wantsKeyboard() const {
    if (worker_.busy()) return false;
    return dialog_ ? dialog_->field.has_value() : screen_->wantsKeyboard();
}

// ---------------------------------------------------------------- frames

void App::update(uint64_t now) {
    now_ = now;
    gestures_.update(now);
    worker_.update();
    if (!worker_.busy() || viewed_ != worker_.number()) jobView_.reset();
    background_.update();
    screen_->update();
    takeHandedOver();
    // Newer versions of Android say nothing before it is too late.
    if (now >= memoryAt_) {
        memoryAt_ = now + kMemoryEvery;
        if (isMemoryTight()) onLowMemory();
    }
}

void App::draw(Canvas& canvas, uint64_t now) {
    const float elapsed = std::min(static_cast<float>(now - std::exchange(lastDraw_, now)) / 1000.0f, 0.05f);
    touch_.beginFrame();
    Painter p(canvas, touch_, view_, static_cast<double>(now) / 1000.0, elapsed);
    p.say = [this](std::string text) { say(std::move(text)); };
    p.ask = [this](const std::string& title, const std::string& text, std::function<void(const std::string&)> answer) { ask(Dialog::prompt(title, text, "Set", std::move(answer))); };
    p.type = [this] { asksKeyboard_ = true; };
    theme::now = theme::named(tools_.preferences.get().theme, tools_.phone.prefersDark());
    updateSystemBars();
    canvas.fill(view_.screen, color::background, 0);
    screen_->draw(p, view_.safe);
    if (dialog_) drawDialog(p, *dialog_, view_.safe, [this] { closeDialog(); });
    if (worker_.busy()) drawProgress(p, view_.safe);
    drawMessage(p, view_.safe);
    drawHint(p);
    touch_.endFrame();
    nextFrame_ = p.nextFrame();
    if (!isTouched()) {
        oldScreens_.clear();
        oldDialogs_.clear();
    }
}

void App::updateSystemBars() {
    const std::pair wanted{!screen_->wantsWholeScreen(), color::background};
    if (bars_ == wanted) return;
    bars_ = wanted;
    tools_.phone.showSystemBars(wanted.first, wanted.second);
}

void App::drawProgress(Painter& p, const Rect& safe) {
    if (!jobView_) showWork(std::make_unique<JobFacts>(worker_.current()->progress()));
    p.touch.cover();
    p.canvas.fill(view_.screen, color::dim, 0);
    const float width = std::min(safe.w - p.u(24), p.u(380));
    const float height = std::min(p.u(116) + jobView_->height(p), safe.h - p.u(16));
    const Rect box{safe.x + (safe.w - width) / 2, safe.center().y - height / 2, width, height};
    p.canvas.fill(box, color::surface, p.u(radius::large));
    Rect rest = box.inset(p.u(14), p.u(10));
    Job& job = *worker_.current();
    const float part = job.progress().fraction();
    Rect line = rest.cutTop(p.u(26));
    p.label(line.cutRight(p.u(48)), percent(part), Font::Body, color::muted, Side::Right);
    p.label(line, job.title(), Font::Body);
    const Rect bar = rest.cutTop(p.u(16)).inset(0, p.u(6));
    p.canvas.fill(bar, color::line, bar.h / 2);
    p.canvas.fill({bar.x, bar.y, std::max(bar.w * part, bar.h), bar.h}, color::accent, bar.h / 2);
    const bool stopping = job.progress().cancelled();
    p.button(rest.cutBottom(p.u(size::button)), stopping ? "Stopping…" : "Cancel", [this] { worker_.cancel(); });
    rest.cutBottom(p.u(8));
    jobView_->draw(p, rest);
    p.lookAgainIn(kProgressEvery);
}

// The name of what the pointer rests on.
void App::drawHint(Painter& p) {
    if (p.hinted() != hint_ || isTouched()) {
        hint_ = p.hinted();
        hintSince_ = now_;
    }
    if (hint_.empty() || !view_.pointer) return;
    if (now_ - hintSince_ < kHintMs) return p.lookAgainIn(static_cast<float>(kHintMs) / 1000);
    const float width = hintWidth(p, hint_), height = p.u(24);
    const Point at = *view_.pointer;
    const float below = at.y + p.u(20), y = below + height > view_.screen.bottom() ? at.y - p.u(8) - height : below;
    const Rect box{std::clamp(at.x - width / 2, p.u(4), std::max(p.u(4), view_.screen.right() - width - p.u(4))), y, width, height};
    p.canvas.fill(box, color::raised, p.u(radius::small));
    p.canvas.outline(box, color::line, p.u(radius::small), p.u(1));
    p.label(box, hint_, Font::Small, color::text, Side::Center);
}

void App::drawMessage(Painter& p, const Rect& safe) {
    if (now_ >= messageUntil_) return;
    const float width = std::min(safe.w - p.u(32), p.u(320)), padding = p.u(12);
    const float height = p.paragraph({0, 0, width - 2 * padding, 0}, message_, Font::Body, color::text, false) + 2 * p.u(8);
    const Rect box{safe.x + (safe.w - width) / 2, safe.y + p.u(size::bar + 8), width, height};
    p.canvas.fill(box, color::raised, p.u(radius::medium));
    p.canvas.outline(box, color::line, p.u(radius::medium), p.u(1));
    p.paragraph(box.inset(padding, p.u(8)), message_, Font::Body, color::text);
    p.onTap(box, [this] { messageUntil_ = 0; });
}

// ---------------------------------------------------------------- Host

void App::show(std::unique_ptr<Screen> screen) {
    oldScreens_.push_back(std::exchange(screen_, std::move(screen)));
}

EditorScreen* App::openEditor(const std::string& id) {
    timeline::Project project;
    if (const Status status = tools_.store.load(id, project); !status.ok()) {
        say(status.message());
        return nullptr;
    }
    auto editor = std::make_unique<EditorScreen>(*this, id, std::move(project));
    EditorScreen* const shown = editor.get();
    show(std::move(editor));
    return shown;
}

void App::openProject(const std::string& id) { openEditor(id); }

void App::openFromTemplate(const std::string& id) {
    if (EditorScreen* const editor = openEditor(id)) editor->swapMedia();
}

// What another app shares begins a new project, once nothing is in the way.
void App::takeHandedOver() {
    if (std::vector<studio::PickedFile> files = tools_.phone.handedOver(); !files.empty()) {
        if (screen_->isAtWork()) say("What you shared gets a project of its own when this is done");
        std::move(files.begin(), files.end(), std::back_inserter(handedOver_));
    }
    if (handedOver_.empty() || worker_.busy() || screen_->isAtWork() || isTouched()) return;
    const std::vector<studio::PickedFile> files = std::exchange(handedOver_, {});
    closeDialog();
    screen_->onPause();  // keeps the project that is open
    std::string id;
    timeline::Canvas canvas;
    canvas.asFirst = true;
    if (const Status status = studio::newProject(tools_, canvas, id); !status.ok()) return say(status.message());
    if (EditorScreen* const editor = openEditor(id)) editor->addMedia(files);
}

void App::goHome() { show(std::make_unique<HomeScreen>(*this)); }

void App::ask(Dialog dialog) {
    closeDialog();
    dialog_ = std::make_unique<Dialog>(std::move(dialog));
    asksKeyboard_ = dialog_->field.has_value();
}

void App::closeDialog() {
    if (dialog_) oldDialogs_.push_back(std::move(dialog_));
}

void App::say(std::string message) {
    if (message.empty()) return;  // what worked has nothing to tell
    message_ = std::move(message);
    messageUntil_ = now_ + kMessageMs;
}

}  // namespace kortavo::ui
