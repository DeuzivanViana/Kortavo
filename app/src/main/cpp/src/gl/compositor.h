#pragma once

#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <cstdint>
#include <span>
#include <string>

#include "gl/in_between.h"
#include "gl/objects.h"
#include "render/frame_painter.h"

namespace kortavo::gl {

// Draws frame plans with OpenGL ES 3. Every layer becomes a plain texture first; what is done to it then is the same
// for videos, photos, text and stickers.
class Compositor final : public render::FramePainter {
public:
    explicit Compositor(render::TextPainter& text);
    ~Compositor() override;

    void paint(const render::FramePlan& plan, media::FrameProvider& frames, int width, int height) override;
    unsigned texture() const override { return canvas_ ? canvas_->texture() : 0; }
    Pixels copy(int width, int height) override;
    void copyTo(unsigned framebuffer, int width, int height) override;
    const std::vector<render::Outline>& outlines() const override { return outlines_; }

private:
    // The texture of a frame or a text, kept while the same object is drawn again.
    struct Kept {
        std::weak_ptr<const void> of;
        TargetPool::Lent target;  // of a frame of a video
        Texture texture;          // of pixels
        bool used = true;
    };
    // A shape that stands still is not drawn again.
    struct KeptShape {
        render::ShapeSource source;
        float density = 0;
        TargetPool::Lent target;
        bool used = true;
    };
    // How far each place of a picture is from the edge of its free mask.
    struct KeptMask {
        std::vector<render::ShapeSource::AreaPoint> area;
        timeline::Mask mask;
        float shape = 0;  // width by height of the picture
        TargetPool::Lent target;
        bool used = true;
    };
    // What stays of a picture where people are cut out of it. Texture 0: all.
    struct Cut {
        GLuint texture = 0;
        int width = 0, height = 0;
        TargetPool::Lent target;  // when it was drawn for this one time
    };
    struct Picture {
        GLuint texture = 0;
        float width = 0, height = 0;  // in canvas heights
        TargetPool::Lent target;      // when it was drawn for this one time
        float seenWidth = 0, seenHeight = 0;  // without the room around it, for the frame a finger takes hold of; 0: the same
        Cut cut;
    };

    void carryOutAll(const std::vector<render::Step>& steps);
    void clearToGround(Target& target) const;
    void carryOut(const render::DrawLayer& step) { drawLayer(step.layer, *canvas_); }
    void carryOut(const render::DrawTransition& step);
    void carryOutOver(const render::DrawTransition& step);
    void drawTransition(const render::DrawTransition& step, GLuint before, GLuint after, Target& target);
    void carryOut(const render::ApplyEffect& step);

    // From `first` on, all that can be drawn together; returns the one after them.
    size_t carryOutBodies(const std::vector<render::Step>& steps, size_t first);
    TargetPool::Lent drawBodies(std::span<const render::Layer* const> layers);
    struct KeptBody {
        std::shared_ptr<const void> of;  // so that no other gets its address
        std::unique_ptr<Body> body;
        std::vector<Texture> pictures;
        bool used = true;
    };
    void drawBody(const render::Layer& layer, const render::ModelSource& source, bool seeThrough);
    void setSurface(const model::Part& part, const KeptBody& kept, GLuint cover, float shine) const;

    void drawLayer(const render::Layer& layer, Target& target);
    void drawBackdrop(const render::Layer& layer, const Picture& picture, Target& target);
    // How a picture goes over what is there. AddUp: only added, alpha too, for the mean of many.
    enum class Mix { AsBlend, AddUp };
    void drawPicture(const render::Layer& layer, const Picture& picture, float opacity, Target& target, timeline::Blend blend, Mix mix = Mix::AsBlend);
    // The same without the place, the turns and the slant: it fills the target and `more` of its size around it.
    void drawFlat(const render::Layer& layer, const Picture& picture, float opacity, Target& target, timeline::Blend blend, Mix mix, const render::Matrix* place);
    void drawSolid(const render::Layer& layer, const Picture& picture, float opacity, Target& target, timeline::Blend blend, Mix mix);
    // The mean of all places a layer goes through while the shutter is open.
    TargetPool::Lent drawSmear(const render::Layer& layer, const Picture& picture);
    GLuint maskField(const render::Layer& layer, float shape);
    void drawCopy(GLuint texture, float opacity, timeline::Blend blend);
    // A picture with a whole stack of effects. `middle` and `extent`: where it is, and half its size, from 0 to 1.
    struct Place {
        float x = 0.5f, y = 0.5f, width = 0.5f, height = 0.5f;
    };
    TargetPool::Lent withEffects(const std::vector<render::EffectNow>& effects, TargetPool::Lent picture, const Place& place);

