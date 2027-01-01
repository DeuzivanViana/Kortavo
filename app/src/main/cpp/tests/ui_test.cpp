#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <random>
#include <thread>

#include "check.h"
#include "edit/groups.h"
#include "edit/operations.h"
#include "edit/pins.h"
#include "edit/together.h"
#include "fakes.h"
#include "render/catalog.h"
#include "storage/project_json.h"
#include "ui/app.h"
#include "ui/frame_pace.h"
#include "ui/keyboard.h"
#include "ui/panel.h"
#include "ui/property_view.h"
#include "ui/shortcuts.h"
#include "ui/theme.h"
#include "ui/throw.h"

using namespace kortavo;
using namespace kortavo::ui;

namespace {

// Writes down the texts instead of drawing them. Every letter is as wide as it is half high.
class WrittenCanvas final : public Canvas {
public:
    struct Text {
        std::string text;
        Point at;
    };
    std::vector<Text> texts;
    std::vector<std::pair<Icon, Point>> icons;
    std::vector<Rect> outlines;
    std::vector<std::pair<Rect, Color>> fills;
    std::vector<std::shared_ptr<const Pixels>> pictures;

    void fill(const Rect& rect, Color color, float) override { fills.push_back({rect, color}); }
    void outline(const Rect& rect, Color, float, float) override { outlines.push_back(rect); }
    void line(Point, Point, Color, float) override {}
    void icon(Icon icon, const Rect& rect, Color) override { icons.push_back({icon, rect.center()}); }
    void text(Font font, std::string_view text, Point topLeft, Color) override {
        texts.push_back({std::string(text), {topLeft.x + textWidth(font, text) / 2, topLeft.y + textHeight(font) / 2}});
    }
    float textWidth(Font font, std::string_view text) override { return static_cast<float>(text.size()) * textHeight(font) / 2; }
    float textHeight(Font font) const override { return font == Font::Small ? 11.0f : font == Font::Body ? 14.0f : font == Font::Dense ? 12.0f : 18.0f; }
    size_t fitLength(Font font, std::string_view text, float width) override { return std::min(text.size(), static_cast<size_t>(width / textHeight(font) * 2)); }
    void picture(const std::shared_ptr<const Pixels>& pixels, const Rect&, float) override { pictures.push_back(pixels); }
    void movie(unsigned, const Rect&) override {}
    void unfinished(const std::shared_ptr<const Pixels>&, const Rect&, float, float, Color) override {}
    void setClip(const std::optional<Rect>&) override {}
};

// Uses the program the way a person does: by what is written on it.
class User {
public:
    fakes::Device device;
    App app;

    explicit User(bool hasGallery = false) : app((device.phone.hasGallery = hasGallery, device.tools())) {
        app.resize({{0, 0, 392, 830}, {0, 0, 392, 830}, 1});
        look();
    }
    void look() {
        now_ += 16;
        app.update(now_);
        canvas_.texts.clear();
        canvas_.icons.clear();
        canvas_.outlines.clear();
        canvas_.fills.clear();
        canvas_.pictures.clear();
        app.draw(canvas_, now_);
    }
    bool sees(const std::string& text) const { return find(text) != nullptr; }
    const std::vector<std::pair<Rect, Color>>& fills() const { return canvas_.fills; }
    bool sees(Icon icon) const { return find(icon) != nullptr; }
    void tap(Icon icon) {
        const std::pair<Icon, Point>* found = find(icon);
        if (found == nullptr) check::fail(__FILE__, __LINE__, "an icon is not on the screen");
        else tap(found->second);
    }
    // Where the lines of the marks are.
    std::vector<float> marks() const {
        std::vector<float> places;
        for (const auto& [rect, ink] : canvas_.fills) {
            if (ink == color::marker && rect.h > 100) places.push_back(rect.center().x);
        }
        return places;
    }
    // Something like a message, right below the bar at the top.
    bool seesMessage() const {
        return std::any_of(canvas_.outlines.begin(), canvas_.outlines.end(), [](const Rect& rect) { return rect.y == 52 && rect.w == 320; });
    }
    // Whether there is one of `text` in time, for what work brings.
    bool waitsFor(const std::string& text) {
        for (int i = 0; i < 3000 && !sees(text); i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            look();
        }
        return sees(text);
    }
    void tap(const std::string& text) {
        // The bar at the bottom goes on to the right.
        for (int i = 0; i < 8 && !sees(text); i++) swipe({300, 800}, {120, 800});
        for (int i = 0; i < 16 && !sees(text); i++) swipe({120, 800}, {300, 800});  // or it lies before
        const WrittenCanvas::Text* found = find(text);
        if (found == nullptr) {
            check::fail(__FILE__, __LINE__, "\"" + text + "\" is not on the screen");
            return;
        }
        tap(found->at);
    }
    Point placeOf(const std::string& text) const {
        const WrittenCanvas::Text* found = find(text);
        return found == nullptr ? Point{} : found->at;
    }
    Point placeOf(Icon icon) const {
        const std::pair<Icon, Point>* found = find(icon);
        return found == nullptr ? Point{} : found->second;
    }
    // The icon in the same line as `text`.
    void tapIconBeside(const std::string& text, Icon icon) {
        const float y = placeOf(text).y;
        const auto found = std::find_if(canvas_.icons.begin(), canvas_.icons.end(), [&](const auto& drawn) { return drawn.first == icon && std::abs(drawn.second.y - y) < 2; });
        if (found == canvas_.icons.end()) check::fail(__FILE__, __LINE__, "no such icon beside \"" + text + "\"");
        else tap(Point(found->second));
    }
    void tap(Point at) {
        app.onPointer(PointerAction::Down, at, now_);
        look();
        app.onPointer(PointerAction::Up, at, now_);
        look();
    }
    void hold(const std::string& text) { hold(placeOf(text)); }
    void hold(Icon icon) {
        const std::pair<Icon, Point>* found = find(icon);
        if (found == nullptr) check::fail(__FILE__, __LINE__, "an icon is not on the screen");
        else hold(Point(found->second));
    }
    void hold(Point at) {
        app.onPointer(PointerAction::Down, at, now_);
        for (int i = 0; i < 60; i++) look();
        app.onPointer(PointerAction::Up, at, now_);
        look();
    }
    // Takes a clip after a long press and lets it go somewhere else.
    void carry(Point from, Point to) {
        app.onPointer(PointerAction::Down, from, now_);
        for (int i = 0; i < 60; i++) look();
        for (int i = 1; i <= 8; i++) {
            app.onPointer(PointerAction::Move, {from.x + (to.x - from.x) * static_cast<float>(i) / 8, from.y + (to.y - from.y) * static_cast<float>(i) / 8}, now_);
            look();
        }
        app.onPointer(PointerAction::Up, to, now_);
        look();
    }
    // A row of tabs that has more than fit: by a finger on one of them.
    void moveTabs(const std::string& tab, float by) {
        const Point from = placeOf(tab);
        swipe(from, {from.x + by, from.y});
    }
    void importMedia() {
        tap("Add media");
        tap("Choose files");
    }
    void addStar() {
        tap("Shapes");
        swipe({200, 780}, {200, 700});  // the second row
        tap("Star");
    }
    // A wide window with a mouse, instead of a phone.
    void sitAtDesk() {
        width_ = 1200;
        app.resize({{0, 0, 1200, 760}, {0, 0, 1200, 760}, 1, true, std::nullopt});
        look();
        look();
    }
    void sitAtPhone() {
        width_ = 392;
        app.resize({{0, 0, 392, 830}, {0, 0, 392, 830}, 1, true, std::nullopt});
        look();
        look();
    }
    void press(Key key) {
        app.onKey(key);
        look();
    }
    bool type(char letter, bool control = false, bool shift = false) {
        const bool taken = app.onLetter(letter, control, shift);
        look();
        return taken;
    }
    void wheel(const Wheel& wheel, Point at) {
        app.onWheel(wheel, at);
        look();
    }
    // Moves right after the button is down, as a mouse does.
    void drag(Point from, Point to) {
        app.onPointer(PointerAction::Down, from, now_);
        for (int i = 1; i <= 8; i++) {
            app.onPointer(PointerAction::Move, {from.x + (to.x - from.x) * static_cast<float>(i) / 8, from.y + (to.y - from.y) * static_cast<float>(i) / 8}, now_);
            look();
        }
        app.onPointer(PointerAction::Up, to, now_);
        look();
    }
    // The project as it is on the disk now.
    timeline::Project saved() {
        app.onPause();
        timeline::Project project;
        CHECK(device.store.load(device.store.list().front().id, project).ok());
        return project;
    }
    void openStarts() { tap(Point{196, 782}); }  // the round button has no words
    void beginProject() {
        openStarts();
        tap("As the first video");
    }
    void swipe(Point from, Point to) {
        app.onPointer(PointerAction::Down, from, now_);
        for (int i = 1; i <= 8; i++) {
            app.onPointer(PointerAction::Move, {from.x + (to.x - from.x) * static_cast<float>(i) / 8, from.y + (to.y - from.y) * static_cast<float>(i) / 8}, now_);
            look();
        }
        for (int i = 0; i < 20; i++) {  // stop first, so that it does not go on
            app.onPointer(PointerAction::Move, to, now_);
            look();
        }
        app.onPointer(PointerAction::Up, to, now_);
        look();
    }

    // The samples in the panel that is open, once there are any and none is missing for a while.
    std::vector<std::shared_ptr<const Pixels>> samples() {
        std::vector<std::shared_ptr<const Pixels>> shown;
        for (int i = 0, same = 0; i < 1000 && same < 50; i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            look();
            const size_t before = shown.size();
            shown.clear();
            std::copy_if(canvas_.pictures.begin(), canvas_.pictures.end(), std::back_inserter(shown), [](const auto& pixels) { return pixels && pixels->width == engine::Samples::kSide && pixels->height == engine::Samples::kSide; });
            same = !shown.empty() && shown.size() == before ? same + 1 : 0;
        }
        return shown;
    }

    // Any of the texts on the screen.
    const WrittenCanvas::Text* anyText(unsigned number) const { return canvas_.texts.empty() ? nullptr : &canvas_.texts[number % canvas_.texts.size()]; }
    void wait(uint64_t milliseconds) { now_ += milliseconds; }
    uint64_t now() const { return now_; }

private:
    const WrittenCanvas::Text* find(const std::string& text) const {
        const auto found = std::find_if(canvas_.texts.rbegin(), canvas_.texts.rend(), [&](const auto& drawn) { return drawn.text == text && drawn.at.x > 0 && drawn.at.x < width_; });
        return found == canvas_.texts.rend() ? nullptr : &*found;
    }

    const std::pair<Icon, Point>* find(Icon icon) const {
        const auto found = std::find_if(canvas_.icons.rbegin(), canvas_.icons.rend(), [&](const auto& drawn) { return drawn.first == icon; });
        return found == canvas_.icons.rend() ? nullptr : &*found;
    }

    WrittenCanvas canvas_;
    uint64_t now_ = 1000;
    float width_ = 392;
};

struct Touched {
    TouchMap map;
    Gestures gestures{map};
    int taps = 0, begins = 0, moves = 0, ends = 0;
    Drag drag() {
        return {[this](Point) { begins++; }, [this](Point, Point) { moves++; }, [this](Point) { ends++; }};
    }
};

// A camera on the timeline with its panel open, flown by several fingers.
class Pilot {
public:
    User user;

    explicit Pilot(const std::function<void(timeline::Clip&)>& change = {}) {
        timeline::Project project;
        edit::addClip(project, timeline::ShapeContent{}, 0, 5 * kSecond);
        camera_ = edit::addClip(project, timeline::CameraContent{}, 0, 5 * kSecond);
        if (change) change(*project.clip(camera_));
        CHECK(user.device.store.create(project, id_).ok());
        user.app.openProject(id_);
        user.look();
        user.tap("Camera");  // on the timeline
        user.tap(Point{308, 815});  // its tool, which has the same name
        CHECK(user.sees("Lift"));
    }
    void down(Pointer finger, const std::string& pad) {
        const Point at = user.placeOf(pad);
        down(finger, Point{at.x, at.y - 40});
    }
    void down(Pointer finger, Point at) {
        fingers_[finger] = at;
        send(PointerAction::Down, finger);
    }
    void move(Pointer finger, Point way) {
        fingers_[finger].x += way.x;
        fingers_[finger].y += way.y;
        send(PointerAction::Move, finger);
    }
    void up(Pointer finger) { send(PointerAction::Up, finger); }
    // Leaves the program, which lets go of everything.
    timeline::CameraContent saved() {
        user.app.onPause();
        timeline::Project project;
        CHECK(user.device.store.load(id_, project).ok());
        return *project.clip(camera_)->as<timeline::CameraContent>();
    }

private:
    void send(PointerAction action, Pointer finger) {
        user.wait(16);
        user.app.onPointer(action, fingers_[finger], user.now(), finger);
        user.look();
    }
    std::string id_;
    timeline::ClipId camera_{};
    std::map<Pointer, Point> fingers_;
};

constexpr Pointer kThumb{1}, kFinger{2}, kOther{3};

bool isNear(float expected, float actual) { return std::fabs(expected - actual) < 0.001f; }

}  // namespace

TEST(a_movie_is_made_from_the_first_tap_to_the_file) {
    User user;
    CHECK(user.sees("Nothing here yet"));
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.tap(Icon::Export);
    CHECK(user.sees("Resolution"));
    user.tap("Export");
    CHECK(user.waitsFor("Your movie is ready"));
    CHECK(user.device.writers.written.finished);
    CHECK(user.sees("Saved in Gallery"));
    user.tap("Share");
    CHECK_EQ(std::string("Project 1.mp4"), files::nameOf(user.device.phone.shared));
    CHECK(user.device.phone.publishing > 0.9f);  // the bar does not begin again for the gallery
    CHECK(!user.seesMessage());                  // nothing to tell when it worked
    user.tap("Back to the editor");
    user.app.onKey(Key::Back);
    user.look();
    CHECK(user.sees("Continue"));
    CHECK(user.app.isRunning());
}

