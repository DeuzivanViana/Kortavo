#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "timeline/properties.h"
#include "ui/painter.h"

namespace kortavo::ui {

// How an animated number appears on the screen: its name, its slider, and its value in words. What a shape makes of its
// dials decides about theirs.
class PropertyView {
public:
    PropertyView(const timeline::Property& property, const timeline::Clip& clip);

    bool exists() const { return !label.empty(); }
    // The slider of a factor goes by doublings.
    SliderRange slider() const;
    float toSlider(float value) const;
    float fromSlider(float place) const;
    std::string text(float value) const;
    // With a tenth where there is one, for who places things exactly.
    std::string exact(float value) const;
    // The value someone typed, with or without its unit, kept within what the slider allows. None when it is no number.
    std::optional<float> parsed(std::string_view text) const;

    std::string label;
    std::string owner;  // the effect it belongs to, if any

private:
    float from_, to_, neutral_;
    timeline::Unit unit_;
};

}  // namespace kortavo::ui
