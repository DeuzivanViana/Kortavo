#pragma once

namespace kortavo::ui {

// Decides when the keyboard on the screen comes and goes. The user may put it away while there is still something to type
// in: then it stays away until a finger touches the text again.
class Keyboard {
public:
    enum class Step { Nothing, Show, Hide };

    struct State {
        bool wanted;   // there is something to type in
        bool asked;    // and the user touched it just now
        bool open;     // the system takes text, or its keyboard has not gone yet
        bool covers;   // it covers a part of the window
    };

    // To be called before each frame.
    Step next(const State& now) {
        if (!now.wanted) {
            shown_ = false;
            return now.open ? Step::Hide : Step::Nothing;
        }
        if (!shown_) {
            if (now.open) return Step::Nothing;  // the last one is still going
            shown_ = true;
            covered_ = false;
            return Step::Show;
        }
        // Some keyboards have a button that takes them away while the system goes on taking text.
        covered_ = covered_ || now.covers;
        const bool putAway = !now.open || (covered_ && !now.covers);
        if (!now.asked || !putAway) return Step::Nothing;
        shown_ = false;
        return now.open ? Step::Hide : next(now);
    }

private:
    bool shown_ = false, covered_ = false;  // since it was last wanted
};

}  // namespace kortavo::ui