TEST(a_background_is_made_without_any_file) {
    User user;
    user.beginProject();
    user.tap("Add media");
    CHECK(user.sees("Phone") && user.sees("Choose files"));
    user.tap("Backgrounds");
    CHECK(user.sees("Backgrounds") && user.sees(Icon::Dice));
    user.tap("Waving grid");
    CHECK(user.sees("Background") && user.sees("Distortion") && user.sees("Cells"));
    CHECK(user.waitsFor("0:00.0 / 0:05") || user.sees("Movement"));
    user.tap("Distortion");
    CHECK(user.sees("Ripples") && user.sees("Its size"));
    user.tap("None");
    CHECK(!user.sees("Its size"));
    user.tap("Colors");
    user.tap("Sunset");
    user.moveTabs("Colors", -200);
    user.tap("Pattern");
    user.tap("Rings");
    user.moveTabs("Pattern", 300);
    user.tap("Settings");
    CHECK(user.sees("Arms") && !user.sees("Cells"));
    user.app.onKey(Key::Back);
    user.look();
    CHECK(!user.sees("Distortion"));
}

TEST(a_background_that_was_edited_is_kept_for_all_projects) {
    User user;
    user.beginProject();
    user.tap("Add media");
    user.tap("Backgrounds");
    user.tap("Saved");
    CHECK(!user.sees("Save this one"));
    user.tap("Ready");
    user.tap("Waving grid");
    user.moveTabs("Distortion", -200);
    user.tap("Pattern");
    user.tap("Rings");
    user.moveTabs("Pattern", -300);
    user.tap("Saved");
    user.tap("Save this one");
    CHECK(user.sees("Save this background"));
    user.tap("Save");
    const auto& kept = user.device.backdropStyles.all();
    CHECK_EQ(size_t{1}, kept.size());
    CHECK_EQ(std::string("Rings"), kept.front().name);
    CHECK_EQ(std::string("rings"), kept.front().content.pattern);

    // Another one from it, in the gallery.
    for (int i = 0; i < 2; i++) {  // out of the panel, then of the clip
        user.app.onKey(Key::Back);
        user.look();
    }
    user.tap("Media");
    user.tap("Backgrounds");
    user.tap("Saved");
    user.tap("Rings");
    CHECK(user.sees("Settings"));
    user.tap("Settings");
    CHECK(user.sees("Arms"));
}

TEST(a_panel_opened_from_another_leads_back_to_it) {
    User user;
    const auto goBack = [&] {
        user.app.onKey(Key::Back);
        user.look();
    };
    user.beginProject();
    user.tap("Text");
    user.app.onText("Hello");
    user.look();
    user.tap("Font");
    for (const bool byKey : {false, true}) {
        user.tap("Animation");
        CHECK(user.sees("All the time") && !user.sees("Ready"));
        const Point title = user.placeOf("Animation");
        if (byKey) goBack();
        else user.tap(Point{20, title.y});
        CHECK(user.sees("Ready") && !user.sees("All the time"));
        CHECK(!user.app.wantsKeyboard());  // still at the fonts, not at the writing
    }
    goBack();
    CHECK(!user.sees("Ready"));

    goBack();  // nothing is selected

    // What was chosen from is done with once something is chosen.
    user.addStar();
    CHECK(user.sees("Copies"));
    goBack();
    CHECK(!user.sees("Copies") && !user.sees("Draw freely"));
    goBack();

    user.tap("Utilities");
    user.tap("Captions");
    CHECK(user.sees("Motion") && !user.sees("Frame back"));
    goBack();
    CHECK(user.sees("Frame back") && !user.sees("Motion"));
    // The hook at the right closes all of them.
    user.tap("Captions");
    user.tap(Point{363, user.placeOf("Captions").y});
    CHECK(!user.sees("Frame back") && !user.sees("Motion"));
}

TEST(videos_and_photos_of_the_phone_are_added_from_the_app) {
    User user(true);
    studio::GalleryItem video{"content://video/1", "video.mp4", "Camera", true, 83 * kSecond}, photo{"content://photo/2", "photo.jpg", "Trip", false, 0};
    user.device.phone.pictures.items = {photo, video};
    user.beginProject();
    user.tap("Add media");
    CHECK(user.sees("Allow") && !user.sees("Recent"));
    user.device.phone.pictures.answer = studio::GalleryAccess::Some;
    user.tap("Allow");
    user.app.onReturn();
    CHECK(user.waitsFor("1:23"));
    CHECK(user.sees("Allow more") && user.sees("Trip"));
    user.tap("Photos");
    CHECK(!user.sees("1:23"));
    user.tap("Camera");
    user.tap("1:23");
    CHECK(user.sees("Add 1"));
    user.tap("1:23");
    CHECK(!user.sees("Add 1"));
    user.tap("1:23");
    user.tap("Add 1");
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    CHECK(!user.sees("Allow more"));
}

TEST(only_what_is_seen_of_the_gallery_is_brought) {
    User user(true);
    fakes::FakeGallery& gallery = user.device.phone.pictures;
    gallery.allowed = studio::GalleryAccess::All;
    for (int i = 0; i < 20'000; i++) gallery.items.push_back({"content://photo/" + std::to_string(i), "photo.jpg", "Camera", i == 0, i == 0 ? 5 * kSecond : 0});
    user.beginProject();
    user.tap("Add media");
    CHECK(user.waitsFor("0:05"));
    for (int i = 0; i < 100; i++) {
        user.look();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(gallery.pictures > 8 && gallery.pictures < 40);
    // It goes on being the same after the user was away, until something is new.
    user.app.onReturn();
    user.look();
    CHECK(user.sees("0:05"));
}

TEST(an_empty_project_tells_what_is_missing_in_a_message) {
    User user;
    user.beginProject();
    user.tap(Icon::Export);
    CHECK(user.seesMessage());
}

TEST(a_new_project_has_the_format_that_was_chosen) {
    User user;
    user.openStarts();
    CHECK(user.sees("New project") && user.sees("21:9"));
    user.app.onKey(Key::Back);  // closes only the formats
    user.look();
    CHECK(!user.sees("21:9") && user.app.isRunning());
    user.openStarts();
    user.tap("1:1");
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.app.onKey(Key::Back);
    user.look();
    timeline::Project kept;
    CHECK(user.device.store.load(user.device.store.list().front().id, kept).ok());
    CHECK(kept.canvas.ratioWidth == 1 && kept.canvas.ratioHeight == 1);  // though the video is a wide one
    CHECK(user.sees("Continue") && !user.sees("New project"));
}

TEST(text_goes_to_the_timeline) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.tap("Text");
    CHECK(user.app.wantsKeyboard());
    user.app.onText("Ol\u00E1 mundo");
    user.look();
    CHECK(user.sees("Ol\u00E1 mundo"));
    user.app.onKey(Key::Back);
    user.look();
    CHECK(!user.app.wantsKeyboard());
}

TEST(a_keyboard_that_was_put_away_stays_away) {
    using Step = Keyboard::Step;
    const auto is = [](Keyboard& keyboard, Step step, const Keyboard::State& now) { return keyboard.next(now) == step; };
    Keyboard keyboard;
    CHECK(is(keyboard, Step::Nothing, {false, false, false, false}));
    CHECK(is(keyboard, Step::Show, {true, false, false, false}));
    CHECK(is(keyboard, Step::Nothing, {true, true, true, false}));  // on its way: a finger on the text changes nothing
    CHECK(is(keyboard, Step::Nothing, {true, false, true, true}));
    // With Back, which ends the text input; it slides out for a while.
    for (const bool covers : {true, true, false, false}) CHECK(is(keyboard, Step::Nothing, {true, false, false, covers}));
    CHECK(is(keyboard, Step::Show, {true, true, false, false}));
    // With its own button, which leaves the text input on.
    CHECK(is(keyboard, Step::Nothing, {true, false, true, true}));
    for (int i = 0; i < 3; i++) CHECK(is(keyboard, Step::Nothing, {true, false, true, false}));
    CHECK(is(keyboard, Step::Hide, {true, true, true, false}));
    CHECK(is(keyboard, Step::Nothing, {true, false, true, false}));
    CHECK(is(keyboard, Step::Show, {true, false, false, false}));
    CHECK(is(keyboard, Step::Hide, {false, false, true, true}));
    // Another text: it comes by itself again.
    CHECK(is(keyboard, Step::Nothing, {false, false, false, false}));
    CHECK(is(keyboard, Step::Show, {true, false, false, false}));
}

TEST(a_finger_on_the_text_asks_for_the_keyboard) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.tap("Text");
    user.app.takeKeyboardRequest();
    user.look();
    CHECK(!user.app.takeKeyboardRequest());
    user.tap("Type here");
    CHECK(user.app.takeKeyboardRequest() && !user.app.takeKeyboardRequest());
}

TEST(the_look_is_chosen_in_the_settings) {
    User user;
    CHECK(theme::now.background == kDark.background);
    user.tap("Settings");
    user.tap("Light");
    CHECK(theme::now.background == kLight.background);
    CHECK_EQ(std::string("light"), user.device.preferences.get().theme);
    user.tap("Dark");
    CHECK(theme::now.background == kDark.background);
}

TEST(the_room_projects_take_is_shown_and_cleared) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.app.onKey(Key::Back);
    user.look();
    const std::string copy = files::join(user.device.store.exportFolder(), "movie.mp4");
    CHECK(files::write(copy, std::string(3'000'000, 'x')).ok());
    user.app.goHome();
    user.look();
    user.tap("Settings");
    user.tap("Storage");
    CHECK(user.waitsFor("3.0 MB") && user.sees("Project 1"));
    user.tap("Clear");
    CHECK(user.sees("Clear the exported copies?"));
    CHECK(files::exists(copy));
    user.tap("Clear");
    CHECK(!files::exists(copy));
    CHECK_EQ(size_t{1}, user.device.store.list().size());
}

TEST(controls_are_small_until_the_user_wants_them_larger) {
    User user;
    CHECK(user.device.preferences.get().controls == storage::Preferences::Controls::Compact);
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    const auto rowOfVolume = [&] {
        user.tap("Edit");
        user.tap("Volume");
        const float height = user.placeOf("Fade out").y - user.placeOf("Fade in").y;
        user.app.onKey(Key::Back);
        user.look();
        user.app.onKey(Key::Back);
        user.look();
        return height;
    };
    const float compact = rowOfVolume();
    const auto choose = [&](const std::string& name) {
        user.tap(Icon::Settings);
        user.tap("Settings");
        user.tap("Editing");
        user.tap(name);
        user.app.onKey(Key::Back);
        user.look();
    };
    choose("Medium");
    const float medium = rowOfVolume();
    choose("Large");
    CHECK(user.device.preferences.get().controls == storage::Preferences::Controls::Large);
    CHECK_EQ(40.0f, rowOfVolume());
    CHECK(compact < medium && medium < 40);
}

TEST(muted_videos_are_seen_on_the_button) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.tap(Icon::Settings);
    CHECK(user.sees(Icon::Volume) && !user.sees(Icon::Mute));
    user.tap("Mute videos");
    CHECK(user.sees("Videos muted") && user.sees(Icon::Mute));
    user.tap("Videos muted");
    CHECK(user.sees("Mute videos") && !user.sees(Icon::Mute));
}

TEST(the_name_of_a_button_without_words_is_told) {
    User user;
    user.beginProject();
    user.hold(Icon::Export);
    CHECK(user.sees("Export"));
}

TEST(the_utilities_are_at_hand_in_the_editor) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.tap("Utilities");
    user.tap("Thirds");
    CHECK(user.device.preferences.get().thirds);
    user.tap("Settings");
    CHECK(user.sees("Dark"));
    user.app.onKey(Key::Back);
    user.look();
    CHECK(user.sees("0:00.0 / 0:10"));
}

TEST(the_preview_gets_coarser_on_a_slow_phone_and_finer_again) {
    FramePace pace;
    for (int i = 0; i < 100; i++) pace.note(0.06f);
    CHECK_EQ(FramePace::kCoarsest, pace.detail());
    for (int i = 0; i < 3000; i++) pace.note(0.016f);
    CHECK_EQ(1.0f, pace.detail());
    pace.note(9);  // it was paused
    CHECK_EQ(1.0f, pace.detail());
}

TEST(a_thrown_timeline_stops_soon_on_every_phone) {
    const auto thrown = [](float speed, float frame) {
        float time = 0, way = 0;
        for (; speed != 0 && time < 10; time += frame) {
            way += std::abs(speed) * frame;
            speed = slowed(speed, frame);
        }
        return std::pair{time, way};
    };
    const auto [strong, far] = thrown(3000, 1.0f / 120);
    CHECK(strong > 0.35f && strong < 0.6f);
    CHECK(std::abs(thrown(-3000, 1.0f / 30).first - strong) < 0.05f);
    CHECK(thrown(400, 1.0f / 60).second > 20 && far > 400);  // it still glides
}

TEST(a_project_is_safe_when_the_program_goes_out_of_sight) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.app.onPause();  // nothing is left for later: there may be none
    const auto projects = user.device.store.list();
    CHECK_EQ(size_t{1}, projects.size());
    CHECK_EQ(10 * kSecond, projects.front().duration);
    CHECK(files::read(projects.front().cover).has_value());
}

TEST(the_buttons_beside_play_go_from_cut_to_cut) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}, {"content://2", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:20"));
    const Point before{155, 548}, after{237, 548};
    user.tap(after);
    CHECK(user.sees("0:10.0 / 0:20"));
    user.tap(after);
    CHECK(user.sees("0:20.0 / 0:20"));
    user.tap(before);
    CHECK(user.sees("0:10.0 / 0:20"));
}

TEST(a_tap_on_the_head_of_the_playhead_marks_the_moment) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.swipe({300, 650}, {188, 650});
    user.tap(Point{196, 578});
    user.app.onPause();
    fakes::finish(user.app.background());
    timeline::Project saved;
    CHECK(user.device.store.load(user.device.store.list().front().id, saved).ok());
    CHECK_EQ(size_t{1}, saved.markers.size());
    CHECK(!saved.markers.empty() && saved.markers.front() > kSecond);
}

