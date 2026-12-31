#include "ui/clip_name.h"

#include "model/forms.h"
#include "render/catalog.h"

namespace kortavo::ui {

std::string nameOf(const timeline::Project& project, const timeline::Clip& clip) {
    struct Name {
        const timeline::Project& project;
        const timeline::Clip& clip;
        std::string operator()(const timeline::MediaContent& media) const {
            const timeline::Asset* asset = project.asset(media.asset);
            return asset == nullptr ? "Missing file" : asset->name;
        }
        std::string operator()(const timeline::TextContent& text) const { return text.text.empty() ? "(empty)" : text.text.substr(0, text.text.find('\n')); }
        std::string operator()(const timeline::ShapeContent& shape) const {
            const auto* entry = render::findOutline(shape.outline);
            return entry == nullptr ? "Shape" : std::string(entry->label);
        }
        std::string operator()(const timeline::BackdropContent& backdrop) const {
            const auto* pattern = render::findPattern(backdrop.pattern);
            return pattern == nullptr ? "Background" : std::string(pattern->label);
        }
        std::string operator()(const timeline::ModelContent& model) const {
            if (const auto* form = model::findForm(model.form)) return std::string(form->label);
            const timeline::Asset* asset = project.asset(model.asset);
            return asset == nullptr ? "Missing file" : asset->name;
        }
        std::string operator()(const timeline::CameraContent&) const { return "Camera"; }
        std::string operator()(const timeline::GroupContent& group) const {
            size_t layers = 0;
            for (const timeline::Track& track : group.tracks) layers += track.clips.size();
            return group.name + "  \u00B7  " + std::to_string(layers) + (layers == 1 ? " layer" : " layers");
        }
        std::string operator()(const timeline::EffectContent&) const {
            std::string names;
            for (const timeline::EffectUse& use : clip.look.effects) {
                if (const auto* effect = render::findEffect(use.id)) names += (names.empty() ? "" : " + ") + std::string(effect->label);
            }
            if (!names.empty()) return names;
            if (const auto* filter = render::findFilter(clip.look.filter.id)) return std::string(filter->label);
            if (const timeline::Asset* lut = project.asset(clip.look.grading.lut)) return lut->name;
            return clip.look.adjust == decltype(clip.look.adjust){} && clip.look.grading == decltype(clip.look.grading){} ? "Nothing chosen yet" : "Adjustments";
        }
    };
    return std::visit(Name{project, clip}, clip.content);
}

}  // namespace kortavo::ui
