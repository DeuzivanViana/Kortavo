#include "edit/look_parts.h"

#include <array>

namespace kortavo::edit {
namespace {

using timeline::Clip;
using timeline::Project;
using timeline::TextContent;
using timeline::TrackKind;

bool isText(const Clip& clip) { return clip.as<TextContent>() != nullptr; }
// Something to look at, or an effect over what is below it.
bool isSeen(const Project& project, const Clip& clip) { return project.trackOf(clip.id)->kind != TrackKind::Audio && clip.as<timeline::CameraContent>() == nullptr; }
bool isPicture(const Project& project, const Clip& clip) { return isSeen(project, clip) && clip.as<timeline::EffectContent>() == nullptr; }
bool isMedia(const Project& project, const Clip& clip) { return isPicture(project, clip) && clip.as<timeline::MediaContent>() != nullptr; }

bool takesText(const Project&, const Clip& clip) { return isText(clip); }
bool takesColors(const Project& project, const Clip& clip) { return isSeen(project, clip) && !isText(clip); }
bool takesMask(const Project& project, const Clip& clip) { return isPicture(project, clip) && !isText(clip) && clip.as<timeline::ModelContent>() == nullptr; }
bool takesKey(const Project& project, const Clip& clip) { return isPicture(project, clip) && (isMedia(project, clip) || clip.as<timeline::GroupContent>() != nullptr); }
bool takesSolid(const Project& project, const Clip& clip) { return isPicture(project, clip) && clip.as<timeline::ModelContent>() == nullptr; }

void giveText(const Clip& from, Clip& to) {
    const auto* like = from.as<TextContent>();
    auto* text = to.as<TextContent>();
    if (like == nullptr || text == nullptr) return;
    text->style = like->style;
    text->karaoke = like->karaoke;
}

void giveColors(const Clip& from, Clip& to) {
    to.look.adjust = from.look.adjust;
    to.look.grading = from.look.grading;
}

// Stretches that a shorter clip does not reach are for all of it.
void giveEffects(const Clip& from, Clip& to) {
    to.look.effects = from.look.effects;
    for (timeline::EffectUse& use : to.look.effects) {
        if (use.from >= to.duration) use.from = use.to = 0;
        if (use.to >= to.duration) use.to = 0;
        timeline::dropPointsAfter(use.timing, to.duration);
    }
}

// Where it is, without how much one sees through it.
void givePlace(const Clip& from, Clip& to) {
    const timeline::Animated opacity = to.look.transform.opacity;
    to.look.transform = from.look.transform;
    to.look.transform.opacity = opacity;
}

void giveBlend(const Clip& from, Clip& to) {
    to.look.blend = from.look.blend;
    to.look.transform.opacity = from.look.transform.opacity;
}

constexpr std::array<LookPartEntry, 11> kParts{{
    {LookPart::Text, "Text style", takesText, giveText},
    {LookPart::Filter, "Filter", takesColors, [](const Clip& from, Clip& to) { to.look.filter = from.look.filter; }},
    {LookPart::Adjust, "Adjustments", takesColors, giveColors},
    {LookPart::Effects, "Effects", isSeen, giveEffects},
    {LookPart::Animation, "Animation", isPicture, [](const Clip& from, Clip& to) { to.look.motion = from.look.motion; }},
    {LookPart::Blend, "Opacity and blend", isPicture, giveBlend},
    {LookPart::Place, "Position and size", isPicture, givePlace},
    {LookPart::Crop, "Crop", isMedia, [](const Clip& from, Clip& to) { to.look.crop = from.look.crop; }},
    {LookPart::Mask, "Mask", takesMask, [](const Clip& from, Clip& to) { to.look.mask = from.look.mask; }},
    {LookPart::Key, "Green screen", takesKey, [](const Clip& from, Clip& to) { to.look.chroma = from.look.chroma; }},
    {LookPart::Solid, "3D volume", takesSolid, [](const Clip& from, Clip& to) { to.look.solid = from.look.solid; }},
}};

}  // namespace

std::span<const LookPartEntry> lookParts() { return kParts; }

bool isSet(const LookPartEntry& entry, const Clip& clip) {
    // A new clip that is given the part is another one only when there is something in it.
    Clip fresh;
    fresh.duration = clip.duration;
    if (isText(clip)) fresh.content = TextContent{};
    const Clip before = fresh;
    entry.give(clip, fresh);
    return !(fresh == before);
}

}  // namespace kortavo::edit
