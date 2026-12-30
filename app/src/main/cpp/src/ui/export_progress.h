#pragma once

#include <deque>
#include <memory>
#include <string>

#include "engine/export_watch.h"
#include "media/movie_writer.h"
#include "ui/painter.h"

namespace kortavo::ui {

// What an export shows while it works: the movie growing along a curve that fills the picture, with a fractal made of its
// own frames where it is not done; and the numbers for who wants to know.
class ExportProgress {
public:
    struct Movie {
        media::MovieFormat format;
        Micros duration = 0;
        std::string path, encoder, chip;
    };

    explicit ExportProgress(Movie movie) : movie_(std::move(movie)) {}

    // `part` of the whole work is done; `share` of the work is the movie, the rest is the copy for the gallery.
    void draw(Painter& p, Rect rect, const engine::ExportWatch::State& state, float part, float share);

private:
    void measure(double seconds, int64_t frame);
    void drawSpeed(Painter& p, const Rect& rect) const;

    Movie movie_;
    double started_ = -1, measured_ = 0;
    int64_t measuredFrame_ = 0, written_ = 0;
    std::deque<float> speeds_;  // frames a second, the newest last
};

}  // namespace kortavo::ui
