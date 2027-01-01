#include "timeline/project.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace kortavo::timeline {

double sourcePlaceAt(const MediaContent& media, double local) {
    const auto start = static_cast<double>(media.sourceStart);
    if (media.frozen) return start;
    return media.curve.empty() ? start + local * media.speed : placeAfter(media.curve, start, local);
}

Micros sourceLength(const MediaContent& media, Micros duration) {
    if (media.frozen) return 0;
    if (media.curve.empty()) return static_cast<Micros>(static_cast<double>(duration) * media.speed);
    return static_cast<Micros>(std::llround(sourcePlaceAt(media, static_cast<double>(duration)))) - media.sourceStart;
}

Micros sourceTimeAt(const MediaContent& media, Micros local) { return media.sourceStart + sourceLength(media, local); }

double localTimeOf(const MediaContent& media, double source) {
    const auto start = static_cast<double>(media.sourceStart);
    return media.curve.empty() ? (source - start) / media.speed : timeBetween(media.curve, start, source);
}

double speedAt(const MediaContent& media, Micros local) {
    if (media.frozen) return 0;
    return media.curve.empty() ? media.speed : speedAt(media.curve, sourcePlaceAt(media, static_cast<double>(local)));
}

Micros durationOf(const std::vector<Track>& tracks) {
    Micros end = 0;
    for (const Track& track : tracks) {
        if (!track.clips.empty()) end = std::max(end, track.clips.back().end());
    }
    return end;
}

Micros Project::duration() const { return durationOf(tracks); }

const Asset* Project::asset(AssetId id) const {
    const auto found = std::find_if(assets.begin(), assets.end(), [id](const Asset& asset) { return asset.id == id; });
    return found == assets.end() ? nullptr : &*found;
}

const Asset* Project::assetOf(TargetId id) const {
    if (id == TargetId::None) return nullptr;
    const auto found = std::find_if(assets.begin(), assets.end(), [id](const Asset& asset) {
        return std::any_of(asset.targets.begin(), asset.targets.end(), [id](const Target& target) { return target.id == id; });
    });
    return found == assets.end() ? nullptr : &*found;
}

const Target* Project::target(TargetId id) const {
    const Asset* asset = assetOf(id);
    return asset == nullptr ? nullptr : &*std::find_if(asset->targets.begin(), asset->targets.end(), [id](const Target& target) { return target.id == id; });
}

const Clip* Project::clip(ClipId id) const {
    if (id == ClipId::None) return nullptr;
    for (const Track& track : tracks) {
        for (const Clip& clip : track.clips) {
            if (clip.id == id) return &clip;
        }
    }
    return nullptr;
}

Clip* Project::clip(ClipId id) { return const_cast<Clip*>(std::as_const(*this).clip(id)); }

const Track* Project::trackOf(ClipId id) const {
    for (const Track& track : tracks) {
        if (std::any_of(track.clips.begin(), track.clips.end(), [id](const Clip& clip) { return clip.id == id; })) return &track;
    }
    return nullptr;
}

Track* Project::trackOf(ClipId id) { return const_cast<Track*>(std::as_const(*this).trackOf(id)); }

bool Project::isLocked(ClipId id) const {
    const Clip* found = clip(id);
    return found != nullptr && (found->locked || trackOf(id)->locked);
}

bool Project::follows(ClipId id) const {
    const Clip* found = clip(id);
    return found != nullptr && follows(*found, trackOf(id)->kind);
}

bool Project::follows(const Clip& clip, TrackKind on) const {
    if (on == TrackKind::Main) return false;
    if (clip.follow != Follow::AsProject) return clip.follow == Follow::Always;
    return linked && on != TrackKind::Audio;
}

const Clip* clipAt(const Track& track, Micros time) {
    const auto found = std::find_if(track.clips.begin(), track.clips.end(), [time](const Clip& clip) { return clip.covers(time); });
    return found == track.clips.end() ? nullptr : &*found;
}

const Clip* nextTo(const Track& track, const Clip& clip) {
    const auto found = std::find_if(track.clips.begin(), track.clips.end(), [&](const Clip& other) { return other.start == clip.end(); });
    return found == track.clips.end() ? nullptr : &*found;
}

std::set<AssetId> usedAssets(const Project& project) {
    std::set<AssetId> used;
    const auto use = [&](AssetId id) {
        const Asset* asset = project.asset(id);
        if (asset == nullptr) return;
        used.insert(id);
        if (project.asset(asset->reversedOf) != nullptr) used.insert(asset->reversedOf);  // to turn it around again
    };
    forEachClip(project.tracks, [&](const Clip& clip) {
        use(clip.look.grading.lut);
        if (const auto* media = clip.as<MediaContent>()) use(media->asset);
        if (const auto* model = clip.as<ModelContent>()) {
            use(model->asset);
            use(model->picture);
        }
    });
    return used;
}

void removeUnusedAssets(Project& project) {
    const std::set<AssetId> used = usedAssets(project);
    std::erase_if(project.assets, [&used](const Asset& asset) { return !used.contains(asset.id); });
}

std::optional<FirstPicture> firstPicture(const Project& project) {
    std::optional<FirstPicture> first;
    forEachClip(project.tracks, [&](const Clip& clip) {
        const auto* media = clip.as<MediaContent>();
        const Asset* asset = first || media == nullptr ? nullptr : project.asset(media->asset);
        if (asset != nullptr && (asset->kind == AssetKind::Video || asset->kind == AssetKind::Image)) first = {asset, media->sourceStart};
    });
    return first;
}

std::optional<Micros> longestFor(const Project& project, const Clip& clip) {
    if (const auto* group = clip.as<GroupContent>()) {
        const Micros all = durationOf(group->tracks);
        return all == 0 ? std::nullopt : std::optional(all - group->start);
    }
    const auto* media = clip.as<MediaContent>();
    if (media == nullptr || media->frozen) return std::nullopt;
    const Asset* asset = project.asset(media->asset);
    if (asset == nullptr || asset->kind == AssetKind::Image) return std::nullopt;
    return static_cast<Micros>(localTimeOf(*media, static_cast<double>(asset->duration)));
}

bool makesSound(const Project& project, const Clip& clip) { return !clip.sound.muted && hasSound(project, clip); }

bool hasSound(const Project& project, const Clip& clip) {
    if (const auto* group = clip.as<GroupContent>()) {
        return std::any_of(group->tracks.begin(), group->tracks.end(), [&](const Track& track) {
            return !track.muted && std::any_of(track.clips.begin(), track.clips.end(), [&](const Clip& inside) { return makesSound(project, inside); });
        });
    }
    const auto* media = clip.as<MediaContent>();
    if (media == nullptr || media->frozen) return false;
    const Asset* asset = project.asset(media->asset);
    return asset != nullptr && asset->hasAudio;
}

}  // namespace kortavo::timeline
