// What fingers mean on the screen: each alone, two that pinch, and several that each drag something of their own.
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "check.h"
#include "ui/gestures.h"

using namespace kortavo::ui;

namespace {

constexpr Pointer kFirst{11}, kSecond{12}, kThird{13};
constexpr Rect kLeft{0, 0, 100, 100}, kRight{100, 0, 100, 100}, kPinched{0, 100, 200, 100}, kPlain{0, 200, 200, 100};
constexpr Point kOnLeft{50, 50}, kOnRight{150, 50}, kOnPinched{50, 150}, kOnPlain{50, 250};

// Two areas whose drags go along with others, one that also pinches, and a plain one.
class Table {
public:
    std::vector<std::string> log;  // what began, ended and was tapped
    Point left, right, pinched;    // how far each was dragged
    std::vector<Pinch> pinches;
    int turns = 0;  // of the wheel

    Table() {
        map_.onDrag(kLeft, drag("left", left, true));
        map_.onDrag(kRight, drag("right", right, true));
        map_.onDrag(kPinched, drag("pinched", pinched, true));
        map_.onPinch(kPinched, {.move = [this](const Pinch& pinch) { pinches.push_back(pinch); }, .end = [this] { log.push_back("pinch ends"); }});
        map_.onDrag(kPlain, drag("plain", plain_, false));
        map_.onPinch(kPlain, {.move = [this](const Pinch& pinch) { pinches.push_back(pinch); }, .end = {}});
        map_.onTap(kPlain, [this] { log.push_back("tap"); });
        map_.onWheel(kPlain, Axis::Any, [this](const Wheel&) { turns++; });
        map_.endFrame();
    }
    void down(Pointer finger, Point at) { gestures.onPointer(PointerAction::Down, at, now_ += 16, finger); }
    void move(Pointer finger, Point at) { gestures.onPointer(PointerAction::Move, at, now_ += 16, finger); }
    void up(Pointer finger, Point at) { gestures.onPointer(PointerAction::Up, at, now_ += 16, finger); }
    void cancel(Pointer finger) { gestures.onPointer(PointerAction::Cancel, {}, now_ += 16, finger); }
    int count(const std::string& what) const { return static_cast<int>(std::count(log.begin(), log.end(), what)); }

private:
    Drag drag(const std::string& name, Point& way, bool goesAlong) {
        return {.begin = [this, name](Point) { log.push_back(name + " begins"); },
                .move = [&way](Point, Point delta) { way = delta; },
                .end = [this, name](Point) { log.push_back(name + " ends"); },
                .goesAlong = goesAlong};
    }
    TouchMap map_;
    Point plain_;
    uint64_t now_ = 0;

public:
    Gestures gestures{map_};
};

}  // namespace

TEST(each_finger_drags_what_it_came_down_on) {
    Table table;
    table.down(kFirst, kOnLeft);
    table.move(kFirst, {50, 70});
    table.down(kSecond, kOnRight);
    table.move(kSecond, {170, 50});
    table.move(kFirst, {50, 80});
    CHECK_EQ(30.0f, table.left.y);
    CHECK_EQ(20.0f, table.right.x);
    CHECK_EQ(0, table.count("left ends"));
    table.up(kFirst, {50, 80});  // the one that came first may also go first
    CHECK_EQ(1, table.count("left ends"));
    table.move(kSecond, {180, 50});
    CHECK_EQ(30.0f, table.right.x);
    table.up(kSecond, {180, 50});
    CHECK_EQ(1, table.count("right ends"));
    CHECK(!table.gestures.isActive());
}

TEST(a_finger_that_goes_beyond_its_area_keeps_it) {
    Table table;
    table.down(kFirst, kOnLeft);
    table.down(kSecond, kOnRight);
    table.move(kFirst, {150, 50});
    table.move(kSecond, {50, 50});
    CHECK_EQ(100.0f, table.left.x);
    CHECK_EQ(-100.0f, table.right.x);
}