TEST(marks_do_not_lie_over_the_column_with_the_names) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.tap(Point{196, 578});  // a mark at the beginning
    CHECK_EQ(size_t{1}, user.marks().size());
    bool wasNear = false, isGone = false;
    for (int i = 0; i < 60; i++) {
        user.swipe({300, 650}, {288, 650});
        if (user.marks().empty()) isGone = true;
        for (const float x : user.marks()) {
            CHECK(x >= 27);
            if (x < 60) wasNear = true;
        }
    }
    CHECK(wasNear && isGone);
}

TEST(the_bar_of_tools_stays_where_it_was_left) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.tap("Effects");  // far to the right; it adds a clip, whose tools take the place of these
    user.app.onKey(Key::Back);
    user.look();
    CHECK(user.sees("Split"));
    user.app.onKey(Key::Back);
    user.look();
    CHECK(user.sees("Effects") && !user.sees("Media"));
}

TEST(delete_is_always_in_reach) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.tap("Edit");
    CHECK(user.sees("Split"));
    CHECK(user.sees("Delete"));
    user.tap("Delete");
    CHECK(user.sees("0:00.0 / 0:00"));
}

TEST(the_bars_of_the_phone_stay) {
    User user;
    CHECK(user.device.phone.bars);
    user.beginProject();
    CHECK(user.device.phone.bars);
}

TEST(what_another_app_shares_begins_a_project) {
    User user;
    user.beginProject();
    user.device.phone.handed = {{"content://1", "video.mp4"}, {"content://2", "video.mp4"}};
    user.look();
    CHECK(user.waitsFor("0:00.0 / 0:20"));
    CHECK_EQ(size_t{2}, user.device.store.list().size());
    CHECK(user.sees("Project 2"));
}

TEST(a_project_of_a_newer_version_says_what_to_do) {
    User user;
    user.beginProject();
    user.app.goHome();
    user.look();
    const std::string id = user.device.store.list().front().id;
    CHECK(files::write(files::join(files::join(user.device.folder.path(), id), "project.json"), R"({"version": 1000, "name": "Later", "tracks": []})").ok());
    user.app.goHome();
    user.look();
    user.look();
    CHECK(user.sees("Later") && user.sees("Cannot be opened"));
    user.tap("Later");
    CHECK(user.seesMessage());
    CHECK(user.sees("Later"));  // still the list
}

TEST(shared_files_wait_for_the_export) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    std::atomic<bool> goesOn = false;
    user.device.phone.onPublish = [&] {
        while (!goesOn) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    };
    user.tap(Icon::Export);
    user.tap("Export");
    CHECK(user.sees("Exporting") && user.device.phone.asked);
    user.device.phone.handed = {{"content://2", "video.mp4"}};
    user.look();
    user.look();
    CHECK_EQ(size_t{1}, user.device.store.list().size());
    goesOn = true;
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    CHECK_EQ(size_t{2}, user.device.store.list().size());
    CHECK_EQ(std::string("Your movie is ready: Project 1"), user.device.phone.ended);
    CHECK(!user.device.phone.worked.empty());
}

TEST(an_empty_project_is_not_exported) {
    User user;
    user.beginProject();
    user.tap(Icon::Export);
    CHECK(!user.sees("Resolution"));
    CHECK(user.sees("Add a video or a photo first"));
}

TEST(gestures_are_told_apart) {
    Touched touched;
    const Rect area{0, 0, 100, 100};
    touched.map.beginFrame();
    touched.map.onTap(area, [&] { touched.taps++; });
    touched.map.onDrag(area, touched.drag(), Axis::Across);
    touched.map.endFrame();

    Gestures& gestures = touched.gestures;
    gestures.onPointer(PointerAction::Down, {50, 50}, 0);
    gestures.onPointer(PointerAction::Move, {53, 50}, 10);  // a finger trembles
    gestures.onPointer(PointerAction::Up, {53, 50}, 20);
    CHECK_EQ(1, touched.taps);
    CHECK_EQ(0, touched.begins);

    gestures.onPointer(PointerAction::Down, {50, 50}, 100);
    gestures.onPointer(PointerAction::Move, {80, 50}, 110);
    CHECK(gestures.isActive());
    gestures.onPointer(PointerAction::Up, {80, 50}, 120);
    CHECK_EQ(1, touched.taps);
    CHECK_EQ(1, touched.begins);
    CHECK_EQ(1, touched.ends);
    CHECK(!gestures.isActive());

    gestures.onPointer(PointerAction::Down, {50, 50}, 200);
    gestures.onPointer(PointerAction::Move, {50, 80}, 210);  // the wrong way
    gestures.onPointer(PointerAction::Up, {50, 80}, 220);
    CHECK_EQ(1, touched.taps);
    CHECK_EQ(1, touched.begins);
}

TEST(holding_still_begins_another_drag) {
    Touched touched;
    touched.map.beginFrame();
    touched.map.onTap({0, 0, 100, 100}, [&] { touched.taps++; });
    touched.map.onHold({0, 0, 100, 100}, touched.drag());
    touched.map.endFrame();
    touched.gestures.onPointer(PointerAction::Down, {50, 50}, 0);
    touched.gestures.update(100);
    CHECK_EQ(0, touched.begins);
    touched.gestures.update(500);
    CHECK_EQ(1, touched.begins);
    touched.gestures.onPointer(PointerAction::Up, {50, 50}, 600);
    CHECK_EQ(0, touched.taps);
    CHECK_EQ(1, touched.ends);
}

TEST(effects_are_stacked_and_points_moved) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.addStar();
    user.app.onKey(Key::Back);
    user.look();
    user.tap("Points");
    CHECK(user.sees("Edit points"));
    user.app.onKey(Key::Back);
    user.look();
    user.tap("Effects");
    CHECK(user.sees("No effects yet. Tap Add effect to choose one."));
    user.tap("Add effect");
    user.tap("Aura");  // the group
    user.tap("Aura copies");
    CHECK(user.sees("Add effect") && user.sees("Aura copies"));  // in the list, not in its settings
    user.app.onKey(Key::Back);
    user.look();
    user.tap("Effects");
    CHECK(user.sees("Add effect"));  // a single one too
    user.tap("Aura copies");
    for (int i = 0; i < 8 && !user.sees("Whole clip"); i++) user.swipe({196, 780}, {196, 700});
    CHECK(user.sees("Whole clip"));
    user.app.onKey(Key::Back);
    user.look();
    user.app.onKey(Key::Back);
    user.look();
    user.app.onPause();
    fakes::finish(user.app.background());
    timeline::Project saved;
    CHECK(user.device.store.load(user.device.store.list().front().id, saved).ok());
    const timeline::Clip* star = nullptr;
    for (const timeline::Track& track : saved.tracks) {
        for (const timeline::Clip& clip : track.clips) {
            if (clip.as<timeline::ShapeContent>() != nullptr) star = &clip;
        }
    }
    CHECK(star != nullptr && star->look.effects.size() == 1);
    CHECK(star != nullptr && star->as<timeline::ShapeContent>()->path.size() == 1 && star->as<timeline::ShapeContent>()->path[0].nodes.size() == 10);
}

TEST(points_are_walked_locked_and_drawn_without_a_magnifier) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.addStar();
    user.app.onKey(Key::Back);
    user.look();
    user.tap("Points");
    CHECK(user.sees("1 of 10"));
    const Point walk = user.placeOf("1 of 10");
    user.tap(Point{walk.x + 62, walk.y});
    CHECK(user.sees("2 of 10"));
    user.tap(Point{walk.x - 62, walk.y});
    user.tap(Point{walk.x - 62, walk.y});
    CHECK(user.sees("10 of 10"));
    // On the right: the lock, the magnet and the magnifier.
    storage::PreferencesFile& preferences = user.app.tools().preferences;
    user.tap(Point{358, walk.y});
    CHECK(!preferences.get().pointLens);
    user.tap(Point{314, walk.y});
    CHECK(preferences.get().pointSnapping);
    user.tap(Point{270, walk.y});
    CHECK(preferences.get().pointLock);
}

TEST(a_clip_is_moved_on_a_pad_and_by_typed_values) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.addStar();
    user.app.onKey(Key::Back);
    user.look();
    user.tap("Transform");
    const auto place = [&user] {
        user.app.onPause();
        fakes::finish(user.app.background());
        timeline::Project read;
        CHECK(user.device.store.load(user.device.store.list().front().id, read).ok());
        return read.tracks[1].clips[0].look.transform;
    };
    CHECK(user.sees("Move") && user.sees("Skew") && user.sees("Swipe to move"));
    const Point pad{user.placeOf("Swipe to move").x, user.placeOf("Swipe to move").y - 40};
    user.swipe(pad, {pad.x + 60, pad.y});
    CHECK(place().x.base() > 0.05f && place().y.base() == 0);  // down it stayed on the line in the middle
    const Point down = user.placeOf("Position Y");
    user.tap(Point{down.x, down.y + 26});
    CHECK(user.sees("Set"));
    user.app.onKey(Key::Backspace);
    user.app.onKey(Key::Backspace);
    user.app.onText("25");
    user.look();
    user.tap("Set");
    CHECK(user.sees("+25%"));
    user.tap(Icon::CenterDown);
    CHECK(!user.sees("+25%") && place().y.base() == 0 && place().x.base() > 0.05f);
    user.tap(Icon::Reset);
    CHECK_EQ(0.0f, place().x.base());

    // Only along one axis.
    user.tap("Free");
    CHECK(user.sees("Only X"));
    user.swipe(pad, {pad.x + 60, pad.y + 60});
    CHECK(place().x.base() > 0.05f && place().y.base() == 0);
    const float quick = place().x.base();
    user.tap(Icon::Reset);
    user.tap("Fine");
    user.tap("Snap");
    user.swipe(pad, {pad.x + 60, pad.y + 60});
    CHECK(std::fabs(place().x.base() - quick / 5) < 0.01f);
    user.tap("Fine");

    user.tap("Scale");
    const Point size = user.placeOf("Swipe up or right to enlarge");
    user.swipe({size.x - 40, size.y - 40}, {size.x + 15, size.y - 40});
    CHECK(place().scale.base() > 1.3f && place().stretchX.base() == 1);
    user.tap("Linked");
    user.swipe({size.x - 40, size.y - 40}, {size.x + 15, size.y - 40});
    CHECK(place().stretchX.base() > 1.3f && place().stretchY.base() == 1);
    user.tap("Fill");
    CHECK_EQ(0.0f, place().x.base());

    user.tap("Rotate");
    user.tap("+90°");
    CHECK_EQ(90.0f, place().rotation.base());
    // Over the value itself.
    const Point value = user.placeOf("90°");
    user.swipe(value, {value.x + 40, value.y});
    CHECK(std::fabs(place().rotation.base() - 110) < 1);

    user.tap("Skew");
    const Point skew = user.placeOf("Swipe to skew");
    user.swipe({skew.x - 40, skew.y - 40}, {skew.x, skew.y - 40});
    CHECK(place().slantX.base() > 15 && place().slantY.base() == 0);

    user.tap("Look");
    CHECK(user.sees("Opacity"));
    user.tap("Reset everything");
    CHECK(place() == timeline::Transform{});
}

TEST(typed_values_are_understood) {
    const timeline::Clip clip = timeline::Clip{};
    const PropertyView across(timeline::property("x"), clip), turn(timeline::property("rotation"), clip), scale(timeline::property("scale"), clip);
    CHECK_EQ(0.35f, *across.parsed("35"));
    CHECK_EQ(-0.125f, *across.parsed("-12,5%"));
    CHECK_EQ(2.0f, *across.parsed("900"));
    CHECK_EQ(std::string("+12.5%"), across.exact(0.125f));
    CHECK_EQ(std::string("-7%"), across.exact(-0.07f));
    CHECK_EQ(std::string("22.5°"), turn.exact(22.5f));
    CHECK_EQ(45.0f, *turn.parsed("45°"));
    CHECK_EQ(1.5f, *scale.parsed("150"));
    CHECK(!across.parsed("a lot") && !across.parsed("nan") && !across.parsed(""));
}

TEST(a_typed_value_is_read_as_it_is_shown) {
    CHECK(Reading("35%").parse("40") == std::optional(0.4f));
    CHECK(Reading("35%").parse("12,5 %") == std::optional(0.125f));
    CHECK(Reading("120\u00B0").parse("-90") == std::optional(-90.0f));
    CHECK(Reading("0:00.5").parse("0:01.5") == std::optional(1.5f));
    CHECK(partOf(0.03f, 0.06f).text == "50%" && partOf(0.03f, 0.06f).parse("100") == std::optional(0.06f));
    CHECK(!Reading("35%").parse("much") && !Reading("35%").parse("nan"));
}

TEST(the_value_of_a_slider_can_be_typed) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    const auto type = [&](const std::string& old, const std::string& value) {
        user.tap(old);
        CHECK(user.sees("Set"));
        for (size_t i = 0; i < old.size(); i++) user.app.onKey(Key::Backspace);
        user.app.onText(value);
        user.app.onKey(Key::Enter);
        user.look();
    };
    user.tap("Edit");
    user.tap("Speed");
    type("1.00x", "2,5");
    CHECK(user.sees("2.50x"));
    type("2.50x", "1000");  // no further than the slider goes
    CHECK(user.sees("8.00x"));
    user.app.onKey(Key::Undo);
    user.look();
    CHECK(user.sees("2.50x"));  // one step
    user.app.onKey(Key::Back);
    user.look();
    user.tap("Volume");
    type("100%", "37");
    CHECK(user.sees("37%"));
}

