#pragma once

#include <memory>
#include <string>
#include <string_view>

#include "engine/samples.h"
#include "studio/gallery_shelf.h"
#include "studio/tools.h"
#include "studio/worker.h"
#include "ui/dialog.h"
#include "ui/input.h"
#include "ui/job_view.h"
#include "ui/painter.h"

namespace kortavo::ui {

// What the App does for its screens.
class Host {
public:
    virtual ~Host() = default;

    virtual void openProject(const std::string& id) = 0;
    // The same for one that was just made of a template: with the panel to swap what is in it.
    virtual void openFromTemplate(const std::string& id) = 0;
    virtual void goHome() = 0;
    virtual void ask(Dialog dialog) = 0;
    virtual void say(std::string message) = 0;

    virtual studio::Tools& tools() = 0;
    // For work the user waits for: a bar covers the screen while it runs.
    virtual studio::Worker& worker() = 0;
    // Shows more of the work that was just given to worker() than a bar, until it ends.
    virtual void showWork(std::unique_ptr<JobView> view) = 0;
    // For work nobody waits for.
    virtual studio::Worker& background() = 0;
    virtual engine::Samples& samples() = 0;
    virtual studio::GalleryShelf& gallery() = 0;
    // While a finger is down, handlers that point at something closed may still be called.
    virtual bool isTouched() const = 0;
};

// Asks where a packed project shall go, or tells why there is none.
void offerPackage(Host& host, const Status& status, const std::string& path);

// One of the places the program can be in.
class Screen {
public:
    virtual ~Screen() = default;

    // Before each frame.
    virtual void update() {}
    virtual void draw(Painter& p, const Rect& safe) = 0;

    // False when the key means nothing here; Back then leaves the program.
    virtual bool onKey(Key) { return false; }
    virtual void onText(std::string_view) {}
    virtual bool wantsKeyboard() const { return false; }
    // Files that were dropped on the window. False: they get a project of their own.
    virtual bool takeFiles(const std::vector<studio::PickedFile>&) { return false; }
    // Without the bars of the phone.
    virtual bool wantsWholeScreen() const { return false; }

    // At work that would be lost if another screen took its place.
    virtual bool isAtWork() const { return false; }
    // The program goes out of sight and may be ended without another word.
    virtual void onPause() {}
    virtual void onGraphicsLost() {}
    // The phone has little left: what can be made again should go.
    virtual void onLowMemory() {}
};

}  // namespace kortavo::ui