TEST(a_second_finger_elsewhere_does_not_disturb_a_drag_that_goes_along) {
    Table table;
    table.down(kFirst, kOnLeft);
    table.move(kFirst, {70, 50});
    table.down(kSecond, kOnPlain);
    table.down(kThird, {60, 60});  // nor one on the same area
    table.move(kSecond, {90, 250});
    table.move(kThird, {90, 90});
    table.move(kFirst, {80, 50});
    table.up(kSecond, {90, 250});
    table.up(kThird, {90, 90});
    CHECK_EQ(30.0f, table.left.x);
    CHECK_EQ(1, static_cast<int>(table.log.size()));
    CHECK(table.pinches.empty());
    table.up(kFirst, {80, 50});
    CHECK_EQ(1, table.count("left ends"));
}

TEST(a_cancelled_finger_leaves_the_others) {
    Table table;
    table.down(kFirst, kOnLeft);
    table.move(kFirst, {70, 50});
    table.down(kSecond, kOnRight);
    table.move(kSecond, {170, 50});
    table.cancel(kSecond);
    CHECK_EQ(1, table.count("right ends"));
    table.move(kFirst, {90, 50});
    CHECK_EQ(40.0f, table.left.x);
    table.cancel(kFirst);
    CHECK(!table.gestures.isActive());
}

TEST(two_fingers_on_one_area_pinch) {
    for (const float top : {150.0f, 250.0f}) {  // whether its drag goes along with others or not
        Table table;
        table.down(kFirst, {50, top});
        table.move(kFirst, {70, top});
        table.down(kSecond, {110, top});
        CHECK_EQ(1, table.count("pinched ends") + table.count("plain ends"));  // the drag makes way
        table.move(kSecond, {150, top});
        CHECK_EQ(1, static_cast<int>(table.pinches.size()));
        if (table.pinches.empty()) continue;
        CHECK_EQ(90.0f, table.pinches[0].from.x);
        CHECK_EQ(110.0f, table.pinches[0].to.x);
        CHECK_EQ(2.0f, table.pinches[0].scale);
        CHECK_EQ(0.0f, table.pinches[0].turn);
        table.move(kSecond, {70, top + 80});  // a quarter of the way around the other
        CHECK(table.pinches.size() == 2 && std::fabs(table.pinches[1].turn - 90) < 0.01f);
    }
}

TEST(a_pinch_rests_with_a_third_finger_and_ends_with_the_last) {
    Table table;
    table.down(kFirst, kOnPinched);
    table.down(kSecond, {110, 150});
    table.move(kSecond, {120, 150});
    table.down(kThird, kOnLeft);
    table.move(kThird, {50, 80});
    table.move(kSecond, {130, 150});
    CHECK_EQ(1, static_cast<int>(table.pinches.size()));
    CHECK_EQ(0.0f, table.left.y);
    table.up(kThird, {50, 80});
    CHECK_EQ(1, table.count("pinch ends"));
    table.move(kSecond, {140, 150});
    CHECK_EQ(2, static_cast<int>(table.pinches.size()));
    table.up(kSecond, {140, 150});
    table.move(kFirst, {50, 190});  // what is left of a pinch is no drag
    CHECK_EQ(0.0f, table.pinched.y);
    CHECK_EQ(0, table.count("tap"));
    table.up(kFirst, {50, 190});
    CHECK(!table.gestures.isActive());
    table.down(kFirst, kOnPinched);
    table.move(kFirst, {50, 180});
    CHECK_EQ(30.0f, table.pinched.y);
}

TEST(the_wheel_still_turns_after_it_has_zoomed) {
    Table table;
    table.gestures.onPinch({kOnPlain, kOnPlain, 1.1f, 0});
    table.gestures.onPinchEnd();
    CHECK(!table.gestures.isActive());
    table.gestures.onWheel({0, 1}, kOnPlain);
    CHECK_EQ(1, table.turns);
}

TEST(a_finger_nobody_saw_coming_means_nothing) {
    Table table;
    table.move(kFirst, kOnLeft);
    table.up(kFirst, kOnPlain);
    CHECK(table.log.empty() && !table.gestures.isActive());
    table.down(kFirst, kOnLeft);
    table.move(kFirst, {80, 50});
    table.down(kFirst, kOnPlain);  // and one that comes down twice was lifted in between
    CHECK_EQ(1, table.count("left ends"));
    table.up(kFirst, kOnPlain);
    CHECK_EQ(1, table.count("tap"));
}
