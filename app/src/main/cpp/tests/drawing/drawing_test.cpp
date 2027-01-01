// What the GPU makes of a plan, on any computer: Mesa draws without a screen and without a graphics card.
#include <SDL3_ttf/SDL_ttf.h>

#include <algorithm>
#include <cmath>
#include <iostream>

#include "check.h"
#include "edit/operations.h"
#include "fakes.h"
#include "platform/egl_context.h"
#include "platform/text_artist.h"
#include "render/frame_plan.h"

using namespace kortavo;
using timeline::ClipId;
using timeline::Project;

namespace {

// Texts and shapes need no files.
class NoFiles final : public media::FrameProvider {
public:
    media::FramePtr frame(ClipId, timeline::AssetId, Micros) override { return nullptr; }
};

// Each picture is another gray.
class TinyVideo final : public media::FrameProvider {
public:
    media::FramePtr frame(ClipId clip, timeline::AssetId asset, Micros time) override { return pair(clip, asset, time).before; }
    media::FramePair pair(ClipId, timeline::AssetId, Micros) override { return {before_, after_}; }

private:
    static media::FramePtr gray(uint8_t light, Micros time) {
        Pixels pixels = Pixels::blank(16, 8);
        std::fill(pixels.rgba.begin(), pixels.rgba.end(), light);
        auto frame = std::make_shared<media::PixelFrame>(std::move(pixels));
        frame->time = time;
        return frame;
    }
    media::FramePtr before_ = gray(200, 0), after_ = gray(220, kSecond);
};

class Studio {
public:
    Studio() { TTF_Init(); }
    ~Studio() {
        painter_.reset();  // its fonts go before their library does
        TTF_Quit();
    }
    Studio(const Studio&) = delete;
    Studio& operator=(const Studio&) = delete;

    Pixels paint(const Project& project, int height, Micros time = kSecond, media::FrameProvider* files = nullptr) {
        if (!painter_) painter_ = graphics_.makeOffscreen();
        CHECK(painter_ != nullptr);
        if (!painter_) return {};
        return painter_->paint(render::planFrame(project, time), files == nullptr ? files_ : *files, static_cast<int>(std::lround(static_cast<float>(height) * project.canvas.aspect())), height);
    }

private:
    storage::UserFonts fonts_{"no fonts"};
    platform::EglGraphics graphics_{fonts_};
    NoFiles files_;
    std::unique_ptr<engine::OffscreenPainter> painter_;
};

// The part of the canvas that is not black, in canvas heights.
struct Seen {
    float width = 0, height = 0;
};
Seen seenIn(const Pixels& picture) {
    int left = picture.width, right = 0, top = picture.height, bottom = 0;
    for (int y = 0; y < picture.height; y++) {
        for (int x = 0; x < picture.width; x++) {
            if (picture.at(x, y)[0] < 100) continue;
            left = std::min(left, x);
            right = std::max(right, x + 1);
            top = std::min(top, y);
            bottom = std::max(bottom, y + 1);
        }
    }
    if (left >= right) return {};
    const auto whole = static_cast<float>(picture.height);
    return {static_cast<float>(right - left) / whole, static_cast<float>(bottom - top) / whole};
}

Project titled(const std::string& text, float size, float scale, timeline::Canvas canvas = {.ratioWidth = 16, .ratioHeight = 9}) {
    Project project;
    project.canvas = canvas;
    timeline::TextContent content{.text = text};
    content.style.size = size;
    project.clip(edit::addClip(project, content, 0, 4 * kSecond))->look.transform.scale = scale;
    return project;
}

// The movie must look like the preview did: the same in every resolution there is.
void looksAlikeInEveryResolution(Studio& studio, const Project& project, const std::string& what) {
    const Seen small = seenIn(studio.paint(project, 360));
    CHECK(small.height > 0);
    for (const int height : {720, 1080, 2160, 3840}) {
        const Seen large = seenIn(studio.paint(project, height));
        const bool alike = std::fabs(large.width - small.width) < 0.02f + small.width * 0.04f && std::fabs(large.height - small.height) < 0.02f + small.height * 0.04f;
        if (!alike) std::cout << "    " << what << " at " << height << ": " << large.width << " x " << large.height << " instead of " << small.width << " x " << small.height << '\n';
        CHECK(alike);
    }
}

}  // namespace

TEST(a_text_is_as_large_in_every_resolution) {
    Studio studio;
    for (const float size : {0.06f, 0.15f, 0.3f}) {
        for (const float scale : {1.0f, 2.0f, 3.0f}) {
            looksAlikeInEveryResolution(studio, titled("Good day", size, scale), "size " + std::to_string(size) + ", scale " + std::to_string(scale));
            looksAlikeInEveryResolution(studio, titled("Good day", size, scale, {}), "tall, size " + std::to_string(size) + ", scale " + std::to_string(scale));
        }
    }
}

TEST(words_that_move_are_as_large_in_every_resolution) {
    Studio studio;
    for (const float scale : {1.0f, 2.0f}) {
        Project project = titled("Good morning to all of you", 0.09f, scale);
        timeline::forEachClip(project.tracks, [](timeline::Clip& clip) { clip.as<timeline::TextContent>()->karaoke = timeline::Karaoke::Jump; });
        looksAlikeInEveryResolution(studio, project, "moving, scale " + std::to_string(scale));
    }
}

TEST(pictures_of_texts_take_a_bounded_part_of_the_memory) {
    TTF_Init();
    {
        const storage::UserFonts fonts("no fonts");
        platform::TextArtist artist(fonts);
        std::vector<std::weak_ptr<const Pixels>> made;
        render::TextSource source;
        source.style.size = 0.1f;
        for (int i = 0; i < 40; i++) {
            source.text = "Number " + std::to_string(i);
            const render::TextPicture picture = artist.paint(source, 3840);
            CHECK(artist.paint(source, 3840).pixels == picture.pixels);  // not drawn again while it is in use
            made.push_back(picture.pixels);
        }
        size_t bytes = 0;
        for (const auto& picture : made) {
            if (const auto pixels = picture.lock()) bytes += pixels->rgba.size();
        }
        CHECK(!made[made.size() - 4].expired());  // those of one moment stay
        CHECK(bytes <= size_t{64} << 20);
        if (bytes > size_t{64} << 20) std::cout << "    " << (bytes >> 20) << " MB\n";
    }
    TTF_Quit();
}

TEST(pictures_in_between_are_made_of_tiny_videos_too) {
    Studio studio;
    Project project;
    timeline::Asset tiny = samples::video();
    tiny.width = 16;
    tiny.height = 8;
    const ClipId clip = edit::insertIntoMain(project, edit::addAsset(project, tiny), 0);
    edit::setSpeed(project, clip, 0.25);
    project.clip(clip)->as<timeline::MediaContent>()->smooth = true;
    TinyVideo video;
    CHECK(seenIn(studio.paint(project, 360, kSecond, &video)).height > 0.1f);
}