TEST(every_theme_can_be_read) {
    // As the web tells how far two colors are apart: 4.5 is enough for text.
    const auto light = [](Color c) {
        const auto part = [](uint8_t v) {
            const float x = static_cast<float>(v) / 255;
            return x <= 0.04045f ? x / 12.92f : std::pow((x + 0.055f) / 1.055f, 2.4f);
        };
        return 0.2126f * part(c.r) + 0.7152f * part(c.g) + 0.0722f * part(c.b);
    };
    const auto apart = [&](Color a, Color b) { return (std::max(light(a), light(b)) + 0.05f) / (std::min(light(a), light(b)) + 0.05f); };
    std::vector<ThemeEntry> themes;
    for (const ThemeFamily& family : kThemeFamilies) themes.insert(themes.end(), family.themes.begin(), family.themes.end());
    CHECK_EQ(size_t{54}, themes.size());
    for (const ThemeEntry& theme : themes) {
        const Palette& look = theme.palette;
        for (const Color back : {look.background, look.surface, look.raised}) CHECK(apart(look.text, back) >= 7);
        CHECK(apart(look.muted, look.surface) >= 4.5f && apart(look.onAccent, look.accent) >= 4.5f && apart(look.accent, look.surface) >= 3 && apart(look.danger, look.surface) >= 3);
        CHECK(theme::named(theme.id, true).accent == look.accent && theme::named(theme.id, true).background == look.background);
        CHECK_EQ(1, std::count_if(themes.begin(), themes.end(), [&](const ThemeEntry& other) { return other.id == theme.id; }));
    }
    CHECK(&theme::named("", false) == &theme::named("gone", false));
}

TEST(empty_sections_of_the_timeline_invite) {
    User user;
    user.beginProject();
    CHECK(!user.sees("Add a text"));  // first something to see
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    CHECK(user.sees("Add an overlay") && user.sees("Add sound"));
    user.tap("Add a text");  // the words only tell, so that a finger on its way adds nothing
    CHECK(!user.app.wantsKeyboard() && user.sees("Add a text"));
    user.tapIconBeside("Add a text", Icon::Add);
    CHECK(user.app.wantsKeyboard());
    user.app.onKey(Key::Back);
    user.look();
    user.app.onKey(Key::Back);
    user.look();
    CHECK(!user.sees("Add a text") && user.sees("Add an overlay"));
}

TEST(the_beat_becomes_marks) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.tap("Auto beat");
    CHECK(user.sees("Every bar") && user.sees("Cut at marks"));
    user.tap("Cut at marks");
    CHECK(user.seesMessage());  // there are none yet
    user.tap("Find the beat");
    CHECK(user.waitsFor("Every beat"));  // a plain tone has no beat, and nothing breaks
}

TEST(an_effect_gets_a_rhythm) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.addStar();
    user.app.onKey(Key::Back);
    user.look();
    user.tap("Effects");
    user.tap("Add effect");
    user.tap("Zoom punch");
    user.tap("Zoom punch");
    const auto lookDown = [&](const std::string& text) {
        for (int i = 0; i < 8 && !user.sees(text); i++) user.swipe({196, 780}, {196, 700});
        return user.sees(text);
    };
    CHECK(lookDown("My points"));
    CHECK(lookDown("Find the beat"));
    user.tap("My points");
    CHECK(lookDown("Point here"));
    user.tap("Point here");
    CHECK(user.sees("Remove this point"));
    user.tap("Remove this point");
    CHECK(user.sees("Point here"));
}

TEST(a_project_is_exported_from_its_menu) {
    User user;
    user.beginProject();
    for (int i = 0; i < 3 && !user.sees("Continue"); i++) {
        user.app.onKey(Key::Back);
        user.look();
    }
    user.tap(Icon::More);
    CHECK(user.sees("Duplicate"));
    user.tap("Export project");
    CHECK(user.waitsFor("Share"));
}

TEST(a_project_is_taken_along_and_opened_again) {
    User user;
    user.beginProject();
    user.tap("Utilities");
    user.tap("Export project");
    CHECK(user.waitsFor("Share"));
    user.tap("Share");
    const std::string package = user.device.phone.shared;
    CHECK(package.ends_with("Project 1.kortavo"));

    user.app.onKey(Key::Back);
    user.look();
    for (int i = 0; i < 3 && !user.sees("Continue"); i++) {
        user.app.onKey(Key::Back);
        user.look();
    }
    user.device.phone.choice = {{files::read(package).value_or(""), "Project 1.kortavo"}};  // a copy brings the contents
    user.tap(Point{368, 28});  // the button at the top
    CHECK(user.waitsFor("The project is here, with all its files"));
    CHECK_EQ(size_t{2}, user.device.store.list().size());

    user.device.phone.choice = {{"no project", "notes.txt"}};
    user.tap(Point{368, 28});  // the button at the top
    CHECK(user.waitsFor("This is not a Kortavo project"));
    CHECK_EQ(size_t{2}, user.device.store.list().size());
}

TEST(a_template_begins_a_movie_with_other_videos_and_texts) {
    User user;
    for (const std::string name : {"other.mp4", "mine.mp4", "yours.mp4"}) user.device.library.files[name] = samples::video(name);
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}, {"content://2", "other.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:20"));
    user.tap("Text");
    user.app.onText("Hello");
    user.look();
    for (int i = 0; i < 6 && !user.sees("Continue"); i++) {
        user.app.onKey(Key::Back);
        user.look();
    }
    const std::string first = user.device.store.list().front().id;
    timeline::Project before;
    CHECK(user.device.store.load(first, before).ok());

    user.tap(Icon::More);
    user.tap("Save template");
    user.tap("Save");
    for (int i = 0; i < 3000 && user.device.templates.list().empty(); i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        user.look();
    }
    fakes::finish(user.app.worker());
    CHECK_EQ(size_t{1}, user.device.templates.list().size());
    user.look();
    user.openStarts();
    user.tap("From a template");
    CHECK(user.sees("Templates"));
    user.tap("Project 1");
    CHECK(user.waitsFor("Swap media"));
    CHECK(user.sees("Hello") && user.sees("10.0 s"));
    CHECK_EQ(size_t{2}, user.device.store.list().size());

    user.device.phone.choice = {{"content://3", "mine.mp4"}, {"content://4", "yours.mp4"}, {"content://5", "too many.mp4"}};
    user.tap("Choose all");
    CHECK(user.sees("Choose in order"));
    user.tap("Choose files");
    fakes::finish(user.app.worker());
    user.look();
    CHECK(user.waitsFor("Swap media"));  // back again, without a tap
    user.tap("Hello");
    CHECK(user.app.wantsKeyboard());
    user.app.onText(" you");
    user.look();
    user.app.onKey(Key::Back);
    user.look();
    CHECK(user.sees("Hello you") && !user.app.wantsKeyboard());
    user.app.onPause();

    timeline::Project after, untouched;
    const std::vector<storage::ProjectSummary> all = user.device.store.list();
    const std::string made = all[0].id == first ? all[1].id : all[0].id;
    CHECK(user.device.store.load(made, after).ok() && user.device.store.load(first, untouched).ok());
    CHECK(untouched == before);
    CHECK_EQ(before.duration(), after.duration());
    CHECK_EQ(std::string("mine.mp4"), after.asset(after.main().clips[0].as<timeline::MediaContent>()->asset)->name);
    CHECK_EQ(std::string("yours.mp4"), after.asset(after.main().clips[1].as<timeline::MediaContent>()->asset)->name);
}

TEST(a_font_is_imported_for_every_project) {
    User user;
    user.beginProject();
    user.tap("Text");
    user.tap("Font");
    user.tap("Imported");
    CHECK(!user.sees("Lobster"));
    user.device.phone.choice = {{files::read(KORTAVO_SOURCES "/../fonts/Lobster.ttf").value_or(""), "file.ttf"}};  // a copy brings the contents
    user.tap("Import");
    fakes::finish(user.app.worker());
    user.look();  // the font may be seen while the work still covers the screen
    CHECK(user.waitsFor("Lobster"));
    const std::string id = user.device.fonts.all().front().id;
    user.app.onPause();
    timeline::Project project;
    CHECK(user.device.store.load(user.device.store.list().front().id, project).ok());
    CHECK(storage::userFontsOf(project).contains(id));

    user.device.phone.choice = {{"no font", "notes.txt"}};
    user.tap("Import");
    CHECK(user.waitsFor("notes.txt: This is not a TTF or OTF font"));
    user.tap(Icon::More);
    user.tap("Delete");
    user.look();
    CHECK(!user.sees("Lobster") && user.device.fonts.all().empty());
}

TEST(a_scene_is_made_with_a_body_and_a_camera) {
    User user;
    user.beginProject();
    user.tap("3D");
    user.tap("Ball");
    CHECK(user.sees("Let it turn"));
    user.tap("Cube");
    const auto project = [&user] {
        user.app.onPause();
        fakes::finish(user.app.background());
        timeline::Project read;
        CHECK(user.device.store.load(user.device.store.list().front().id, read).ok());
        return read;
    };
    const auto* body = project().tracks[1].clips[0].as<timeline::ModelContent>();
    CHECK(body != nullptr);
    user.app.onKey(Key::Back);
    user.look();
    user.app.onKey(Key::Back);
    user.look();
    user.tap("Camera");
    CHECK(user.sees("Fly") && user.sees("Look"));
    user.tap("Moves");
    user.tap("Swing");
    timeline::Project made = project();
    const auto camera = std::find_if(made.tracks.begin(), made.tracks.end(), [](const auto& track) { return track.kind == timeline::TrackKind::Effect; });
    CHECK(camera != made.tracks.end() && camera->clips.size() == 1);
    if (camera == made.tracks.end()) return;
    const auto* content = camera->clips[0].as<timeline::CameraContent>();
    CHECK(content != nullptr && content->orbitY.keys().size() == 2);
}

TEST(the_camera_flies_and_clips_are_put_into_the_scene) {
    User user;
    timeline::Project project;
    edit::insertIntoMain(project, edit::addAsset(project, samples::video()), 0);
    const auto star = edit::addClip(project, timeline::ShapeContent{}, 0, 5 * kSecond);
    const auto camera = edit::addClip(project, timeline::CameraContent{}, 0, 5 * kSecond);
    std::string id;
    CHECK(user.device.store.create(project, id).ok());
    user.app.openProject(id);
    user.look();
    const auto saved = [&] {
        user.app.onPause();
        fakes::finish(user.app.background());
        timeline::Project read;
        CHECK(user.device.store.load(id, read).ok());
        return read;
    };
    const auto cameraNow = [&](const timeline::Project& in) { return *in.clip(camera)->as<timeline::CameraContent>(); };
    const auto dragOn = [&user](const std::string& name, Point way) {
        const Point at = user.placeOf(name);
        user.swipe({at.x, at.y - 40}, {at.x + way.x, at.y - 40 + way.y});
    };
    user.tap("Camera");  // on the timeline
    user.tap(Point{308, 815});  // its tool, which has the same name
    dragOn("Look", {50, 0});
    dragOn("Fly", {0, -50});  // ahead, where it looks now: also to the right
    timeline::CameraContent now = cameraNow(saved());
    CHECK(now.lookY.base() > 10 && now.x.base() > 0.05f && now.depth.base() > 0.3f && now.y.base() == 0);
    user.tap("Camera axes");
    user.tap("X");
    const float depth = now.depth.base(), x = now.x.base();
    dragOn("Only X", {40, -40});
    now = cameraNow(saved());
    CHECK(now.x.base() > x + 0.3f);
    CHECK_EQ(depth, now.depth.base());
    user.tap("Map");
    CHECK(user.sees("Above") && user.sees("See all"));
    user.app.onKey(Key::Back);
    user.look();
    user.app.onKey(Key::Back);
    user.look();

    user.tap(Point{196, 240});  // the star, in the middle of the movie
    user.tap("3D space");
    user.tap("Bring here");
    const timeline::Project there = saved();
    const timeline::Transform& at = there.clip(star)->look.transform;
    CHECK(at.tiltY.base() != 0 || at.z.base() != 0);
}

TEST(the_camera_flies_lifts_and_looks_at_once) {
    Pilot pilot;
    pilot.user.tap("Camera axes");  // those of the world, so that looking does not bend the way
    pilot.down(kThumb, "Fly");
    pilot.move(kThumb, {0, -20});
    pilot.down(kFinger, "Look");
    pilot.move(kFinger, {20, 0});
    pilot.move(kThumb, {10, -20});
    pilot.down(kOther, "Lift");
    pilot.move(kOther, {0, 30});
    pilot.move(kFinger, {5, 0});
    pilot.move(kThumb, {0, -10});
    const timeline::CameraContent now = pilot.saved();
    CHECK(isNear(0.5f, now.depth.base()) && isNear(0.1f, now.x.base()));
    CHECK(isNear(0.3f, now.y.base()));
    CHECK(isNear(10, now.lookY.base()) && isNear(0, now.lookX.base()));
}

TEST(what_several_fingers_do_to_the_camera_is_one_step_to_undo) {
    Pilot pilot;
    pilot.down(kThumb, "Fly");
    pilot.move(kThumb, {0, -20});
    pilot.down(kFinger, "Look");
    pilot.move(kFinger, {20, 0});
    pilot.up(kThumb);
    pilot.move(kFinger, {20, 0});
    pilot.down(kThumb, "Fly");  // again, while the other goes on
    pilot.move(kThumb, {0, -20});
    pilot.up(kFinger);
    pilot.move(kThumb, {0, -20});
    pilot.up(kThumb);
    pilot.user.app.onKey(Key::Undo);
    const timeline::CameraContent before = pilot.saved();
    CHECK(before == timeline::CameraContent{});
    pilot.user.app.onKey(Key::Redo);
    const timeline::CameraContent after = pilot.saved();
    CHECK(isNear(16, after.lookY.base()) && after.depth.base() > 0.5f);
}

TEST(the_camera_flies_where_it_looks_while_it_turns) {
    Pilot pilot;
    pilot.down(kThumb, "Fly");
    pilot.move(kThumb, {0, -50});
    pilot.down(kFinger, "Look");
    pilot.move(kFinger, {225, 0});  // a quarter of a turn
    pilot.move(kThumb, {0, -50});
    const timeline::CameraContent now = pilot.saved();
    CHECK(isNear(90, now.lookY.base()));
    CHECK(isNear(0.5f, now.depth.base()) && isNear(0.5f, now.x.base()));
}

TEST(a_finger_on_the_movie_looks_around_while_another_flies) {
    Pilot pilot;
    pilot.user.tap("Camera axes");
    pilot.down(kThumb, "Fly");
    pilot.move(kThumb, {0, -20});
    pilot.down(kFinger, Point{196, 240});
    pilot.move(kFinger, {-40, 0});
    pilot.move(kThumb, {0, -20});
    const timeline::CameraContent now = pilot.saved();
    CHECK(isNear(0.4f, now.depth.base()) && now.lookY.base() > 1);
}

