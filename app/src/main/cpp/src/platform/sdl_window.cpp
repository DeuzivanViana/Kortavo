#include "platform/sdl_window.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <utility>

#include "base/files.h"
#include "platform/splash.h"
#include "ui/shortcuts.h"

namespace kortavo::platform {
namespace {

using ui::Key;
using ui::PointerAction;

constexpr Sint32 kIncompleteMs = 50;  // until the next frame when something is missing from the last
constexpr Sint32 kKeyboardMs = 80;  // how often to look at the keyboard while text can be typed
constexpr float kUnitsAcross = 392, kWidestInDp = 480;

// On a computer the program is a wide window, and in a narrow one it looks as on a phone. On Android it gets all there is anyway; asking for the full
// screen would hide the clock, the notifications and the navigation buttons (see Phone::showSystemBars).
constexpr int kWindowWidth = 1440, kWindowHeight = 880, kLeastWidth = 360, kLeastHeight = 480;
#ifdef SDL_PLATFORM_ANDROID
constexpr bool kHasMouse = false;
#else
constexpr bool kHasMouse = true;
#endif
constexpr float kDeskUnit = 1.0f, kDeskInDp = 860;  // the size of a unit in a window that is at least so wide
constexpr float kWheelZoom = 1.15f;
constexpr SDL_WindowFlags kWindowFlags = SDL_WINDOW_OPENGL | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_RESIZABLE;

// The letters are in ui/shortcuts.cpp.
std::optional<Key> keyOf(const SDL_KeyboardEvent& event) {
    const bool shift = (event.mod & SDL_KMOD_SHIFT) != 0;
    switch (event.key) {
        case SDLK_AC_BACK:
        case SDLK_ESCAPE: return Key::Back;
        case SDLK_RETURN:
        case SDLK_KP_ENTER: return Key::Enter;
        case SDLK_BACKSPACE: return Key::Backspace;
        case SDLK_DELETE: return Key::Delete;
        case SDLK_LEFT: return shift ? Key::FarLeft : Key::Left;
        case SDLK_RIGHT: return shift ? Key::FarRight : Key::Right;
        case SDLK_UP: return Key::PreviousCut;
        case SDLK_DOWN: return Key::NextCut;
        case SDLK_HOME: return Key::Home;
        case SDLK_END: return Key::End;
        case SDLK_SPACE: return Key::Space;
        case SDLK_F1: return Key::Help;
        default: return std::nullopt;
    }
}

char letterOf(const SDL_KeyboardEvent& event) {
    if (event.key == SDLK_KP_PLUS) return '+';
    if (event.key == SDLK_KP_MINUS) return '-';
    if (event.key == SDLK_SLASH && (event.mod & SDL_KMOD_SHIFT) != 0) return '?';
    return event.key > ' ' && event.key < 127 ? static_cast<char>(event.key) : '\0';
}

// A window as large as the screen allows, up to what is comfortable.
void fitToDisplay(SDL_Window* window) {
#ifndef SDL_PLATFORM_ANDROID
    SDL_SetWindowMinimumSize(window, kLeastWidth, kLeastHeight);
    SDL_Rect room;
    if (!SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window), &room)) return;
    const int width = std::min(kWindowWidth, room.w * 9 / 10), height = std::min(kWindowHeight, room.h * 9 / 10);
    if (width < kWindowWidth || height < kWindowHeight) SDL_SetWindowSize(window, std::max(width, kLeastWidth), std::max(height, kLeastHeight));
#else
    (void)window;
#endif
}

}  // namespace

SdlLibrary::SdlLibrary() {
    // Back arrives as a key instead of closing the program: it leaves panels and projects first.
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    // A finger comes as a finger and a mouse as a mouse, not each as the other too. A pen comes as a mouse.
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    SDL_SetHint(SDL_HINT_PEN_TOUCH_EVENTS, "0");
    // The music goes on being heard where it is, and other apps stop theirs.
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_STREAM_ROLE, "movie");
    // The fast way to the loudspeaker is for instruments: its buffers are so short that a busy phone leaves gaps, which click.
    SDL_SetHint(SDL_HINT_ANDROID_LOW_LATENCY_AUDIO, "0");
