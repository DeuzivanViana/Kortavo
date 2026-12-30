#pragma once

#include <algorithm>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/time.h"

namespace kortavo::captions {

// What a recognizer has got to: the worker writes it down, the screen reads it. A recognizer tells what it knows; the
// screen leaves out the rest.
class TranscriptionWatch {
public:
    enum class Stage { Sound, Model, Language, Encoding, Decoding };

    struct Line {
        Micros at = 0;
        std::string text;
    };
    struct State {
        Stage stage = Stage::Sound;
        std::shared_ptr<const std::vector<float>> levels;  // of the whole sound, from 0 to 1; may be missing
        Micros duration = 0, heard = 0;                    // of the sound, and how far this pass has come
        int pass = 0, passes = 1;                          // the second one translates
        std::string model;
        int threads = 0;
        std::string language;
        float languageSureness = 0;  // 0: it was not guessed
        int phrases = 0, words = 0, tokens = 0;
        float sureness = 0;       // of the words, from 0 to 1; 0: not known
        std::vector<Line> lines;  // the last ones
        std::string draft;        // what comes after them, and may still change
    };

    void enter(Stage stage) {
        change([&](State& state) { state.stage = stage; });
    }
    void hasSound(Micros duration, std::vector<float> levels) {
        change([&](State& state) {
            state.duration = duration;
            state.levels = std::make_shared<const std::vector<float>>(std::move(levels));
        });
    }
    void hasModel(std::string model, int threads) {
        change([&](State& state) {
            state.model = std::move(model);
            state.threads = threads;
        });
    }
    void hasLanguage(std::string language, float sureness) {
        change([&](State& state) {
            state.language = std::move(language);
            state.languageSureness = sureness;
        });
    }
    void beginPass(int pass, int passes) {
        change([&](State& state) {
            state.pass = pass;
            state.passes = passes;
            state.heard = 0;
            state.phrases = state.words = state.tokens = 0;
            state.lines.clear();
            state.draft.clear();
        });
    }
    // It never goes back: a recognizer may try a part again.
    void hasHeard(Micros until) {
        change([&](State& state) { state.heard = std::max(state.heard, std::min(until, state.duration)); });
    }
    void hasDraft(std::string text) {
        change([&](State& state) {
            state.stage = Stage::Decoding;
            state.tokens++;
            state.draft = std::move(text);
        });
    }
    // `sureness` is the mean of its words.
    void hasPhrase(Line line, int words, float sureness) {
        change([&](State& state) {
            sureSum_ += static_cast<double>(sureness) * words;
            sureWords_ += words;
            state.sureness = sureWords_ == 0 ? 0 : static_cast<float>(sureSum_ / sureWords_);
            state.phrases++;
            state.words += words;
            state.draft.clear();
            state.lines.push_back(std::move(line));
            if (state.lines.size() > kLines) state.lines.erase(state.lines.begin());
        });
    }
    State state() const {
        const std::lock_guard lock(mutex_);
        return state_;
    }

private:
    static constexpr size_t kLines = 4;

    template <typename Change>
    void change(const Change& change) {
        const std::lock_guard lock(mutex_);
        change(state_);
    }

    mutable std::mutex mutex_;
    State state_;
    double sureSum_ = 0;
    int sureWords_ = 0;
};

}  // namespace kortavo::captions