    std::optional<Picture> pictureOf(const render::Layer& layer);
    std::optional<Picture> mediaPicture(const render::Layer& layer, const render::MediaSource& source);
    std::optional<Picture> textPicture(const render::Layer& layer, const render::TextSource& source);
    Kept& keep(const std::shared_ptr<const Pixels>& pixels);
    // The matte that belongs to a frame; nothing when the layer has none, or it cannot be read.
    Cut cutOf(const render::Layer& layer, const media::Frame& frame);
    // The same text with its words and letters where they are in this moment.
    Picture movedPieces(const render::Layer& layer, const render::TextSource& source);
    std::optional<Picture> shapePicture(const render::Layer& layer, const render::ShapeSource& source);
    TargetPool::Lent drawShape(const render::ShapeSource& source, float density);
    std::optional<Picture> groupPicture(const render::Layer& layer, const render::GroupSource& source);
    std::optional<Picture> patternPicture(const render::Layer& layer, const render::PatternSource& source);
    // The frame as a texture. Null when the chip cannot read it.
    const Target* textureOf(const media::FramePtr& frame);
    bool import(const media::Frame& frame, Kept& kept);

    void setLook(const Program& program, const timeline::Adjustments& adjust, const timeline::Styled& filter) const;
    void setGrading(const Program& program, const timeline::Grading& grading);
    GLuint tonesOf(const timeline::Grading& grading);
    void setTools(const Program& program, float seconds, const Target& target) const;
    // The program of an entry of the catalog, compiled when it is first used.
    template <typename Entry>
    const Program& programOf(const char* kind, const Entry& entry, std::string (*source)(const Entry&));

    float aspect() const { return static_cast<float>(width_) / static_cast<float>(height_); }

    render::TextPainter& text_;
    GLuint vertices_ = 0;
    Program layer_, solid_, copy_, matte_, blur_, import_, importExternal_, piece_, shape_, mask_, body_, surface_;
    struct KeptProgram {
        std::unique_ptr<Program> program;
        uint64_t used = 0;  // the last painting that had it
    };
    void forgetOldPrograms();
    // The curves and the hues of a grading, worked out for every light and every hue.
    struct KeptTones {
        timeline::ToneCurves curves;
        decltype(timeline::Grading::hues) hues;
        Texture texture;
        bool used = true;
    };
    std::vector<KeptTones> tones_;
    struct KeptLut {
        media::LutPtr of;
        Texture texture;
        bool used = true;
    };
    std::vector<KeptLut> luts_;
    std::map<std::string, KeptProgram, std::less<>> programs_;
    uint64_t painting_ = 0;
    TargetPool pool_;
    const bool addsUp_ = canAddUp();
    std::map<const void*, Kept> kept_;
    InBetween between_{pool_};
    std::map<timeline::ClipId, KeptShape> keptShapes_;
    std::map<timeline::ClipId, KeptMask> keptMasks_;
    std::map<const void*, KeptBody> keptBodies_;
    std::unique_ptr<Room> room_;  // when there are bodies
    render::View view_;
    std::deque<std::vector<media::FramePtr>> reading_;  // frames the GPU may still read
    TargetPool::Lent canvas_;
    media::FrameProvider* frames_ = nullptr;
    Color background_;  // see-through inside of a group
    int width_ = 0, height_ = 0;
    std::vector<render::Outline> outlines_;
};

}  // namespace kortavo::gl
