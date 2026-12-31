#include "captions/caption_track.h"

#include <algorithm>
#include <functional>

#include "base/text.h"
#include "captions/cue_layout.h"
#include "captions/languages.h"
#include "edit/placement.h"

namespace kortavo::captions {
namespace {

using timeline::Clip;
using timeline::TextContent;
using timeline::Track;
using timeline::TrackKind;

constexpr float kSizeOfWidth = 0.075f, kLargest = 0.065f;  // a few words at a time have room

bool holds(const Track& track, const std::string& language) { return track.kind == TrackKind::Caption && track.language == language; }

const Clip* anyOf(const timeline::Project& project, const std::string& language) {
    for (const Track& track : project.tracks) {
        if (holds(track, language) && !track.clips.empty()) return &track.clips.front();
    }
    return nullptr;
}

// Like the captions there are, a little smaller, and below them. The next one goes above.
Clip besides(const Clip& first, size_t languages) {
    constexpr float kStep = 0.1f, kLowest = 0.42f;
    Clip clip = first;
    auto* text = clip.as<TextContent>();
    text->style.size *= 0.8f;
    text->style.uppercase = false;
    const float place = first.look.transform.y.at(0), way = static_cast<float>((languages + 1) / 2) * kStep;
    const bool below = languages % 2 == 1 && place + way <= kLowest;
    clip.look.transform.y = below ? place + way : place - way;
    return clip;
}

// On the track of its language, where there is room.
void put(timeline::Project& project, Clip clip, const std::string& language) {
    auto& tracks = project.tracks;
    auto track = std::find_if(tracks.begin(), tracks.end(), [&](const Track& t) { return holds(t, language) && edit::hasRoom(t, clip.start, clip.end()); });
    if (track == tracks.end()) {
        const auto after = std::find_if(tracks.begin(), tracks.end(), [](const Track& t) { return t.kind > TrackKind::Caption; });
        Track fresh{.id = project.newId<timeline::TrackId>(), .kind = TrackKind::Caption, .language = language};
        track = tracks.insert(after, std::move(fresh));
    }
    const auto next = std::find_if(track->clips.begin(), track->clips.end(), [&](const Clip& c) { return c.start > clip.start; });
    track->clips.insert(next, std::move(clip));
}

}  // namespace

Clip defaultCaption(const timeline::Canvas& canvas) {
    Clip clip;
    TextContent text;
    text.style.size = std::min(kSizeOfWidth * canvas.aspect(), kLargest);
    text.style.outline = 0.09f;
    clip.look.transform.y = 0.3f;
    clip.content = text;
    return clip;
}

namespace {

// First takes away the captions of the language that `goes` names. The new ones look like them all the same.
void add(timeline::Project& project, const std::vector<Cue>& cues, const std::string& language, const std::function<bool(const Clip&)>& goes) {
    const std::vector<std::string> languages = languagesOf(project);
    const Clip* same = anyOf(project, language);
    const Clip like = same != nullptr ? *same : languages.empty() ? defaultCaption(project.canvas) : besides(*anyOf(project, languages.front()), languages.size());
    // Cleared and not removed: the language stays where it is among the others.
    for (Track& track : project.tracks) {
        if (holds(track, language)) std::erase_if(track.clips, goes);
    }
    for (size_t i = 0; i < cues.size(); i++) {
        const Cue& cue = cues[i];
        Clip clip = like;
        clip.id = project.newId<timeline::ClipId>();
        clip.start = cue.start;
        const Micros end = i + 1 < cues.size() ? std::min(cue.end, cues[i + 1].start) : cue.end;
        clip.duration = std::max(end - cue.start, timeline::kShortestClip);
        auto* text = clip.as<TextContent>();
        text->text = cue.text;
        text->words = cue.words;
        put(project, std::move(clip), language);
    }
    std::erase_if(project.tracks, [&](const Track& track) { return holds(track, language) && track.clips.empty(); });
}

}  // namespace

void addToProject(timeline::Project& project, const std::vector<Cue>& cues, bool replace, const std::string& language) {
    add(project, cues, language, [replace](const Clip&) { return replace; });
}

void replaceBetween(timeline::Project& project, const std::vector<Cue>& cues, Micros from, Micros to, const std::string& language) {
    add(project, cues, language, [from, to](const Clip& clip) { return clip.start < to && from < clip.end(); });
}

std::vector<std::string> languagesOf(const timeline::Project& project) {
    std::vector<std::string> languages;
    for (const Track& track : project.tracks) {
        const bool known = std::find(languages.begin(), languages.end(), track.language) != languages.end();
        if (track.kind == TrackKind::Caption && !track.clips.empty() && !known) languages.push_back(track.language);
    }
    return languages;
}

void removeLanguage(timeline::Project& project, const std::string& language) {
    std::erase_if(project.tracks, [&](const Track& track) { return holds(track, language); });
}

std::vector<Cue> fromProject(const timeline::Project& project, const std::string& language) {
    std::vector<Cue> cues;
    for (const Track& track : project.tracks) {
        if (!holds(track, language)) continue;
        for (const Clip& clip : track.clips) cues.push_back({clip.start, clip.end(), clip.as<TextContent>()->text, clip.as<TextContent>()->words});
    }
    std::stable_sort(cues.begin(), cues.end(), [](const Cue& a, const Cue& b) { return a.start < b.start; });
    return cues;
}

void styleAll(timeline::Project& project, const Clip& like) {
    const Clip source = like;  // it may be one of those that change
    const auto* model = source.as<TextContent>();
    const Track* home = project.trackOf(source.id);
    const std::string language = home == nullptr ? std::string() : home->language;
    for (Track& track : project.tracks) {
        if (!holds(track, language)) continue;
        for (Clip& clip : track.clips) {
            auto* text = clip.as<TextContent>();
            text->style = model->style;
            text->karaoke = model->karaoke;
            clip.look = source.look;
        }
    }
}

void shareStyle(timeline::Project& project, timeline::ClipId clip) {
    const Track* track = project.trackOf(clip);
    if (track != nullptr && track->kind == TrackKind::Caption) styleAll(project, *project.clip(clip));
}

size_t wordsAtOnce(const timeline::Project& project, const std::string& language) {
    size_t most = 0;
    for (const Cue& cue : fromProject(project, language)) most = std::max(most, wordsOf(cue.text).size());
    return most;
}

void setWordsAtOnce(timeline::Project& project, const std::string& language, int words) {
    // Without spaces there is nothing to cut at any more.
    if (!writesSpaces(language)) return;
    const std::vector<Cue> cues = fromProject(project, language);
    if (!cues.empty()) addToProject(project, regroup(cues, limitsFor(language, words)), true, language);
}

}  // namespace kortavo::captions