#ifdef SDL_PLATFORM_ANDROID
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "1024");
#endif
    if (!SDL_Init(SDL_INIT_VIDEO) || !TTF_Init()) throw std::runtime_error(SDL_GetError());
    SDL_InitSubSystem(SDL_INIT_AUDIO);  // without sound there is still a picture
}

SdlLibrary::~SdlLibrary() {
    TTF_Quit();
    SDL_Quit();
}

SdlWindow::SdlWindow(const std::string& title) {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    window_.reset(SDL_CreateWindow(title.c_str(), kWindowWidth, kWindowHeight, kWindowFlags));
    if (window_) context_ = SDL_GL_CreateContext(window_.get());
    if (context_ == nullptr) throw std::runtime_error(SDL_GetError());
    SDL_GL_SetSwapInterval(1);
    fitToDisplay(window_.get());
}

SdlWindow::~SdlWindow() {
    canvas_.reset();
    SDL_GL_DestroyContext(context_);
}

void SdlWindow::wake() {
    SDL_Event event{};
    event.type = SDL_EVENT_USER;
    // Not SDL_PushEvent(): that waits for onLeaving(), which may be waiting for the thread that is here, and the program
    // would never come back.
    SDL_PeepEvents(&event, 1, SDL_ADDEVENT, 0, 0);
}

bool SdlWindow::onLeaving(void* app, SDL_Event* event) {
    if (event->type == SDL_EVENT_WILL_ENTER_BACKGROUND) static_cast<ui::App*>(app)->onPause();
    return true;
}

void SdlWindow::run(ui::App& app, SdlPhone& phone, Mailbox& mailbox) {
    SDL_AddEventWatch(onLeaving, &app);
    while (open_ && app.isRunning()) {
        waitForEvents(app);
        if (app.limitsFrames()) {
            if (const uint64_t wait = limit_.waitFrom(SDL_GetTicksNS()); wait > 0) SDL_DelayNS(wait);
        }
        step(app, phone, mailbox);
    }
    SDL_RemoveEventWatch(onLeaving, &app);
    app.onPause();
}

void SdlWindow::waitForEvents(const ui::App& app) {
    auto wait = static_cast<Sint32>(app.nextFrame() * 1000);
    // The keyboard slides in and out without telling.
    if (keyboardHeight_ > 0 || SDL_TextInputActive(window_.get())) wait = std::min(wait, kKeyboardMs);
    if (canvas_ && canvas_->isIncomplete()) wait = std::min(wait, kIncompleteMs);
    if (fitted_ && wait > 0) SDL_WaitEventTimeout(nullptr, wait);
}

void SdlWindow::step(ui::App& app, SdlPhone& phone, Mailbox& mailbox) {
    if (!fitted_) fitToWindow(app);
    SDL_Event event;
    while (open_ && app.isRunning() && SDL_PollEvent(&event)) handle(event, app);
    mailbox.deliver();
    phone.update();
    followKeyboard(app, phone);
    app.update(SDL_GetTicks());
    updateKeyboard(app);
    canvas_->beginFrame(static_cast<int>(size_.x), static_cast<int>(size_.y));
    app.draw(*canvas_, SDL_GetTicks());
    canvas_->endFrame();
    SDL_GL_SwapWindow(window_.get());
    if (!hasDrawn_) endSplash();
    hasDrawn_ = true;
}

void SdlWindow::handle(const SDL_Event& event, ui::App& app) {
    switch (event.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_TERMINATING: open_ = false; break;
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED:
        case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED: fitToWindow(app); break;
        case SDL_EVENT_RENDER_DEVICE_RESET:
            canvas_.reset();  // its textures are gone
            app.onGraphicsLost();
            fitToWindow(app);
            break;
        // The window of a permission takes only the focus away.
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
        case SDL_EVENT_DID_ENTER_FOREGROUND: app.onReturn(); break;
        case SDL_EVENT_LOW_MEMORY: app.onLowMemory(); break;
        case SDL_EVENT_KEY_DOWN:
            app.onAdding((event.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI | SDL_KMOD_SHIFT)) != 0);
            handleKey(event.key, app);
            break;
        case SDL_EVENT_KEY_UP: app.onAdding((event.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI | SDL_KMOD_SHIFT)) != 0); break;
        case SDL_EVENT_WINDOW_FOCUS_LOST: app.onAdding(false); break;
        case SDL_EVENT_DROP_FILE: takeDropped(event.drop.data); break;
        case SDL_EVENT_DROP_COMPLETE: app.onDrop(std::exchange(dropped_, {})); break;
        case SDL_EVENT_WINDOW_MOUSE_LEAVE: app.onHover(std::nullopt); break;
        case SDL_EVENT_TEXT_INPUT: app.onText(event.text.text); break;
        default: handlePointer(event, app); break;
    }
}