TEST(a_second_finger_that_only_taps_does_not_end_the_flight) {
    Pilot pilot;
    pilot.down(kThumb, "Fly");
    pilot.move(kThumb, {0, -20});
    pilot.down(kFinger, Point{196, 240});  // alone it would leave the camera
    pilot.up(kFinger);
    CHECK(pilot.user.sees("Lift"));
    pilot.move(kThumb, {0, -20});
    pilot.down(kFinger, Point{196, 240});
    pilot.up(kThumb);
    pilot.down(kThumb, "Fly");
    pilot.up(kFinger);  // nor the one that came first
    CHECK(pilot.user.sees("Lift"));
    pilot.move(kThumb, {0, -20});
    CHECK(isNear(0.6f, pilot.saved().depth.base()));
}

TEST(two_fingers_on_the_movie_still_fly_along) {
    Pilot pilot;
    pilot.down(kThumb, Point{150, 240});
    pilot.down(kFinger, Point{240, 240});
    pilot.move(kFinger, {60, 0});
    const timeline::CameraContent now = pilot.saved();
    CHECK(now.depth.base() > 0.1f);
    CHECK_EQ(0.0f, now.lookY.base());
}

TEST(a_camera_with_keyframes_gets_one_for_all_that_several_fingers_do) {
    Pilot pilot([](timeline::Clip& clip) {
        auto& content = *clip.as<timeline::CameraContent>();
        for (timeline::Animated* number : {&content.x, &content.y, &content.depth, &content.lookX, &content.lookY}) number->addKey({4 * kSecond, 0});
    });
    pilot.user.tap("Camera axes");
    pilot.down(kThumb, "Fly");
    pilot.down(kFinger, "Look");
    pilot.move(kThumb, {0, -30});
    pilot.move(kFinger, {30, 0});
    pilot.move(kThumb, {0, -10});
    const timeline::CameraContent now = pilot.saved();
    CHECK(now.depth.keys().size() == 2 && now.lookY.keys().size() == 2);
    CHECK(isNear(0.4f, now.depth.at(0)) && isNear(0, now.depth.at(4 * kSecond)));
    CHECK(isNear(12, now.lookY.at(0)) && isNear(0, now.lookY.at(4 * kSecond)));
}

// A change there goes to that keyframe, so reading it back would give another value each time.
TEST(the_camera_follows_the_finger_right_beside_a_keyframe) {
    Pilot pilot([](timeline::Clip& clip) {
        auto& content = *clip.as<timeline::CameraContent>();
        for (timeline::Animated* number : {&content.x, &content.y, &content.depth, &content.lookX, &content.lookY}) {
            number->addKey({0, 0});
            number->addKey({kSecond / 2, 0});
        }
        content.lookX.set(0, 30);
    });
    pilot.user.press(Key::Right);
    const Micros at = kSecond / 30;
    const float before = pilot.saved().lookX.at(at);
    pilot.down(kThumb, "Look");
    for (int i = 0; i < 100; i++) pilot.move(kThumb, {1, i % 2 == 0 ? 1.0f : -1.0f});
    const timeline::CameraContent now = pilot.saved();
    CHECK(now.lookY.at(0) > 35 && now.lookY.at(0) <= 40.5f);
    CHECK(now.lookX.at(at) > before - 3);
}

TEST(a_finger_that_goes_too_far_and_back_leaves_the_camera_as_it_was) {
    Pilot pilot;
    pilot.down(kThumb, "Look");
    pilot.move(kThumb, {0, 300});
    pilot.down(kFinger, "Fly");
    pilot.move(kFinger, {20, 0});
    pilot.move(kThumb, {0, -300});
    const timeline::CameraContent now = pilot.saved();
    CHECK(isNear(0, now.lookX.base()));
    CHECK(isNear(0.2f, now.x.base()));
}

TEST(a_finger_still_on_a_pad_that_was_closed_flies_nothing) {
    Pilot pilot;
    pilot.down(kThumb, "Fly");
    pilot.user.press(Key::Back);
    pilot.user.press(Key::Back);
    CHECK(!pilot.user.sees("Lift"));
    pilot.move(kThumb, {0, -20});
    pilot.move(kThumb, {0, -20});
    pilot.up(kThumb);
    CHECK(!pilot.user.app.isTouched());
}

TEST(no_number_of_fingers_moves_a_locked_camera) {
    Pilot pilot([](timeline::Clip& clip) { clip.locked = true; });
    pilot.down(kThumb, "Fly");
    pilot.down(kFinger, "Look");
    pilot.move(kThumb, {0, -30});
    CHECK(pilot.user.seesMessage());
    pilot.move(kFinger, {30, 0});
    CHECK(pilot.saved() == timeline::CameraContent{});
}

TEST(all_fingers_are_forgotten_when_the_program_is_left) {
    Pilot pilot;
    pilot.down(kThumb, "Fly");
    pilot.move(kThumb, {0, -20});
    pilot.down(kFinger, "Look");
    pilot.move(kFinger, {20, 0});
    const timeline::CameraContent left = pilot.saved();
    CHECK(!pilot.user.app.isTouched());
    pilot.move(kThumb, {0, -20});  // still on the screen, for the phone
    pilot.up(kThumb);
    pilot.up(kFinger);
    CHECK(pilot.saved() == left);
    pilot.down(kFinger, "Look");  // and the next one is a finger like any other
    pilot.move(kFinger, {20, 0});
    CHECK(pilot.saved().lookY.base() > left.lookY.base() + 7);
}

TEST(nothing_several_fingers_do_breaks_a_scene) {
    for (unsigned seed = 1; seed <= 6; seed++) {
        std::mt19937 random(seed);
        const auto within = [&random](int from, int to) { return static_cast<float>(from + static_cast<int>(random() % static_cast<unsigned>(to - from))); };
        Pilot pilot;
        std::array<bool, 4> isDown{};
        const auto lift = [&](size_t i) {
            pilot.up(static_cast<Pointer>(i + 1));
            isDown[i] = false;
        };
        for (int i = 0; i < 400; i++) {
            const size_t which = random() % isDown.size();
            const auto finger = static_cast<Pointer>(which + 1);
            if (!isDown[which]) {
                // Mostly where the pads are.
                pilot.down(finger, Point{within(5, 387), random() % 3 == 0 ? within(60, 825) : within(540, 680)});
                isDown[which] = true;
            } else if (random() % 6 == 0) {
                lift(which);
            } else {
                pilot.move(finger, {within(-40, 40), within(-40, 40)});
            }
            if (i % 97 == 96) {
                pilot.user.app.onPause();
                isDown = {};
            }
        }
        for (size_t i = 0; i < isDown.size(); i++) lift(i);
        CHECK(!pilot.user.app.isTouched());
        pilot.user.app.onPause();
        fakes::finish(pilot.user.app.background());
    }
}

TEST(the_way_of_the_camera_is_bent_and_gets_its_speed) {
    User user;
    timeline::Project project;
    edit::insertIntoMain(project, edit::addAsset(project, samples::video()), 0);
    timeline::CameraContent content;
    for (int i = 0; i < 4; i++) {
        content.x.addKey({i * kSecond, i % 2 == 0 ? 0.0f : 1.0f, {}});
        content.depth.addKey({i * kSecond, static_cast<float>(i), {}});
    }
    const auto camera = edit::addClip(project, content, 0, 5 * kSecond);
    std::string id;
    CHECK(user.device.store.create(project, id).ok());
    user.app.openProject(id);
    user.look();
    const auto now = [&] { return *user.saved().clip(camera)->as<timeline::CameraContent>(); };
    user.tap("Camera");
    user.tap(Point{308, 815});
    user.tap(Icon::Smooth);
    CHECK(user.sees("Path and speed"));
    user.tap("Linear");  // only from the first keyframe to the second
    CHECK(now().x.keys()[0].easing == timeline::easingNamed("linear") && now().x.keys()[1].easing == timeline::Easing{});
    user.tap("All keyframes");
    user.tap("Curved path");
    user.tap("Flow");
    const timeline::CameraContent flowing = now();
    for (const timeline::Keyframe& key : flowing.depth.keys()) CHECK(key.easing == timeline::easingNamed("glide") && key.bend.turn == timeline::Bend::Turn::Round);
    user.app.onKey(Key::Back);
    user.look();
    user.tap("Map");
    // The handle at the first keyframe, beside the camera: the largest of the dots in that color.
    Rect knob;
    for (const auto& [rect, ink] : user.fills()) {
        if (ink == color::key && rect.w == rect.h && rect.w > knob.w) knob = rect;
    }
    CHECK(knob.w > 0);
    user.swipe(knob.center(), {knob.center().x - 60, knob.center().y});
    CHECK(now().x.keys()[0].bend.turn == timeline::Bend::Turn::Free && now().x.keys()[0].bend.out < 0);
    CHECK_EQ(0.0f, now().x.keys()[0].value);
}

TEST(the_app_keeps_to_sixty_frames_when_asked) {
    const auto framesIn = [](uint64_t screenHz) {
        FrameLimit limit;
        const uint64_t refresh = 1'000'000'000 / screenHz, second = 1'000'000'000;
        uint64_t now = second;
        int frames = 0;
        while (now < 3 * second) {
            now += limit.waitFrom(now);
            now = (now / refresh + 1) * refresh;  // the picture waits for its turn on the screen
            frames++;
        }
        return frames / 2;
    };
    CHECK(framesIn(60) >= 59 && framesIn(60) <= 61);
    CHECK(framesIn(90) >= 57 && framesIn(90) <= 61);
    CHECK(framesIn(120) >= 57 && framesIn(120) <= 61);
    CHECK(framesIn(30) >= 29);  // a slow one is not made slower
}

TEST(movements_are_shown_whole_or_not_at_all) {
    fakes::FakeGraphics graphics;
    engine::Samples samples(graphics, {});
    CHECK(samples.film(engine::SampleKind::Entrance, "pop") == nullptr);
    std::shared_ptr<const engine::Samples::Film> film;
    for (int i = 0; i < 500 && !film; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        film = samples.film(engine::SampleKind::Entrance, "pop");
    }
    CHECK(film && film->size() == static_cast<size_t>(engine::Samples::kMoments));
    // Many others do not take it away while it is looked at.
    for (int i = 0; i < 100; i++) (void)samples.film(engine::SampleKind::Loop, "loop" + std::to_string(i));
    CHECK(samples.film(engine::SampleKind::Entrance, "pop") == film);
}

TEST(only_samples_that_are_seen_are_painted) {
    using engine::SampleKind;
    fakes::FakeGraphics graphics;
    engine::Samples samples(graphics, {});
    const auto waitFor = [&](const char* id) {
        for (int i = 0; i < 500 && !samples.film(SampleKind::Loop, id); i++) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        return samples.film(SampleKind::Loop, id) != nullptr;
    };
    CHECK(waitFor("here"));
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    CHECK_EQ(engine::Samples::kMoments, graphics.small.load());
    // With little memory, what is on the screen stays.
    CHECK(waitFor("other"));
    std::this_thread::sleep_for(std::chrono::milliseconds(700));
    const auto here = samples.film(SampleKind::Loop, "here");
    samples.forgetUnseen();
    CHECK(samples.film(SampleKind::Loop, "here") == here);
    CHECK(samples.film(SampleKind::Loop, "other") == nullptr);
}

TEST(samples_are_of_the_media_that_is_there_now) {
    for (const char* tool : {"Effects", "Filters"}) {
        User user;
        user.beginProject();
        const auto import = [&](const char* name) {
            user.device.phone.choice = {{std::string("content://") + name, "video.mp4"}};
            user.importMedia();
            CHECK(user.waitsFor("0:00.0 / 0:10"));
        };
        const auto openSamples = [&] {
            user.tap("Edit");
            user.tap(tool);
            if (user.sees("Add effect")) user.tap("Add effect");
        };
        import("car");
        openSamples();
        const auto ofCar = user.samples();
        CHECK(!ofCar.empty());
        for (int i = 0; i < 3 && !user.sees("Delete"); i++) {
            user.app.onKey(Key::Back);
            user.look();
        }
        user.tap("Delete");
        import("boat");
        openSamples();
        const auto ofBoat = user.samples();
        CHECK_EQ(ofCar.size(), ofBoat.size());
        for (const auto& sample : ofBoat) CHECK(std::find(ofCar.begin(), ofCar.end(), sample) == ofCar.end());
    }
}

