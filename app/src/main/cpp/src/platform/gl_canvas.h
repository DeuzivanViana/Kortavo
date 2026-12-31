#pragma once

#include <GLES3/gl3.h>

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "gl/objects.h"
#include "platform/font_book.h"
#include "ui/canvas.h"

namespace kortavo::platform {

// Draws the screens with OpenGL ES 3. Everything is noted first and drawn at the end of the frame in as few calls as
// possible, so the movie can be painted in between.
class GlCanvas final : public ui::Canvas {
public:
    explicit GlCanvas(float unit);
    ~GlCanvas() override;

    void beginFrame(int width, int height);
    void endFrame();
    // Whether an icon or a text of the last frame could not be made. Another frame may bring it.
    bool isIncomplete() const { return isIncomplete_; }

    void fill(const ui::Rect& rect, Color color, float radius) override;
    void outline(const ui::Rect& rect, Color color, float radius, float thickness) override;
    void line(ui::Point from, ui::Point to, Color color, float thickness) override;
    void icon(ui::Icon icon, const ui::Rect& rect, Color color) override;
    void text(ui::Font font, std::string_view text, ui::Point topLeft, Color color) override;
    float textWidth(ui::Font font, std::string_view text) override;
    float textHeight(ui::Font font) const override;
    size_t fitLength(ui::Font font, std::string_view text, float width) override;
    void picture(const std::shared_ptr<const Pixels>& pixels, const ui::Rect& rect, float radius) override;
    void movie(unsigned texture, const ui::Rect& rect) override;
    void unfinished(const std::shared_ptr<const Pixels>& pixels, const ui::Rect& rect, float radius, float part, Color tint) override;
    void setClip(const std::optional<ui::Rect>& clip) override { clip_ = clip; }

private:
    struct Vertex {
        float x, y;            // in pixels
        float localX, localY;  // from the middle of the shape
        float halfX, halfY, radius, thickness;
        float u, v, textured;
        uint8_t color[4];
    };
    struct Part {
        GLuint texture;  // 0: any
        std::optional<ui::Rect> clip;
        size_t first, count;
    };
    // A texture made from something else, dropped when it has not been drawn for a while.
    struct Kept {
        gl::Texture texture;
        uint64_t lastUse = 0, triedAt = 0;
        std::weak_ptr<const Pixels> of;  // of pictures
    };
    struct Look {
        float radius = 0, thickness = 0;
        Color color{255, 255, 255};
        GLuint texture = 0;
        float left = 0, top = 0, right = 1, bottom = 1;  // of the texture
    };

    // Its texture, from the surface that `draw` gives. When memory is short that can fail: then it is tried again a little
    // later, or a button would stay invisible for as long as it is looked at. 0 while there is none.
    template <typename Draw>
    GLuint made(Kept& kept, bool isNew, const Draw& draw);
    const Kept* keep(const std::shared_ptr<const Pixels>& pixels);
    void add(ui::Point middle, float halfX, float halfY, ui::Point along, const Look& look);
    void add(const ui::Rect& rect, const Look& look) { add(rect.center(), rect.w / 2, rect.h / 2, {1, 0}, look); }
    const FontBook::Face& faceOf(ui::Font font) const { return faces_[static_cast<size_t>(font)]; }
    template <typename Key>
    void forgetOld(std::map<Key, Kept>& kept);

    gl::Program program_;
    GLuint buffer_ = 0, layout_ = 0;
    FontBook fonts_;
    FontBook::Face faces_[4];
    float heights_[4] = {};
    std::vector<Vertex> vertices_;
    std::vector<Part> parts_;
    std::optional<ui::Rect> clip_;
    std::map<std::pair<ui::Font, std::string>, Kept> texts_;
    std::map<std::pair<ui::Icon, int>, Kept> icons_;
    std::map<const Pixels*, Kept> pictures_;
    std::unique_ptr<gl::Program> squares_;
    std::unique_ptr<gl::Target> unfinished_;
    uint64_t frame_ = 0;
    bool isIncomplete_ = false;
    int width_ = 0, height_ = 0;
};

}  // namespace kortavo::platform
