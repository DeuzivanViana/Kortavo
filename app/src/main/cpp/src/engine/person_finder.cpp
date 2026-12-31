#include "engine/person_finder.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>

#include "engine/exact_frames.h"
#include "engine/solo.h"
#include "media/matte_file.h"
#include "vision/person_net.h"

namespace kortavo::engine {
namespace {

constexpr int kFastSide = 384, kFineSide = 512;  // of the longer side of the pictures that are looked at
constexpr Micros kLook = kSecond / 240;           // no video has pictures closer together
// It is surer of what it has seen a few times, so the first picture comes more than once.
constexpr int kFirstLooks = 4;

int sideFor(int length, int longest, CutOutDetail detail) {
    const int most = detail == CutOutDetail::Fine ? kFineSide : kFastSide;
    constexpr int kGrain = vision::PersonNet::kGrain;
    return std::max(static_cast<int>(std::lround(static_cast<double>(length) * most / longest / kGrain)), 2) * kGrain;
}

// The file alone, filling a picture of this size to its edges though the shapes differ by a few pixels.
timeline::Project stretched(const timeline::Asset& asset, Micros length, int width, int height) {
    timeline::Project solo = soloProject(asset, 0, length);
    const float shape = solo.canvas.aspect(), wanted = static_cast<float>(width) / static_cast<float>(height);
    solo.canvas.ratioWidth = width;
    solo.canvas.ratioHeight = height;
    timeline::Transform& transform = solo.main().clips.front().look.transform;
    if (shape > wanted) transform.stretchY = shape / wanted;
    else transform.stretchX = wanted / shape;
    return solo;
}

Status write(const timeline::Asset& asset, Micros from, Micros to, media::MatteWriter& writer, int width, int height, media::MediaLibrary& library, Graphics& graphics, Progress& progress) {
    vision::PersonNet net(vision::ownPersonModel());
    if (!net.isReady()) return Status::failure("The model that finds people is damaged");
    const std::unique_ptr<OffscreenPainter> painter = graphics.makeOffscreen();
    if (!painter) return Status::failure("The graphics chip gives no room for this");
    const bool isPhoto = asset.kind == timeline::AssetKind::Image;
    const timeline::Project solo = stretched(asset, isPhoto ? kSecond : asset.duration, width, height);
    const timeline::Clip& clip = solo.main().clips.front();
    ExactFrames frames(library, solo);
    std::optional<Micros> last;
    int64_t count = 0;
    for (Micros time = from; time <= to; time += kLook) {
        if (progress.cancelled()) return Status::cancelled();
        const media::FramePtr frame = frames.frame(clip.id, solo.assets.front().id, time);
        if (!frame) return Status::failure(isPhoto ? "The photo cannot be read" : "The video cannot be read");
        if (last && frame->time <= *last) continue;
        const Pixels pixels = painter->paint(render::planFrame(solo, time), frames, width, height);
        if (pixels.empty()) return Status::failure("The graphics chip gives no room for this");
        for (int i = last ? 1 : kFirstLooks; i > 1; i--) (void)net.next(pixels);
        writer.add(frame->time, net.next(pixels));
        // How many are left is known by how far apart they are.
        const Micros apart = last ? frame->time - *last : kSecond / 30;
        last = frame->time;
        count++;
        progress.count(count, count + (to - time) / apart, Progress::Unit::Frames);
    }
    return Status::success();
}

}  // namespace

Status findPeople(const timeline::Asset& asset, Micros from, Micros to, CutOutDetail detail, const std::string& path, media::MediaLibrary& library, Graphics& graphics, Progress& progress) {
    const int longest = std::max({asset.width, asset.height, 1});
    const int width = sideFor(asset.width, longest, detail), height = sideFor(asset.height, longest, detail);
    Status status = Status::success();
    {
        media::MatteWriter writer(path, width, height);
        status = write(asset, from, to, writer, width, height, library, graphics, progress);
        if (status.ok()) status = writer.finish();
    }
    if (!status.ok()) std::remove(path.c_str());
    return status;
}

}  // namespace kortavo::engine