TEST(samples_come_while_a_movie_plays_and_leave_it_room) {
    using engine::SampleKind;
    fakes::FakeGraphics graphics;
    engine::Samples samples(graphics, {});
    samples.setGentle(true);
    const std::vector<std::string> ids{"a", "b", "c", "d"};
    const auto began = std::chrono::steady_clock::now();
    bool allStillFirst = false;
    size_t whole = 0;
    for (int i = 0; i < 3000 && whole < ids.size(); i++) {
        size_t there = 0;
        whole = 0;
        for (const std::string& id : ids) {
            const auto film = samples.film(SampleKind::Loop, id);
            there += film != nullptr;
            whole += film && film->size() == static_cast<size_t>(engine::Samples::kMoments);
        }
        allStillFirst = allStillFirst || (there == ids.size() && whole == 0);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    CHECK_EQ(ids.size(), whole);
    CHECK(allStillFirst);
    // It rested after each picture.
    CHECK(std::chrono::steady_clock::now() - began > std::chrono::milliseconds(15) * (ids.size() * engine::Samples::kMoments));
    // Once it stands still there are no rests, not even the one that had begun.
    samples.setGentle(false);
    CHECK(samples.film(SampleKind::Loop, "e") == nullptr);
    std::shared_ptr<const engine::Samples::Film> film;
    for (int i = 0; i < 500 && !film; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        film = samples.film(SampleKind::Loop, "e");
    }
    CHECK(film && film->size() == static_cast<size_t>(engine::Samples::kMoments));
}

TEST(previews_of_movements_rest_and_do_not_begin_together) {
    int still = 0, together = 0;
    for (int i = 0; i < 360; i++) {
        const double seconds = i * 0.07 + 0.01;
        still += momentAt(seconds, 0, false, false) == engine::Samples::kMoments - 1;
        together += momentAt(seconds, 0, false, false) == 0 && momentAt(seconds, 1, false, false) == 0;
    }
    CHECK(still > 180);
    CHECK_EQ(0, together);
}

TEST(nothing_is_chosen_for_the_user) {
    User user;
    user.beginProject();
    for (const char* tool : {"Effects", "Filters"}) {
        user.tap(tool);
        user.app.onKey(Key::Back);
        user.look();
        user.app.onKey(Key::Back);  // nothing is selected: the tools for the movie
        user.look();
    }
    user.app.onPause();
    fakes::finish(user.app.background());
    timeline::Project saved;
    CHECK(user.device.store.load(user.device.store.list().front().id, saved).ok());
    int layers = 0;
    timeline::forEachClip(saved.tracks, [&](const timeline::Clip& clip) {
        layers++;
        CHECK(clip.look.effects.empty() && clip.look.filter.id.empty());
    });
    CHECK_EQ(2, layers);
}

TEST(any_color_is_found_in_a_panel_of_its_own) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.tap(Icon::Settings);
    user.tap("Format");
    CHECK(user.sees("Blurred"));
    const Point wheel{30, user.placeOf("Blurred").y + 44};
    user.tap(wheel);
    CHECK(user.sees("Color") && user.sees("#000000") && user.sees("RGB"));
    // A finger that goes on is one step to undo, and undo leads back to where the color belongs.
    user.swipe({60, user.placeOf("Color").y + 160}, {380, user.placeOf("Color").y + 80});
    CHECK(!user.sees("#000000"));
    user.app.onKey(Key::Undo);
    user.look();
    CHECK(user.sees("Blurred") && !user.sees("RGB"));
    user.tap(wheel);
    CHECK(user.sees("#000000"));
    user.tap("RGB");
    CHECK(user.sees("HSV"));
    // The pipette goes with the first way back, the panel with the second.
    user.tap(Icon::Pipette);
    CHECK(user.sees("Touch a color in the picture") && user.sees(Icon::Close));
    user.app.onKey(Key::Back);
    user.look();
    CHECK(user.sees(Icon::Pipette));
    user.app.onKey(Key::Back);
    user.look();
    CHECK(user.sees("Blurred"));
}

TEST(a_green_screen_takes_its_colors_from_the_picture) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.tap("Edit");
    for (int i = 0; i < 20 && !(user.sees("Mask") && user.sees("Blend")); i++) user.swipe({300, 800}, {220, 800});
    const Point mask = user.placeOf("Mask"), blend = user.placeOf("Blend");
    user.tap(Point{(mask.x + blend.x) / 2, mask.y});  // between them; its name is cut short
    CHECK(user.sees("Green screen"));
    user.tap("Take it from the picture");
    CHECK(user.sees("Touch a color in the picture"));
    user.tap(Point{196, 230});
    CHECK(!user.sees("Touch a color in the picture"));
    CHECK(user.sees("Matte") && user.sees("Reach") && user.sees("Light counts"));  // the picture of the test is black: no hue
    user.tap("Edges");
    CHECK(user.sees("Clip black") && user.sees("Feather"));
    user.tap("Spill");
    CHECK(user.sees("Keep hues"));
    user.tap("Matte");
    user.app.onKey(Key::Undo);  // also of the switch: it came with the color
    user.look();
    CHECK(user.sees("Take it from the picture"));
}

TEST(curves_hues_and_luts_are_in_the_adjust_panel) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.tap("Adjust");
    CHECK(user.sees("Exposure"));
    user.tap("Curves");
    CHECK(user.sees(Icon::Reset) && !user.sees(Icon::Delete));
    const Point reset = user.placeOf(Icon::Reset);
    user.swipe({reset.x - 200, reset.y + 90}, {reset.x - 200, reset.y + 50});  // pulls a new point up
    CHECK(user.sees(Icon::Delete));
    user.tap("Colors");
    CHECK(user.sees("Hue") && user.sees("Saturation") && user.sees("Lightness"));
    user.tap("LUT");
    user.device.phone.choice = {{"LUT_3D_SIZE 2\n0 0 0\n1 0 0\n0 1 0\n1 1 0\n0 0 1\n1 0 1\n0 1 1\n1 1 1\n", "Teal.cube"}};
    user.tap("Open a .cube file");
    CHECK(user.waitsFor("Teal.cube"));
    user.app.onPause();
    fakes::finish(user.app.background());
    timeline::Project saved;
    CHECK(user.device.store.load(user.device.store.list().front().id, saved).ok());
    const timeline::Look* look = nullptr;
    timeline::forEachClip(saved.tracks, [&](const timeline::Clip& clip) {
        if (clip.as<timeline::EffectContent>() != nullptr) look = &clip.look;
    });
    CHECK(look != nullptr && look->grading.lut != timeline::AssetId::None);
    CHECK(look != nullptr && look->grading.curves[0].size() == 3 && look->grading.curves[0][1].y > look->grading.curves[0][1].x);
}

TEST(a_mask_is_formed_by_its_points) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.tap("Edit");
    for (int i = 0; i < 20 && !(user.sees("Mask") && user.sees("Blend")); i++) user.swipe({300, 800}, {220, 800});
    user.tap("Mask");
    user.tap("Circle");
    user.tap("Form it by its points");
    CHECK(user.sees("Edit points") && user.sees("1 of 4"));
    const auto saved = [&user] {
        user.app.onPause();
        fakes::finish(user.app.background());
        timeline::Project project;
        CHECK(user.device.store.load(user.device.store.list().front().id, project).ok());
        return project.main().clips.front().look.mask;
    };
    const float before = saved().path.at(0).nodes.at(0).y.base();
    user.swipe({300, 750}, {300, 700});  // on the pad
    const auto mask = saved();
    CHECK(mask.shape == timeline::MaskShape::Free);
    CHECK_EQ(-1.0f, before);
    CHECK(mask.path.at(0).nodes.at(0).y.base() < -1);
    user.app.onKey(Key::Back);
    user.look();
    CHECK(user.sees("Mask size") && user.sees("Edit points"));  // to go on with later
}

TEST(filters_are_found_by_their_group) {
    User user;
    user.beginProject();
    user.tap("Filters");
    user.tap("Drama");
    user.tap("Thriller");
    user.app.onPause();
    fakes::finish(user.app.background());
    timeline::Project saved;
    CHECK(user.device.store.load(user.device.store.list().front().id, saved).ok());
    std::string filter;
    timeline::forEachClip(saved.tracks, [&](const timeline::Clip& clip) { filter = clip.look.filter.id; });
    CHECK_EQ(std::string("thriller"), filter);
}

TEST(favorites_and_the_last_used_come_first) {
    User user;
    const auto goBack = [&] {
        user.app.onKey(Key::Back);
        user.look();
    };
    user.beginProject();
    user.tap("Filters");
    CHECK(user.sees("Hold one to make it a favorite") && !user.sees("Favorites"));
    user.tap("Drama");
    user.hold("Thriller");
    CHECK(user.device.shelf.isFavorite("filter", "thriller"));
    CHECK(user.device.shelf.recent("filter").empty());  // to hold is not to choose
    user.tap("Thriller");
    user.tap("All");
    CHECK(!user.sees("Favorites"));  // nothing jumps while the panel is open
    goBack();
    goBack();
    user.tap("Filters");
    CHECK(user.sees("Favorites") && user.sees("Used last") && user.sees("Thriller"));
    CHECK(user.placeOf("Favorites").y < user.placeOf("Used last").y);
}

TEST(a_locked_layer_does_not_move) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    const auto saved = [&user] {
        user.app.onPause();
        fakes::finish(user.app.background());
        timeline::Project project;
        CHECK(user.device.store.load(user.device.store.list().front().id, project).ok());
        user.look();
        return project;
    };
    user.tap("Text");
    user.app.onText("Hold");
    user.app.onKey(Key::Back);
    user.look();
    const auto text = [&saved] {
        const timeline::Project project = saved();
        for (const timeline::Track& track : project.tracks) {
            if (track.kind == timeline::TrackKind::Text) return track.clips.empty() ? timeline::Clip{} : track.clips.front();
        }
        return timeline::Clip{};
    };
    const timeline::Clip before = text();
    CHECK(before.id != timeline::ClipId::None);
    const Point middle{196, 286};
    user.tap("Lock");
    CHECK(text().locked);
    user.swipe(middle, {middle.x + 60, middle.y + 30});
    user.tap("Delete");
    CHECK(user.sees("Unlock"));
    CHECK(text().look == before.look && text().start == before.start && text().id == before.id);
    user.tap("Unlock");
    user.tap("Unlink");
    CHECK(text().follow == timeline::Follow::Never && !text().locked);
    user.tap("Delete");
    CHECK(text().id == timeline::ClipId::None);
}

TEST(the_look_of_a_clip_is_pasted_to_others) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}, {"content://2", "video.mp4"}, {"content://3", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:30"));
    const auto goBack = [&] {
        user.app.onKey(Key::Back);
        user.look();
    };
    user.tap("Edit");
    user.tap("Filters");
    user.tap("Drama");
    user.tap("Thriller");
    goBack();
    user.tap("Copy look");
    goBack();
    user.tap("Select");
    user.tap("Paste look");  // nothing is chosen yet
    CHECK(!user.sees("Paste the look"));
    user.tap("All");
    CHECK(user.sees("3 chosen"));
    user.tap("Paste look");
    CHECK(user.sees("Filter") && user.sees("Mask (none)") && user.sees("Paste to 3 clips"));
    user.tap("Paste to 3 clips");
    user.app.onPause();
    timeline::Project saved;
    CHECK(user.device.store.load(user.device.store.list().front().id, saved).ok());
    CHECK_EQ(size_t{3}, saved.main().clips.size());
    for (const timeline::Clip& clip : saved.main().clips) CHECK_EQ(std::string("thriller"), clip.look.filter.id);
}

TEST(several_clips_are_changed_at_once) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}, {"content://2", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:20"));
    const auto saved = [&] {
        user.app.onPause();
        timeline::Project project;
        CHECK(user.device.store.load(user.device.store.list().front().id, project).ok());
        return project;
    };
    user.tap("Select");
    user.tap("All");
    user.tap("Levels");
    CHECK(user.sees("Volume") && user.sees("Opacity"));
    user.tap("Opacity");  // its name does nothing
    user.tap("100%");     // the last one there is: that of the opacity
    for (int i = 0; i < 4; i++) user.app.onKey(Key::Backspace);
    user.app.onText("25");
    user.app.onKey(Key::Enter);
    user.look();
    CHECK(user.sees("25%"));
    user.app.onKey(Key::Back);
    user.look();
    CHECK(user.sees("2 chosen"));
    user.tap("Lock");
    timeline::Project project = saved();
    for (const timeline::Clip& clip : project.main().clips) CHECK(clip.locked && clip.look.transform.opacity.at(0) == 0.25f && clip.sound.volume.at(0) == 1);
    user.tap("Lock");
    user.tap("Duplicate");
    CHECK(user.sees("2 chosen") && user.sees("0:00.0 / 0:40"));
    project = saved();
    CHECK_EQ(size_t{4}, project.main().clips.size());
    for (const timeline::Clip& clip : project.main().clips) CHECK(!clip.locked);
}

TEST(a_shape_is_made_point_by_point) {
    User user;
    user.beginProject();
    user.tap("Shapes");
    user.tap("Point by point");
    user.tap("Point");  // where the cursor stands
    CHECK(user.sees("1 point"));
    const Point middle{200, 180};
    user.tap(Point{middle.x + 40, middle.y});
    user.tap(Point{middle.x + 40, middle.y + 60});
    CHECK(user.sees("3 points"));
    user.tap("Close it");
    CHECK(user.sees("3 points, closed"));
    user.tap("Done");
    CHECK(user.sees("Edit points"));
}

TEST(a_text_is_pinned_to_what_moves_in_a_video) {
    User user;
    timeline::Project project;
    const auto video = edit::addAsset(project, samples::video());
    edit::insertIntoMain(project, video, 0);
    const auto text = edit::addClip(project, timeline::TextContent{.text = "Hello"}, 0, 5 * kSecond);
    timeline::TargetPath path;
    for (int i = 0; i < 300; i++) path.spots.push_back({static_cast<float>(i) / 1000, 0});
    edit::addTarget(project, video, 0.2f, 0.2f, path);
    std::string id;
    CHECK(user.device.store.create(project, id).ok());
    user.app.openProject(id);
    user.look();
    user.tap("Hello");
    user.tap("Pin to");
    CHECK(!user.sees("Position"));
    user.tap("Target 1");
    for (const char* choice : {"Position", "Size", "Rotation", "Hide while it is out of sight"}) CHECK(user.sees(choice));
    user.tap("Size");
    user.tap("Track something new");
    CHECK(user.sees("Track it"));
    user.swipe({196, 200}, {230, 220});  // the box, not the text
    user.tap("Track it");  // a video of one color
    CHECK(user.waitsFor("There is too little to see in the box"));
    user.tap("Target 1");
    CHECK(user.sees("Correct from here"));
    user.app.onPause();
    fakes::finish(user.app.background());
    timeline::Project read;
    CHECK(user.device.store.load(id, read).ok());
    const timeline::Clip& pinned = *read.clip(text);
    CHECK(pinned.pin && pinned.pin.place && pinned.pin.size && !pinned.pin.turn);
    CHECK_EQ(0.0f, pinned.look.transform.x.base());
}

TEST(layers_are_put_into_a_group_and_edited_inside) {
    User user;
    user.beginProject();
    user.addStar();
    user.app.onKey(Key::Back);
    user.look();
    user.tap("Select");
    CHECK(user.sees("1 chosen"));
    user.tap("Group");
    CHECK(user.sees("Ungroup"));
    user.tap("Open");
    CHECK(user.sees("Group 1") && user.sees(Icon::Check) && !user.sees(Icon::Export));
    user.tap(Icon::Check);
    CHECK(user.sees(Icon::Export) && user.sees("Ungroup"));
    user.tap("Ungroup");
    CHECK(!user.sees("Ungroup"));
}