void SdlWindow::handleKey(const SDL_KeyboardEvent& event, ui::App& app) {
    const bool control = (event.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0, shift = (event.mod & SDL_KMOD_SHIFT) != 0;
    if (event.key == SDLK_F11 && !event.repeat && kHasMouse) {
        SDL_SetWindowFullscreen(window_.get(), (SDL_GetWindowFlags(window_.get()) & SDL_WINDOW_FULLSCREEN) == 0);
        return;
    }
    if ((event.mod & SDL_KMOD_ALT) != 0) return;  // they belong to the window manager, and AltGr writes signs
    if (const auto key = keyOf(event)) {
        if (!event.repeat || ui::repeats(*key)) app.onKey(*key);
        return;
    }
    const char letter = letterOf(event);
    const auto key = ui::shortcutOf(letter, control, shift);
    if (key && (!event.repeat || ui::repeats(*key))) app.onLetter(letter, control, shift);
}

void SdlWindow::handleWheel(const SDL_MouseWheelEvent& event, ui::App& app) {
    const ui::Point at{event.mouse_x * density_.x, event.mouse_y * density_.y};
    const SDL_Keymod held = SDL_GetModState();
    if ((held & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0) {
        app.onPinch({at, at, std::pow(kWheelZoom, std::clamp(event.y, -3.0f, 3.0f)), 0});
        app.onPinchEnd();
        return;
    }
    app.onWheel({event.x, -event.y, (held & SDL_KMOD_SHIFT) != 0}, at);
}

// Folders and what is not there any more are left out.
void SdlWindow::takeDropped(const char* path) {
    SDL_PathInfo info;
    if (path == nullptr || !SDL_GetPathInfo(path, &info) || info.type != SDL_PATHTYPE_FILE) return;
    dropped_.push_back({path, files::nameOf(path)});
}

void SdlWindow::handlePointer(const SDL_Event& event, ui::App& app) {
    const uint64_t now = SDL_GetTicks();
    const auto pixels = [this](float x, float y) { return ui::Point{x * density_.x, y * density_.y}; };
    switch (event.type) {
        case SDL_EVENT_FINGER_DOWN: handleFinger(event.tfinger, PointerAction::Down, app); break;
        case SDL_EVENT_FINGER_MOTION: handleFinger(event.tfinger, PointerAction::Move, app); break;
        case SDL_EVENT_FINGER_UP: handleFinger(event.tfinger, PointerAction::Up, app); break;
        case SDL_EVENT_FINGER_CANCELED: handleFinger(event.tfinger, PointerAction::Cancel, app); break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (event.button.button == SDL_BUTTON_LEFT) app.onPointer(PointerAction::Down, pixels(event.button.x, event.button.y), now);
            // The second of a double click would only close what the first opened.
            if (event.button.button == SDL_BUTTON_RIGHT && event.button.clicks < 2) app.onMenu(pixels(event.button.x, event.button.y));
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (event.button.button == SDL_BUTTON_LEFT) app.onPointer(PointerAction::Up, pixels(event.button.x, event.button.y), now);
            break;
        case SDL_EVENT_MOUSE_MOTION:
            if (kHasMouse) app.onHover(pixels(event.motion.x, event.motion.y));
            app.onPointer(PointerAction::Move, pixels(event.motion.x, event.motion.y), now);
            break;
        // When Android takes its touch away, a pen is gone without a button that goes up.
        case SDL_EVENT_PEN_PROXIMITY_OUT: app.onPointer(PointerAction::Cancel, {}, now); break;
        case SDL_EVENT_MOUSE_WHEEL: handleWheel(event.wheel, app); break;
        default: break;
    }
}

void SdlWindow::handleFinger(const SDL_TouchFingerEvent& event, PointerAction action, ui::App& app) {
    // Where a finger is goes from 0 to 1, which is the last pixel and not the one after it.
    const auto pixel = [](float part, float pixels) { return std::clamp(part * pixels, 0.0f, std::max(pixels - 1, 0.0f)); };
    // SDL counts fingers from 1, and 0 is the mouse.
    app.onPointer(action, {pixel(event.x, size_.x), pixel(event.y, size_.y)}, SDL_GetTicks(), static_cast<ui::Pointer>(event.fingerID));
}

void SdlWindow::fitToWindow(ui::App& app) {
    int pixelWidth = 0, pixelHeight = 0, windowWidth = 0, windowHeight = 0;
    SDL_GetWindowSizeInPixels(window_.get(), &pixelWidth, &pixelHeight);
    SDL_GetWindowSize(window_.get(), &windowWidth, &windowHeight);
    const auto width = static_cast<float>(pixelWidth), height = static_cast<float>(pixelHeight);
    size_ = {width, height};
    density_ = {windowWidth > 0 ? width / static_cast<float>(windowWidth) : 1, windowHeight > 0 ? height / static_cast<float>(windowHeight) : 1};

    // A unit is 1/392 of the short side. A tablet counts as at most 480 dp wide, so text keeps the size it has on a
    // phone and the extra room shows more of the timeline.
    const float dp = std::max(1.0f, SDL_GetWindowDisplayScale(window_.get()));
    const bool atDesk = kHasMouse && width >= kDeskInDp * dp && width > height;
    const float unit = atDesk ? kDeskUnit * dp : std::max(1.0f, std::min(std::min(width, height), kWidestInDp * dp) / kUnitsAcross);

    // The safe area leaves out the status bar, rounded corners and camera cutouts.
    ui::Rect safe{0, 0, width, height};
    if (SDL_Rect area; SDL_GetWindowSafeArea(window_.get(), &area)) {
        safe = {static_cast<float>(area.x) * density_.x, static_cast<float>(area.y) * density_.y, static_cast<float>(area.w) * density_.x, static_cast<float>(area.h) * density_.y};
    }
    // Upright, what Android leaves out at the sides is only where its gestures begin, and nothing lies there.
    if (height > width) {
        safe.x = 0;
        safe.w = width;
    }
    safe.h = std::max(height / 4, std::min(safe.h, height - static_cast<float>(keyboardHeight_) - safe.y));
    if (canvas_ == nullptr || unit != unit_) {
        canvas_.reset();  // first, so there are never two sets of fonts in memory
        canvas_ = std::make_unique<GlCanvas>(unit);
        unit_ = unit;
    }
    app.resize({{0, 0, width, height}, safe, unit, kHasMouse, std::nullopt, false});
    fitted_ = true;
}

void SdlWindow::followKeyboard(ui::App& app, const SdlPhone& phone) {
    const bool open = SDL_TextInputActive(window_.get());
    const uint64_t now = SDL_GetTicks();
    if ((!open && keyboardHeight_ == 0) || now - keyboardLookedAt_ < kKeyboardMs) return;
    keyboardLookedAt_ = now;
    const int covered = phone.keyboardHeight();
    if (covered == keyboardHeight_) return;
    keyboardHeight_ = covered;
    fitToWindow(app);
}

void SdlWindow::updateKeyboard(ui::App& app) {
    // SDL ends the text input by itself when the user puts the keyboard away with Back.
    const bool open = SDL_TextInputActive(window_.get()) || SDL_ScreenKeyboardShown(window_.get());
    switch (keyboard_.next({app.wantsKeyboard(), app.takeKeyboardRequest(), open, keyboardHeight_ > 0})) {
        case ui::Keyboard::Step::Show: SDL_StartTextInput(window_.get()); break;
        case ui::Keyboard::Step::Hide: SDL_StopTextInput(window_.get()); break;
        case ui::Keyboard::Step::Nothing: break;
    }
}

}  // namespace kortavo::platform
