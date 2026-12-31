#pragma once

#include "timeline/project.h"

namespace kortavo::engine {

// A project of nothing but one part of one file, as large as it is: to look at a file, or to write it anew.
inline timeline::Project soloProject(timeline::Asset asset, Micros from, Micros length) {
    timeline::Project project;
    asset.id = project.newId<timeline::AssetId>();
    project.canvas.ratioWidth = std::max(asset.width, 1);
    project.canvas.ratioHeight = std::max(asset.height, 1);
    timeline::Clip clip;
    clip.id = project.newId<timeline::ClipId>();
    clip.duration = length;
    clip.content = timeline::MediaContent{.asset = asset.id, .sourceStart = from};
    project.assets.push_back(std::move(asset));
    project.main().clips.push_back(std::move(clip));
    return project;
}

// Of all the project only this clip, where it is.
inline timeline::Project onlyClip(timeline::Project project, timeline::ClipId id) {
    for (timeline::Track& track : project.tracks) std::erase_if(track.clips, [id](const timeline::Clip& clip) { return clip.id != id; });
    return project;
}

// The same from the beginning, so that nobody waits for what lies before it. Nothing is left when there is no such clip.
inline timeline::Project clipFromStart(timeline::Project project, timeline::ClipId id) {
    timeline::Project alone = onlyClip(std::move(project), id);
    if (timeline::Clip* clip = alone.clip(id)) clip->start = 0;
    return alone;
}

}  // namespace kortavo::engine