namespace {

// What must be true of a project whatever was done to it.
void checkSound(const std::vector<timeline::Track>& tracks) {
    for (const timeline::Track& track : tracks) {
        Micros end = 0;
        for (const timeline::Clip& clip : track.clips) {
            CHECK(clip.duration > 0);
            CHECK(clip.start >= end);
            end = clip.end();
            if (const auto* group = clip.as<timeline::GroupContent>()) checkSound(group->tracks);
        }
    }
}

// Something of every kind.
// Goes to the right and grows.
timeline::TargetPath somePath() {
    timeline::TargetPath path;
    for (int i = 0; i < 300; i++) path.spots.push_back({static_cast<float>(i) / 1000, 0, 1 + static_cast<float>(i) / 300, static_cast<float>(i) / 10, i % 100 < 90});
    return path;
}

timeline::Project fullProject() {
    timeline::Project project;
    const auto video = edit::addAsset(project, samples::video()), music = edit::addAsset(project, samples::music());
    edit::insertIntoMain(project, video, 0);
    edit::insertIntoMain(project, video, 10 * kSecond);
    edit::addMedia(project, music, 0);
    const auto over = edit::addClip(project, timeline::MediaContent{.asset = video}, kSecond, 4 * kSecond);
    const auto text = edit::addClip(project, timeline::TextContent{.text = "Two words"}, kSecond, 3 * kSecond);
    edit::addClip(project, timeline::ShapeContent{}, 2 * kSecond, 3 * kSecond);
    edit::addClip(project, timeline::EffectContent{}, 6 * kSecond, 2 * kSecond);
    edit::addClip(project, timeline::ModelContent{}, 0, 3 * kSecond);
    edit::addClip(project, timeline::CameraContent{}, 0, 3 * kSecond);
    (void)edit::makeGroup(project, {over, text}, "Group 1", nullptr);
    const auto pinned = edit::addClip(project, timeline::TextContent{.text = "Pinned"}, 5 * kSecond, 3 * kSecond);
    const auto target = edit::addTarget(project, video, 0.2f, 0.3f, somePath());
    timeline::Pin& pin = project.clip(pinned)->pin;
    pin.target = target;
    pin.size = pin.turn = true;
    return project;
}

// Does anything, anywhere.
void playAbout(unsigned seed, int steps, bool tells) {
    std::mt19937 random(seed);
    const auto upTo = [&](int most) { return static_cast<int>(random() % static_cast<unsigned>(most)); };
    const auto somewhere = [&] { return Point{static_cast<float>(upTo(392)), static_cast<float>(upTo(830))}; };
    User user;
    user.device.phone.choice = {{"content://1", "video.mp4"}, {"content://2", "music.mp3"}};
    std::string id;
    CHECK(user.device.store.create(fullProject(), id).ok());
    user.app.openProject(id);
    user.look();
    std::map<std::string, int> tapped;
    constexpr Key kKeys[] = {Key::Back, Key::Enter, Key::Backspace, Key::Delete, Key::Left, Key::Right, Key::Space, Key::Undo, Key::Undo, Key::Redo, Key::Split};
    for (int i = 0; i < steps && user.app.isRunning(); i++) {
        const int kind = upTo(100);
        std::string did;
        if (kind < 55) {
            // What was not tapped much goes first, or it would hardly leave the first panels.
            const auto* text = user.anyText(random());
            const auto weariness = [&](const auto* of) { return tapped[of->text] + (of->text == "Export" || of->at.y < 60 ? 20 : 0) + (of->at.x < 0 || of->at.x > 392 ? 1000 : 0); };
            for (int again = 0; again < 5 && text != nullptr; again++) {
                if (const auto* other = user.anyText(random()); weariness(other) < weariness(text)) text = other;
            }
            if (text != nullptr) tapped[text->text]++;
            if (user.sees("Resolution") || user.sees("Exporting")) user.app.onKey(Key::Back);
            const Point at = text != nullptr ? text->at : somewhere();
            did = "tap " + (text != nullptr ? text->text : "") + " " + std::to_string(at.x) + " " + std::to_string(at.y);
            if (tells) std::fprintf(stderr, "%u.%d %s\n", seed, i, did.c_str());
            user.tap(at);
        } else if (kind < 65) {
            const Point at = somewhere();
            if (tells) std::fprintf(stderr, "%u.%d tap %g %g\n", seed, i, at.x, at.y);
            user.tap(at);
        } else if (kind < 82) {
            const Point from = somewhere(), to = somewhere();
            if (tells) std::fprintf(stderr, "%u.%d drag %g %g to %g %g\n", seed, i, from.x, from.y, to.x, to.y);
            user.swipe(from, to);
        } else if (kind < 90) {
            const int key = upTo(static_cast<int>(std::size(kKeys)));
            if (tells) std::fprintf(stderr, "%u.%d key %d\n", seed, i, key);
            if (kKeys[key] != Key::Back || !user.sees(Icon::Export)) user.app.onKey(kKeys[key]);
        } else if (kind < 93) {
            user.app.onText(upTo(2) == 0 ? "12.5" : "Ol\u00E1 mundo");
        } else if (kind < 96) {
            if (tells) std::fprintf(stderr, "%u.%d pinch\n", seed, i);
            const Point at = somewhere();
            user.app.onPinch({at, somewhere(), 0.5f + static_cast<float>(upTo(100)) / 50, static_cast<float>(upTo(40) - 20)});
            user.app.onPinchEnd();
        } else if (kind < 98) {
            if (tells) std::fprintf(stderr, "%u.%d away\n", seed, i);
            user.app.onPause();
        } else {
            user.wait(static_cast<uint64_t>(upTo(3000)));
        }
        user.look();
    }
    user.app.onPause();
    for (const auto& entry : user.device.store.list()) {
        timeline::Project project;
        CHECK(user.device.store.load(entry.id, project).ok());
        checkSound(project.tracks);
        // Loading repairs what is wrong. Nothing was.
        const std::string file = files::join(files::join(user.device.folder.path(), entry.id), "project.json");
        const std::optional<std::string> before = files::read(file);
        CHECK(before && user.device.store.save(entry.id, project).ok());
        const std::optional<std::string> after = files::read(file);
        CHECK(before == after);
        if (tells && before != after) std::fprintf(stderr, "BEFORE %s\nAFTER %s\n", before->c_str(), after->c_str());
    }
}

// One number of `oneOf` is another one, mostly one that nobody would write.
std::string withStrangeNumbers(const std::string& file, unsigned oneOf, std::mt19937& random) {
    static constexpr std::string_view kStrange[] = {"0", "-1", "1", "2", "0.0001", "-0.5", "100", "-1000", "1000000", "1e9", "-1e9", "2147483647", "-2147483648", "4294967295", "9223372036854775807", "1e30", "-1e30", "3e38", "1e300"};
    std::string strange;
    for (size_t at = 0; at < file.size();) {
        const bool begins = at > 0 && (file[at - 1] == ' ') && (file[at] == '-' || (file[at] >= '0' && file[at] <= '9'));
        const size_t end = begins ? std::min(file.find_first_of(",\n", at), file.size()) : at + 1;
        if (begins && file[end - 1] != '"' && random() % oneOf == 0) strange += kStrange[random() % std::size(kStrange)];
        else strange += file.substr(at, end - at);
        at = end;
    }
    return strange;
}

}  // namespace

TEST(a_finger_is_forgotten_when_the_program_is_left) {
    User user;
    user.app.onPointer(PointerAction::Down, {196, 400}, 0);
    CHECK(user.app.isTouched());
    user.app.onPause();
    CHECK(!user.app.isTouched());
}

TEST(nothing_a_finger_does_breaks_the_program) {
    // KORTAVO_PLAY="first seed,how many,steps" plays longer, and tells what it does.
    unsigned first = 1, count = 6, steps = 150;
    const char* const wanted = std::getenv("KORTAVO_PLAY");
    if (wanted != nullptr) (void)std::sscanf(wanted, "%u,%u,%u", &first, &count, &steps);
    for (unsigned seed = first; seed < first + count; seed++) playAbout(seed, static_cast<int>(steps), wanted != nullptr);
}

// A project may come from somebody else, who can write any number into it.
TEST(no_number_in_a_project_breaks_the_program) {
    unsigned first = 1, count = 12, steps = 25;
    const char* const wanted = std::getenv("KORTAVO_STRANGE");  // "first seed,how many,steps"
    if (wanted != nullptr) (void)std::sscanf(wanted, "%u,%u,%u", &first, &count, &steps);
    std::string file = storage::toJson(fullProject());
    const std::string version = ",\n \"version\": 2";  // another would be refused
    CHECK(file.find(version) != std::string::npos);
    file.erase(file.find(version), version.size());
    for (unsigned seed = first; seed < first + count; seed++) {
        if (wanted != nullptr) std::fprintf(stderr, "seed %u\n", seed);
        std::mt19937 random(seed);
        timeline::Project project;
        CHECK(storage::fromJson(withStrangeNumbers(file, seed % 2 == 0 ? 8 : 40, random), project).ok());
        User user;
        std::string id;
        CHECK(user.device.store.create(project, id).ok());
        user.app.openProject(id);
        user.look();
        for (unsigned i = 0; i < steps && user.app.isRunning(); i++) {
            const auto* text = user.anyText(random());
            if (user.sees("Resolution") || user.sees("Exporting")) user.app.onKey(Key::Back);
            else if (text != nullptr && random() % 4 != 0) user.tap(text->at);
            else user.swipe({static_cast<float>(random() % 390), static_cast<float>(random() % 840)}, {static_cast<float>(random() % 390), static_cast<float>(random() % 840)});
            user.look();
        }
        user.app.onPause();
        CHECK(user.device.store.load(id, project).ok());
    }
}

// The robot above seldom gets here: two things called "Camera" are on the screen.
TEST(nothing_a_finger_does_breaks_a_scene) {
    for (unsigned seed = 1; seed <= 6; seed++) {
        std::mt19937 random(seed);
        const auto within = [&random](int from, int to) { return static_cast<float>(from + static_cast<int>(random() % static_cast<unsigned>(to - from))); };
        User user;
        std::string id;
        timeline::Project project;
        const auto star = edit::addClip(project, timeline::ShapeContent{}, 0, 5 * kSecond), camera = edit::addClip(project, timeline::CameraContent{}, 0, 5 * kSecond);
        CHECK(user.device.store.create(project, id).ok());
        user.app.openProject(id);
        user.look();
        const bool isCamera = seed % 2 == 0;
        user.tap(isCamera ? "Camera" : "Rectangle");
        if (isCamera) user.tap(Point{308, 815});
        else user.tap("3D space");
        CHECK(user.sees(Icon::Smooth));
        for (int i = 0; i < 80; i++) {
            const Point from{within(5, 387), within(60, 825)}, to{within(5, 387), within(60, 825)};
            if (i % 4 == 0) user.tap(Point{from.x, within(450, 825)});
            else if (i % 9 == 0) user.app.onPinch({from, to, within(20, 300) / 100, within(-20, 20)});
            else user.swipe(from, to);
            if (i % 9 == 0) user.app.onPinchEnd();
            user.look();
        }
        user.app.onPause();
        fakes::finish(user.app.background());
        timeline::Project read;
        CHECK(user.device.store.load(id, read).ok());
        for (const timeline::ClipId clip : {star, camera}) {
            if (read.clip(clip) == nullptr) continue;
            for (const timeline::Animated* number : edit::poseOf(*read.clip(clip))) CHECK(std::isfinite(number->at(kSecond)) && std::fabs(number->at(kSecond)) <= 360);
        }
    }
}

TEST(a_sound_on_the_timeline_shows_where_it_is_silent) {
    User user;
    timeline::Project project;
    const auto clip = edit::addMedia(project, edit::addAsset(project, samples::music(8 * kSecond)), 0);
    project.clip(clip)->sound.volume.addKey({0, 1.0f});
    project.clip(clip)->sound.volume.addKey({kSecond, 1.0f});
    project.clip(clip)->sound.volume.addKey({kSecond + 1, 0.0f});
    std::string id;
    CHECK(user.device.store.create(project, id).ok());
    user.app.openProject(id);
    user.look();
    const auto bars = [&](bool high) {
        const auto& fills = user.fills();
        return std::count_if(fills.begin(), fills.end(), [&](const auto& fill) { return fill.first.w < 2 && fill.second == Color::fromHex(0xB9D6CF).withAlpha(high ? 1.0f : 0.45f); });
    };
    for (int i = 0; i < 3000 && bars(true) == 0; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        user.look();
    }
    CHECK(bars(true) > 10);   // the first second
    CHECK(bars(false) > 20);  // and dots for the rest of the screen
}

TEST(a_voice_is_cleaned_and_music_ducked_with_a_few_taps) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    const auto saved = [&] {
        user.app.onPause();
        timeline::Project project;
        CHECK(user.device.store.load(user.device.store.list().front().id, project).ok());
        return project.main().clips.front().sound;
    };
    user.tap("Edit");
    user.tap("Clean v…");  // the letters of the test are wider than those of a phone
    user.tap("Noisy place");
    CHECK(user.sees("90%") && user.sees("-4 dB"));
    CHECK_EQ(0.9f, saved().care.noise);
    user.tap("Off");
    CHECK(!saved().care.isOn());
    user.app.onKey(Key::Back);
    user.look();
    user.tap("Volume");
    CHECK(user.sees("Under voices"));
    user.tap("0%");
    for (int i = 0; i < 2; i++) user.app.onKey(Key::Backspace);
    user.app.onText("-60");
    user.app.onKey(Key::Enter);
    user.look();
    CHECK(user.sees("-60%"));
    CHECK_EQ(0.6f, saved().duck);
}

TEST(a_clip_gets_a_curve_of_speeds) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.tap("Edit");
    user.tap("Speed");
    CHECK(!user.sees("Smooth slow motion"));
    user.tap("0.5x");
    user.tap("Smooth slow motion");
    CHECK(user.sees("0.50x"));
    user.tap("Curve");
    CHECK(user.sees("Clip: 10.0s"));  // begins with the speed of the file
    user.tap("Slow middle");
    CHECK(!user.sees("Clip: 10.0s"));
    CHECK(user.sees("2.00x"));  // the point under the playhead
    CHECK(user.sees("Smooth slow motion"));
    user.tap("One speed");
    CHECK(user.sees("1.00x"));
}

