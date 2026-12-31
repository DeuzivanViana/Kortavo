#include "ui/color_dropper.h"

#include <cmath>

#include "ui/magnifier.h"

namespace kortavo::ui {
namespace {

constexpr float kLongSide = 720;  // pixels of the copy that colors are read from
constexpr int kAround = 2;        // pixels on each side that count too: a video has noise
constexpr float kLens = 104, kAbove = 84;

}  // namespace

void ColorDropper::start(studio::Session& session) {
    session.pause();
    isOn_ = true;
}

void ColorDropper::stop() {
    isOn_ = false;
    finger_.reset();
    picture_ = {};
}

void ColorDropper::look(studio::Session& session, const Rect& movie) {
    const float scale = std::min(1.0f, kLongSide / std::max(movie.w, movie.h));
    picture_ = session.stage().copy(std::max(1, static_cast<int>(movie.w * scale)), std::max(1, static_cast<int>(movie.h * scale)));
}

Color ColorDropper::colorAt(Point at, const Rect& movie) const {
    if (picture_.empty()) return {};
    const auto pixel = [](float part, int size) { return std::clamp(static_cast<int>(part * static_cast<float>(size)), 0, size - 1); };
    const int x = pixel((at.x - movie.x) / movie.w, picture_.width), y = pixel((at.y - movie.y) / movie.h, picture_.height);
    int sum[3] = {}, count = 0;
    for (int row = std::max(y - kAround, 0); row <= std::min(y + kAround, picture_.height - 1); row++) {
        for (int column = std::max(x - kAround, 0); column <= std::min(x + kAround, picture_.width - 1); column++, count++) {
            for (int c = 0; c < 3; c++) sum[c] += picture_.at(column, row)[c];
        }
    }
    const auto mean = [count](int all) { return static_cast<uint8_t>((all + count / 2) / count); };
    return {mean(sum[0]), mean(sum[1]), mean(sum[2])};
}

void ColorDropper::drawOver(Painter& p, const Rect& movie, studio::Session& session, std::function<void(Color)> picked) {
    if (!isOn_) return;
    const auto choose = [this, movie, picked = std::move(picked)](Point at) {
        const Color color = colorAt(at, movie);
        stop();
        picked(color);
    };
    p.onTouch(movie, [this, movie, choose, &session](Point at) {
        if (!isOn_) return;
        look(session, movie);
        session.tools().tick();
        choose(at);
    });
    p.onDrag(movie, {.begin = [this, movie, &session](Point at) {
                         if (!isOn_) return;
                         look(session, movie);
                         finger_ = at;
                     },
                     .move = [this](Point at, Point) {
                         if (isOn_) finger_ = at;
                     },
                     .end = [this, choose](Point) {
                         if (isOn_ && finger_) choose(*finger_);
                     }});
    if (finger_) return drawLens(p, movie, session.stage().texture());
    const Rect hint = Rect{movie.center().x, movie.y + p.u(26), 0, 0}.inset(-p.u(112), -p.u(15));
    p.canvas.fill(hint, color::dim, hint.h / 2);
    p.label(hint, "Touch a color in the picture", Font::Body, color::onPicture, Side::Center);
}

void ColorDropper::drawLens(Painter& p, const Rect& movie, unsigned texture) const {
    const Point at{std::clamp(finger_->x, movie.x, movie.right()), std::clamp(finger_->y, movie.y, movie.bottom())};
    const float side = p.u(kLens), away = p.u(kAbove);
    // Above the finger, which would hide it; below it at the top of the movie.
    const Point middle{std::clamp(at.x, p.view.screen.x + side / 2, p.view.screen.right() - side / 2), at.y - away - side / 2 < movie.y ? at.y + away : at.y - away};
    const Rect lens{middle.x - side / 2, middle.y - side / 2, side, side};
    const Color color = colorAt(at, movie);
    p.canvas.fill(lens.inset(-p.u(5), -p.u(5)), color::onPicture, side / 2 + p.u(5));
    p.canvas.fill(lens.inset(-p.u(4), -p.u(4)), color, side / 2 + p.u(4));
    {
        const Rect inner = lens.inset(p.u(18), p.u(18));
        const Painter::Clipped clipped = p.clip(inner);
        if (texture != 0) p.canvas.movie(texture, {middle.x + (movie.x - at.x) * kMagnified, middle.y + (movie.y - at.y) * kMagnified, movie.w * kMagnified, movie.h * kMagnified});
        p.canvas.outline(Rect{middle.x, middle.y, 0, 0}.inset(-p.u(5), -p.u(5)), color::onPicture, p.u(2), p.u(1.5f));
    }
    p.canvas.outline(lens.inset(p.u(18), p.u(18)), color::onPicture, 0, p.u(1));
}

}  // namespace kortavo::ui
