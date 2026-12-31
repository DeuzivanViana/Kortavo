#include "timeline/properties.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace kortavo::timeline {
namespace {

bool isCamera(const Clip& clip) { return clip.as<CameraContent>() != nullptr; }

// The ways to a number: which kinds of clips have it, and where it is.
template <Animated Transform::* member>
Animated* place(Clip& clip) { return clip.as<EffectContent>() == nullptr && !isCamera(clip) ? &(clip.look.transform.*member) : nullptr; }

// Of what is flat: a body has its own width, height and thickness.
template <Animated Transform::* member>
Animated* flat(Clip& clip) { return clip.as<ModelContent>() == nullptr ? place<member>(clip) : nullptr; }

template <Animated AdjustmentsOf<Animated>::* member>
Animated* adjust(Clip& clip) { return clip.as<TextContent>() == nullptr && !isCamera(clip) ? &(clip.look.adjust.*member) : nullptr; }

template <size_t hue, Animated HueShiftOf<Animated>::* member>
Animated* shift(Clip& clip) { return clip.as<TextContent>() == nullptr && !isCamera(clip) ? &(clip.look.grading.hues[hue].*member) : nullptr; }

template <Animated MaskOf<Animated>::* member>
Animated* mask(Clip& clip) { return clip.as<TextContent>() == nullptr && clip.as<EffectContent>() == nullptr && clip.as<ModelContent>() == nullptr && !isCamera(clip) ? &(clip.look.mask.*member) : nullptr; }

template <Animated ChromaKeyOf<Animated>::* member>
Animated* key(Clip& clip) { return clip.as<MediaContent>() == nullptr && clip.as<GroupContent>() == nullptr ? nullptr : &(clip.look.chroma.*member); }

template <Animated CutOutOf<Animated>::* member>
Animated* cutOut(Clip& clip) { return clip.as<MediaContent>() == nullptr ? nullptr : &(clip.look.cutOut.*member); }

template <Animated SolidOf<Animated>::* member>
Animated* solid(Clip& clip) { return clip.as<ModelContent>() != nullptr || clip.as<EffectContent>() != nullptr || isCamera(clip) ? nullptr : &(clip.look.solid.*member); }

template <typename Kind, Animated Kind::* member>
Animated* of(Clip& clip) {
    auto* content = clip.as<Kind>();
    return content == nullptr ? nullptr : &(content->*member);
}
template <Animated ShapeContent::* member>
constexpr auto shape = of<ShapeContent, member>;
template <Animated ModelContent::* member>
constexpr auto model = of<ModelContent, member>;
template <Animated BackdropContent::* member>
constexpr auto backdrop = of<BackdropContent, member>;
template <Animated CameraContent::* member>
constexpr auto camera = of<CameraContent, member>;

template <size_t number>
Animated* dial(Clip& clip) {
    auto* content = clip.as<ShapeContent>();
    return content == nullptr ? nullptr : &content->dials[number];
}

template <size_t number>
Animated* patternDial(Clip& clip) {
    auto* content = clip.as<BackdropContent>();
    return content == nullptr ? nullptr : &content->dials[number];
}

bool isBent(const Clip& clip) { return !clip.as<BackdropContent>()->warp.empty(); }
bool isMasked(const Clip& clip) { return clip.look.mask.shape != MaskShape::None; }
bool isKeyed(const Clip& clip) { return clip.look.chroma.on; }
bool isKeyedExactly(const Clip& clip) { return isKeyed(clip) && clip.look.chroma.method == KeyMethod::Exact; }
bool isCutOut(const Clip& clip) { return clip.look.cutOut.on; }
bool isThick(const Clip& clip) { return clip.look.solid.depth.isAnimated() || clip.look.solid.depth.base() > 0; }
bool hasLine(const Clip& clip) { return clip.as<ShapeContent>()->stroke.isAnimated() || clip.as<ShapeContent>()->stroke.base() > 0; }
bool hasCopies(const Clip& clip) { return clip.as<ShapeContent>()->copies.isAnimated() || clip.as<ShapeContent>()->copies.base() > 1; }
bool hasGradient(const Clip& clip) { return clip.as<ShapeContent>()->fill == Fill::Linear; }

constexpr Property kProperties[] = {
    {"x", "Position X", -2, 2, 0, Unit::Signed, place<&Transform::x>},
    {"y", "Position Y", -2, 2, 0, Unit::Signed, place<&Transform::y>},
    {"scale", "Size", 0.05f, 12, 1, Unit::Factor, place<&Transform::scale>},
    {"stretch-x", "Stretch X", 0.05f, 8, 1, Unit::Factor, flat<&Transform::stretchX>},
    {"stretch-y", "Stretch Y", 0.05f, 8, 1, Unit::Factor, flat<&Transform::stretchY>},
    {"rotation", "Angle", -180, 180, 0, Unit::Degrees, place<&Transform::rotation>},
    {"slant-x", "Skew X", -80, 80, 0, Unit::Degrees, flat<&Transform::slantX>},
    {"slant-y", "Skew Y", -80, 80, 0, Unit::Degrees, flat<&Transform::slantY>},
    {"opacity", "Opacity", 0, 1, 1, Unit::Percent, [](Clip& clip) { return isCamera(clip) ? nullptr : &clip.look.transform.opacity; }},
    {"tilt-x", "Tilt X", -180, 180, 0, Unit::Degrees, place<&Transform::tiltX>},
    {"tilt-y", "Tilt Y", -180, 180, 0, Unit::Degrees, place<&Transform::tiltY>},
    {"z", "Depth", -5, 5, 0, Unit::Signed, place<&Transform::z>},
    {"blur", "Blur", 0, 1, 0, Unit::Percent, place<&Transform::blur>},
    {"volume", "Volume", 0, 2, 1, Unit::Percent, [](Clip& clip) { return clip.as<MediaContent>() == nullptr && clip.as<GroupContent>() == nullptr ? nullptr : &clip.sound.volume; }},

    {"filter", "Filter", 0, 1, 0, Unit::Percent, [](Clip& clip) { return &clip.look.filter.amount; }, [](const Clip& clip) { return !clip.look.filter.id.empty(); }},

    {"lut", "LUT", 0, 1, 0, Unit::Percent, [](Clip& clip) { return &clip.look.grading.lutAmount; }, [](const Clip& clip) { return clip.look.grading.lut != AssetId::None; }},

    {"width", "Width", 0.01f, 2, 0.3f, Unit::Percent, shape<&ShapeContent::width>},
    {"height", "Height", 0.01f, 2, 0.3f, Unit::Percent, shape<&ShapeContent::height>},
    {"dial-1", "Form 1", 0, 1, 0, Unit::Percent, dial<0>},
    {"dial-2", "Form 2", 0, 1, 0, Unit::Percent, dial<1>},
    {"dial-3", "Form 3", 0, 1, 0, Unit::Percent, dial<2>},
    {"corner", "Round", 0, 1, 0, Unit::Percent, shape<&ShapeContent::corner>},
    {"gradient", "Direction", -180, 180, 0, Unit::Degrees, shape<&ShapeContent::gradient>, hasGradient},
    {"stroke", "Width", 0, 1, 0, Unit::Percent, shape<&ShapeContent::stroke>},
    {"trim-from", "Starts at", 0, 1, 0, Unit::Percent, shape<&ShapeContent::trimFrom>, hasLine},
    {"trim-to", "Ends at", 0, 1, 1, Unit::Percent, shape<&ShapeContent::trimTo>, hasLine},
    {"trim-shift", "Runs", -2, 2, 0, Unit::Signed, shape<&ShapeContent::trimShift>, hasLine},
    {"dash", "Dashes", 0, 0.5f, 0, Unit::Percent, shape<&ShapeContent::dash>, hasLine},
    {"glow", "Glow", 0, 1, 0, Unit::Percent, shape<&ShapeContent::glow>},
    {"copies", "Copies", 1, 24, 1, Unit::Count, shape<&ShapeContent::copies>},
    {"around", "Circle", 0, 1, 0, Unit::Percent, shape<&ShapeContent::around>, hasCopies},
    {"step-x", "Step across", -0.5f, 0.5f, 0, Unit::Signed, shape<&ShapeContent::stepX>, hasCopies},
    {"step-y", "Step down", -0.5f, 0.5f, 0, Unit::Signed, shape<&ShapeContent::stepY>, hasCopies},
    {"step-turn", "Step turn", -180, 180, 0, Unit::Degrees, shape<&ShapeContent::stepTurn>, hasCopies},
    {"step-scale", "Step size", 0.5f, 1.5f, 1, Unit::Percent, shape<&ShapeContent::stepScale>, hasCopies},
    {"step-opacity", "Step fade", 0.3f, 1, 1, Unit::Percent, shape<&ShapeContent::stepOpacity>, hasCopies},

    {"pattern-dial-1", "Pattern 1", 0, 1, 0, Unit::Percent, patternDial<0>},
    {"pattern-dial-2", "Pattern 2", 0, 1, 0, Unit::Percent, patternDial<1>},
    {"pattern-dial-3", "Pattern 3", 0, 1, 0, Unit::Percent, patternDial<2>},
    {"pattern-zoom", "Zoom", 0.25f, 4, 1, Unit::Factor, backdrop<&BackdropContent::zoom>},
    {"pattern-turn", "Angle", -180, 180, 0, Unit::Degrees, backdrop<&BackdropContent::turn>},
    {"pattern-line", "Line", 0.0005f, 0.03f, 0.003f, Unit::Thousandths, backdrop<&BackdropContent::line>},
    {"pattern-glow", "Glow", 0, 1, 0, Unit::Percent, backdrop<&BackdropContent::glow>},
    {"pattern-bend", "Distortion", 0, 1, 0.5f, Unit::Percent, backdrop<&BackdropContent::bend>, isBent},
    {"pattern-bend-size", "Its size", 0.25f, 4, 1, Unit::Factor, backdrop<&BackdropContent::bendSize>, isBent},

    {"model-width", "Width", 0.02f, 4, 1, Unit::Factor, model<&ModelContent::width>},
    {"model-height", "Height", 0.02f, 4, 1, Unit::Factor, model<&ModelContent::height>},
    {"model-depth", "Thickness", 0.02f, 4, 1, Unit::Factor, model<&ModelContent::depth>},
    {"shine", "Shine", 0, 1, 0.4f, Unit::Percent, model<&ModelContent::shine>},

    {"camera-x", "Position X", -10, 10, 0, Unit::Signed, camera<&CameraContent::x>},
    {"camera-y", "Position Y", -10, 10, 0, Unit::Signed, camera<&CameraContent::y>},
    {"camera-depth", "Depth", -10, 10, 0, Unit::Signed, camera<&CameraContent::depth>},
    {"camera-z", "Forward", -6, 6, 0, Unit::Signed, camera<&CameraContent::z>},
    {"orbit-y", "Around", -180, 180, 0, Unit::Degrees, camera<&CameraContent::orbitY>},
    {"orbit-x", "Over", -89, 89, 0, Unit::Degrees, camera<&CameraContent::orbitX>},
    {"look-y", "Look aside", -180, 180, 0, Unit::Degrees, camera<&CameraContent::lookY>},
    {"look-x", "Look up", -89, 89, 0, Unit::Degrees, camera<&CameraContent::lookX>},
    {"roll", "Roll", -180, 180, 0, Unit::Degrees, camera<&CameraContent::roll>},
    {"lens", "Zoom", 0.3f, 5, 1, Unit::Factor, camera<&CameraContent::lens>},
    {"soften", "Out of focus", 0, 1, 0, Unit::Percent, camera<&CameraContent::soften>},
    {"focus", "Sharp at", 0.1f, 8, 1.5f, Unit::Number, camera<&CameraContent::focus>},
    {"fog", "Fog", 0, 1, 0, Unit::Percent, camera<&CameraContent::fog>},
    {"light-turn", "Light aside", -180, 180, -35, Unit::Degrees, camera<&CameraContent::lightTurn>},
    {"light-height", "Light above", -90, 90, 40, Unit::Degrees, camera<&CameraContent::lightHeight>},
    {"ambience", "In the shade", 0, 1, 0.35f, Unit::Percent, camera<&CameraContent::ambience>},

    {"mask-size", "Mask size", 0.05f, 2, 0.6f, Unit::Percent, mask<&MaskOf<Animated>::size>, isMasked},
    {"mask-feather", "Soft edge", 0, 1, 0, Unit::Percent, mask<&MaskOf<Animated>::feather>, isMasked},
    {"mask-x", "Mask X", -1, 1, 0, Unit::Signed, mask<&MaskOf<Animated>::x>, isMasked},
    {"mask-y", "Mask Y", -1, 1, 0, Unit::Signed, mask<&MaskOf<Animated>::y>, isMasked},
    {"mask-turn", "Mask turn", -180, 180, 0, Unit::Degrees, mask<&MaskOf<Animated>::rotation>, isMasked},

    {"key-reach", "Reach", 0, 1, 0.45f, Unit::Percent, key<&ChromaKeyOf<Animated>::reach>, isKeyed},
    {"key-soft", "Soft range", 0, 1, 0.3f, Unit::Percent, key<&ChromaKeyOf<Animated>::softness>, isKeyed},
    {"key-light", "Light counts", 0, 1, 0, Unit::Percent, key<&ChromaKeyOf<Animated>::light>, isKeyedExactly},
    {"key-black", "Clip black", 0, 0.95f, 0, Unit::Percent, key<&ChromaKeyOf<Animated>::black>, isKeyed},
    {"key-white", "Clip white", 0.05f, 1, 1, Unit::Percent, key<&ChromaKeyOf<Animated>::white>, isKeyed},
    {"key-shrink", "Shrink", -1, 1, 0, Unit::Signed, key<&ChromaKeyOf<Animated>::shrink>, isKeyed},
    {"key-feather", "Feather", 0, 1, 0, Unit::Percent, key<&ChromaKeyOf<Animated>::feather>, isKeyed},
    {"key-spill", "Take off", 0, 1, 1, Unit::Percent, key<&ChromaKeyOf<Animated>::spill>, isKeyed},
    {"key-keep", "Keep hues", 0, 1, 0.5f, Unit::Percent, key<&ChromaKeyOf<Animated>::keep>, isKeyed},

    {"cut-shrink", "Shrink", -1, 1, 0, Unit::Signed, cutOut<&CutOutOf<Animated>::shrink>, isCutOut},
    {"cut-feather", "Feather", 0, 1, 0, Unit::Percent, cutOut<&CutOutOf<Animated>::feather>, isCutOut},

    {"solid-depth", "Thickness", 0, 1, 0, Unit::Percent, solid<&SolidOf<Animated>::depth>},
    {"solid-taper", "Far end", -1, 1, 0, Unit::Signed, solid<&SolidOf<Animated>::taper>, isThick},
    {"solid-shade", "Shade", 0, 1, 0.6f, Unit::Percent, solid<&SolidOf<Animated>::shade>, isThick},

    {"exposure", "Exposure", -1, 1, 0, Unit::Signed, adjust<&AdjustmentsOf<Animated>::exposure>},
    {"contrast", "Contrast", -1, 1, 0, Unit::Signed, adjust<&AdjustmentsOf<Animated>::contrast>},
    {"saturation", "Saturation", -1, 1, 0, Unit::Signed, adjust<&AdjustmentsOf<Animated>::saturation>},
    {"temperature", "Warmth", -1, 1, 0, Unit::Signed, adjust<&AdjustmentsOf<Animated>::temperature>},
    {"tint", "Tint", -1, 1, 0, Unit::Signed, adjust<&AdjustmentsOf<Animated>::tint>},
    {"highlights", "Highlights", -1, 1, 0, Unit::Signed, adjust<&AdjustmentsOf<Animated>::highlights>},
    {"shadows", "Shadows", -1, 1, 0, Unit::Signed, adjust<&AdjustmentsOf<Animated>::shadows>},
    {"fade", "Fade", -1, 1, 0, Unit::Signed, adjust<&AdjustmentsOf<Animated>::fade>},
    {"sharpness", "Sharpness", 0, 1, 0, Unit::Percent, adjust<&AdjustmentsOf<Animated>::sharpness>},
    {"vignette", "Vignette", 0, 1, 0, Unit::Percent, adjust<&AdjustmentsOf<Animated>::vignette>},
    {"grain", "Grain", 0, 1, 0, Unit::Percent, adjust<&AdjustmentsOf<Animated>::grain>},
};

// ---------------------------------------------------------------- the stack of effects

template <size_t place>
Animated* amountOf(Clip& clip) { return place < clip.look.effects.size() ? &clip.look.effects[place].amount : nullptr; }

template <size_t place, size_t dial>
Animated* dialOf(Clip& clip) { return place < clip.look.effects.size() ? &clip.look.effects[place].dials[dial] : nullptr; }

constexpr size_t kEach = 4;  // numbers of one effect
constexpr std::string_view kEffectIds[kMostEffects][kEach] = {
    {"effect-1", "effect-1-dial-1", "effect-1-dial-2", "effect-1-dial-3"}, {"effect-2", "effect-2-dial-1", "effect-2-dial-2", "effect-2-dial-3"},
    {"effect-3", "effect-3-dial-1", "effect-3-dial-2", "effect-3-dial-3"}, {"effect-4", "effect-4-dial-1", "effect-4-dial-2", "effect-4-dial-3"},
    {"effect-5", "effect-5-dial-1", "effect-5-dial-2", "effect-5-dial-3"}, {"effect-6", "effect-6-dial-1", "effect-6-dial-2", "effect-6-dial-3"},
    {"effect-7", "effect-7-dial-1", "effect-7-dial-2", "effect-7-dial-3"}, {"effect-8", "effect-8-dial-1", "effect-8-dial-2", "effect-8-dial-3"},
};

template <size_t place>
void addEffect(std::vector<Property>& all) {
    const auto& ids = kEffectIds[place];
    all.push_back({ids[0], "Strength", 0, 1, 0, Unit::Percent, amountOf<place>});
    // Their names and ranges are those of the entry of the effect.
    all.push_back({ids[1], "Dial 1", 0, 1, 0, Unit::Percent, dialOf<place, 0>});
    all.push_back({ids[2], "Dial 2", 0, 1, 0, Unit::Percent, dialOf<place, 1>});
    all.push_back({ids[3], "Dial 3", 0, 1, 0, Unit::Percent, dialOf<place, 2>});
}

// ---------------------------------------------------------------- the hues

constexpr size_t kOfHue = 3;  // numbers of one hue
constexpr std::string_view kHueIds[kHues.size()][kOfHue] = {
    {"hue-1-turn", "hue-1-saturation", "hue-1-lightness"}, {"hue-2-turn", "hue-2-saturation", "hue-2-lightness"}, {"hue-3-turn", "hue-3-saturation", "hue-3-lightness"},
    {"hue-4-turn", "hue-4-saturation", "hue-4-lightness"}, {"hue-5-turn", "hue-5-saturation", "hue-5-lightness"}, {"hue-6-turn", "hue-6-saturation", "hue-6-lightness"},
    {"hue-7-turn", "hue-7-saturation", "hue-7-lightness"}, {"hue-8-turn", "hue-8-saturation", "hue-8-lightness"},
};

// Two dozen numbers, of which most clips change none: only those that do something are among all that can move.
template <size_t hue, Animated HueShiftOf<Animated>::* member>
bool isShifted(const Clip& clip) {
    const Animated& value = clip.look.grading.hues[hue].*member;
    return value.isAnimated() || value.base() != 0;
}

template <size_t hue>
void addHue(std::vector<Property>& all) {
    using Shift = HueShiftOf<Animated>;
    const auto& ids = kHueIds[hue];
    all.push_back({ids[0], "Hue", -1, 1, 0, Unit::Signed, shift<hue, &Shift::hue>, isShifted<hue, &Shift::hue>});
    all.push_back({ids[1], "Saturation", -1, 1, 0, Unit::Signed, shift<hue, &Shift::saturation>, isShifted<hue, &Shift::saturation>});
    all.push_back({ids[2], "Lightness", -1, 1, 0, Unit::Signed, shift<hue, &Shift::lightness>, isShifted<hue, &Shift::lightness>});
}

std::vector<Property> allProperties() {
    std::vector<Property> all(std::begin(kProperties), std::end(kProperties));
    [&]<size_t... places>(std::index_sequence<places...>) { (addEffect<places>(all), ...); }(std::make_index_sequence<kMostEffects>{});
    [&]<size_t... hues>(std::index_sequence<hues...>) { (addHue<hues>(all), ...); }(std::make_index_sequence<kHues.size()>{});
    return all;
}

}  // namespace

std::span<const Property> properties() {
    static const std::vector<Property> all = allProperties();
    return all;
}

const Property& effectAmount(size_t place) { return properties()[std::size(kProperties) + place * kEach]; }
const Property& effectDial(size_t place, size_t dial) { return properties()[std::size(kProperties) + place * kEach + 1 + dial]; }
const Property& hueShift(size_t hue, size_t number) { return properties()[std::size(kProperties) + kMostEffects * kEach + hue * kOfHue + number]; }

const Property& property(std::string_view id) {
    const std::span<const Property> all = properties();
    const auto found = std::find_if(all.begin(), all.end(), [id](const Property& p) { return p.id == id; });
    return found == all.end() ? all.front() : *found;
}

}  // namespace kortavo::timeline