// ---------------------------------------------------------------- gaps

TEST(what_a_cut_leaves_open_is_closed_by_a_tap_or_by_the_magnet) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.addStar();
    user.app.onKey(Key::Back);
    user.look();
    // 56 units are a second, and the playhead is at 196.
    const float ruler = user.placeOf(Icon::Magnet).y, lane = ruler + 96;
    CHECK(!user.sees(Icon::CloseGap));
    user.swipe({300, ruler + 40}, {244, ruler + 40});
    user.tap("Split");
    user.swipe({300, ruler + 40}, {244, ruler + 40});
    user.tap("Split");
    user.tap(Point{168, lane});
    user.tap("Delete");
    user.tap(Point{224, lane});
    const auto shapes = [&user] { return user.saved().tracks.at(1).clips; };
    CHECK_EQ(size_t{2}, shapes().size());
    const Micros edge = shapes().at(0).end();
    CHECK(shapes().at(1).start > edge + kSecond / 2);
    user.tap(Icon::CloseGap);
    CHECK_EQ(edge, shapes().at(1).start);
    CHECK(!user.sees(Icon::CloseGap));

    user.press(Key::Undo);
    const float gap = static_cast<float>(toSeconds(shapes().at(1).start - edge)) * 56;
    user.carry({224, lane}, {224 - gap + 12, lane});
    CHECK_EQ(edge, shapes().at(1).start);
    user.press(Key::Undo);
    user.tap(Icon::Magnet);
    CHECK(user.sees("Clips move freely"));
    user.carry({224, lane}, {224 - gap + 12, lane});
    CHECK(shapes().at(1).start > edge + kSecond / 10);
}

// ---------------------------------------------------------------- on a computer

namespace {

// Ten seconds of video, on a computer.
void beginAtDesk(User& user) {
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.sitAtDesk();
}

}  // namespace

TEST(a_computer_shows_everything_at_once) {
    User user;
    beginAtDesk(user);
    CHECK(user.sees("Player"));
    CHECK(user.sees("Details"));
    CHECK(user.sees("Transitions"));
    CHECK(user.placeOf("Media").x < 100);
    // A clip has its pages at the right, and what can be added stays.
    user.tap(Point{300, user.placeOf("Main").y + 12});
    CHECK(user.sees("Transform") && user.placeOf("Transform").x > 850);
    CHECK(!user.sees("Details"));
    user.tap("Sound");
    CHECK(user.sees("Volume"));
    user.tap("Audio");
    CHECK(user.sees("Import sound") && user.sees("Volume"));
    user.press(Key::Help);
    CHECK(user.sees("Shortcuts"));
    CHECK(user.sees("Volume"));
    user.press(Key::Back);
    CHECK(user.sees("Import sound"));
    for (int i = 0; i < 4; i++) user.press(Key::Back);  // Escape leaves neither the project nor the program
    CHECK(user.sees("Player") && user.sees("Details"));
    CHECK(user.app.isRunning());
}

TEST(a_narrow_window_of_a_computer_is_as_a_phone) {
    User user;
    beginAtDesk(user);
    user.tap(Point{300, user.placeOf("Main").y + 12});
    user.sitAtPhone();
    CHECK(!user.sees("Player"));
    CHECK(user.sees("MAIN"));
    user.sitAtDesk();
    CHECK(user.sees("Player") && user.sees("Transform"));
}

TEST(the_library_adds_to_the_movie_and_shows_what_it_added) {
    User user;
    beginAtDesk(user);
    user.tap("Effects");
    CHECK(user.waitsFor("Beat"));
    user.tap("Beat");
    const std::string first(render::effects().front().label);
    user.tap("All");
    user.tap(first);
    CHECK_EQ(size_t{2}, user.saved().tracks.size());
    CHECK(user.sees("Add effect"));  // the page of the new layer
    CHECK(user.sees("All"));         // and the library is where it was
    user.tap("Text");
    user.tap("Add text");
    CHECK(user.app.wantsKeyboard());
    user.app.onText("Hello");
    user.look();
    CHECK(user.sees("Hello"));
    user.wait(5000);  // the message is gone
    user.look();
    user.tap(Point{600, 70});  // the player: from here on letters are keys again
    CHECK(!user.app.wantsKeyboard());
    CHECK(user.type('m'));
    CHECK_EQ(size_t{1}, user.saved().markers.size());
}

TEST(a_mouse_chooses_clips_with_a_band_and_opens_a_menu) {
    User user;
    beginAtDesk(user);
    for (int i = 0; i < 4; i++) user.press(Key::FarRight);
    user.type('x');
    const float lane = user.placeOf("Main").y;
    user.drag({700, lane - 70}, {150, lane + 60});
    CHECK(user.sees("2 clips chosen"));
    user.tap(Point{300, lane + 12});  // one alone again
    CHECK(!user.sees("2 clips chosen") && user.sees("Transform"));
    user.app.onMenu({300, lane + 12});
    user.look();
    CHECK(user.sees("Freeze"));
    user.tap("Delete");
    CHECK_EQ(size_t{1}, user.saved().main().clips.size());
}

TEST(the_playhead_moves_over_a_timeline_that_stands_still) {
    User user;
    beginAtDesk(user);
    const float lane = user.placeOf("Main").y, before = user.placeOf("0:01").x;
    user.press(Key::FarRight);
    CHECK_EQ(before, user.placeOf("0:01").x);
    user.tap(Point{before - 16, lane - 100 > 400 ? lane - 60 : lane + 60});  // a click beside the clips goes there
    CHECK(user.sees("0:01.0"));
    // The start of the first clip is pulled, and the playhead does not go along.
    user.tap(Point{300, lane + 12});
    user.drag({136, lane}, {192, lane});
    CHECK(user.saved().duration() < 10 * kSecond);
    CHECK(user.sees("0:01.0"));
}

TEST(keys_cut_and_trim_what_is_at_the_playhead) {
    User user;
    beginAtDesk(user);
    for (int i = 0; i < 4; i++) user.press(Key::FarRight);
    CHECK(user.sees("0:04.0") && user.sees(" / 0:10"));
    CHECK(user.type('x'));
    CHECK_EQ(size_t{2}, user.saved().main().clips.size());
    user.press(Key::FarRight);
    CHECK(user.type('q'));  // the first second of the second half
    CHECK(user.sees("0:04.0") && user.sees(" / 0:09"));
    user.press(Key::FarRight);
    CHECK(user.type('w'));
    CHECK(user.sees("0:05.0") && user.sees(" / 0:05"));
    CHECK(user.type('z', true));
    CHECK(user.type('z', true));
    CHECK(user.type('z', true));
    CHECK_EQ(size_t{1}, user.saved().main().clips.size());
    CHECK(user.type('z', true, true));
    CHECK_EQ(size_t{2}, user.saved().main().clips.size());
    CHECK(!user.type('x', false, true));  // with Shift it is no shortcut
}

TEST(letters_are_only_letters_while_a_text_is_typed) {
    User user;
    beginAtDesk(user);
    user.press(Key::FarRight);
    CHECK(user.type('t'));
    CHECK(user.app.wantsKeyboard());
    CHECK(!user.type('x'));
    CHECK(!user.type('m'));
    user.press(Key::End);
    user.press(Key::Delete);  // nothing behind the caret: the clip stays
    user.type('a', true);
    CHECK(user.app.wantsKeyboard());
    user.device.phone.copied = "from elsewhere";
    CHECK(user.type('v', true));
    const timeline::Project project = user.saved();
    CHECK_EQ(size_t{1}, project.main().clips.size());
    CHECK(project.markers.empty());
    const bool pasted = std::any_of(project.tracks.begin(), project.tracks.end(), [](const timeline::Track& track) {
        return std::any_of(track.clips.begin(), track.clips.end(), [](const timeline::Clip& clip) {
            const auto* text = clip.as<timeline::TextContent>();
            return text != nullptr && text->text.find("from elsewhere") != std::string::npos;
        });
    });
    CHECK(pasted);
}

TEST(the_wheel_moves_what_is_under_the_pointer) {
    User user;
    beginAtDesk(user);
    const float before = user.placeOf("0:05").x;
    user.wheel({0, 1, false}, {600, 560});
    CHECK(user.placeOf("0:05").x < before);
    CHECK(user.sees("0:00.0"));  // the playhead stays
    user.wheel({0, -20, false}, {600, 560});
    CHECK_EQ(before, user.placeOf("0:05").x);
    user.press(Key::Help);
    user.look();  // how long the list is, is known now
    const std::string last = "Drop files";
    const float row = user.placeOf(last).y;
    user.wheel({0, 2, false}, {200, 300});
    CHECK(user.placeOf(last).y < row - 50);
    CHECK_EQ(before, user.placeOf("0:05").x);
}

// The clock goes on in between, as it does while a movie plays.
void letPlay(User& user, int frames = 25) {
    for (int i = 0; i < frames; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        user.look();
    }
}

TEST(a_timeline_that_is_scrolled_away_stays_there_while_it_plays) {
    User user;
    beginAtDesk(user);
    user.press(Key::Mark);  // seen only while the start of the movie is
    for (int i = 0; i < 8; i++) user.press(Key::ZoomIn);
    for (int i = 0; i < 6; i++) user.press(Key::FarRight);
    CHECK(user.marks().empty());
    user.press(Key::Space);
    letPlay(user);
    CHECK(user.sees(Icon::Pause));
    CHECK(user.marks().empty());

    user.wheel({0, -200, false}, {600, 560});
    CHECK_EQ(size_t{1}, user.marks().size());
    letPlay(user);
    CHECK(user.sees(Icon::Pause));
    CHECK_EQ(size_t{1}, user.marks().size());
    user.press(Key::Space);
    CHECK(user.sees(Icon::Play));
    CHECK_EQ(size_t{1}, user.marks().size());

    // To play again is to look at the playhead again.
    user.press(Key::Space);
    letPlay(user);
    CHECK(user.marks().empty());
}

TEST(a_timeline_turns_the_page_when_the_playhead_leaves_it) {
    User user;
    beginAtDesk(user);
    user.press(Key::Mark);
    for (int i = 0; i < 8; i++) user.press(Key::ZoomIn);
    user.press(Key::FarRight);
    CHECK_EQ(size_t{1}, user.marks().size());
    user.press(Key::Space);
    for (int i = 0; i < 500 && !user.marks().empty(); i++) letPlay(user, 1);
    CHECK(user.marks().empty());
    CHECK(user.sees(Icon::Pause));
}

TEST(a_finger_takes_the_time_from_a_movie_that_plays) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.press(Key::Mark);
    for (int i = 0; i < 3; i++) user.press(Key::FarRight);
    user.press(Key::Space);
    letPlay(user);
    CHECK(user.sees(Icon::Pause));
    const float y = user.placeOf("Add sound").y;
    user.swipe({150, y}, {390, y});
    CHECK(user.sees(Icon::Play));
    const std::vector<float> marks = user.marks();
    CHECK_EQ(size_t{1}, marks.size());
    letPlay(user);
    CHECK(marks == user.marks());
}

TEST(a_mouse_moves_a_clip_without_waiting) {
    User user;
    beginAtDesk(user);
    for (int i = 0; i < 4; i++) user.press(Key::FarRight);
    user.type('x');
    const timeline::ClipId first = user.saved().main().clips.front().id;
    const float lane = user.placeOf("Main").y + 12;
    user.drag({260, lane}, {640, lane});
    CHECK(user.saved().main().clips.front().id != first);
}

TEST(dropped_files_go_into_the_open_project_or_a_new_one) {
    User user;
    user.app.onDrop({{"/home/a.mp4", "video.mp4"}});
    user.look();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    user.app.onDrop({{"/home/a.mp4", "video.mp4"}});
    CHECK(user.waitsFor("0:00.0 / 0:20"));
    CHECK_EQ(size_t{1}, user.device.store.list().size());
}

TEST(a_shortcut_means_one_thing) {
    const std::span<const Shortcut> all = shortcuts();
    for (size_t i = 0; i < all.size(); i++) {
        for (size_t j = i + 1; j < all.size(); j++) {
            CHECK(all[i].letter == 0 || all[i].letter != all[j].letter || all[i].control != all[j].control || all[i].shift != all[j].shift);
        }
    }
    CHECK(shortcutOf('+', false, true) == Key::ZoomIn);
    CHECK(!shortcutOf('x', true, false));
    CHECK(!shortcutOf('\0', false, false));
    CHECK(!repeats(Key::Split));
}

TEST(how_short_a_silence_is_cut_is_chosen_and_remembered) {
    User user;
    user.beginProject();
    user.device.phone.choice = {{"content://1", "video.mp4"}};
    user.importMedia();
    CHECK(user.waitsFor("0:00.0 / 0:10"));
    const auto kept = [&user]() -> const storage::Preferences& { return user.device.preferences.get(); };
    user.tap("Utilities");
    user.tap("Cut silences");
    CHECK(user.sees("Shortest") && user.sees("0.80 s"));
    user.tap("Short");
    CHECK(user.sees("0.40 s") && user.sees("0.10 s"));
    CHECK_EQ(0.4f, kept().silenceShortest);
    user.tap("0.10 s");
    for (int i = 0; i < 6; i++) user.app.onKey(Key::Backspace);
    user.app.onText("0.25");
    user.app.onKey(Key::Enter);
    user.look();
    CHECK(user.sees("0.25 s"));
    CHECK_EQ(0.25f, kept().silenceAir);
    user.tap("Cut them out");
    CHECK(!user.sees("Shortest"));
    CHECK(user.waitsFor("Nobody seems to speak here"));  // a tone that never stops
    user.tap("Edit");
    user.tap("Cut sil…");
    CHECK(user.sees("0.40 s") && user.sees("0.25 s"));
    user.tap("Cut them out");
    CHECK(!user.sees("Shortest"));
}
