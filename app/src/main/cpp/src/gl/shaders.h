#pragma once

#include <initializer_list>
#include <string>
#include <string_view>

#include "render/catalog.h"

namespace kortavo::gl {

// Every shader counts rows from the top: (0, 0) is the top left corner of a picture, of textures and targets alike.
extern const std::string_view kQuadVertex;    // a rectangle anywhere on the canvas
extern const std::string_view kCanvasVertex;  // all of the target

std::string importShader(bool external);  // a frame of a file into a plain texture
std::string layerShader();
std::string solidShader();  // a layer with thickness, from its flat picture                // colors, mask, green screen, opacity
std::string copyShader();
std::string matteShader();                // finds what is see-through in the same picture on black and on white
std::string blurShader();
std::string effectShader(const render::EffectEntry& effect);
std::string transitionShader(const render::TransitionEntry& transition);
std::string shapeShader();
std::string maskShader();                 // how far each place of a picture is from the edge of a free mask
std::string pieceShader();
extern const std::string_view kBodyVertex;    // a body in space
std::string bodyShader();                  // its color, its picture and the light on it
std::string surfaceShader();               // the same for materials that say how light meets them (PBR)

// A pattern and what bends it, which are one program: pattern_shader.cpp.
struct BentPattern {
    BentPattern(const render::PatternEntry& pattern, const render::WarpEntry* warp);

    std::string id;
    const render::PatternEntry& pattern;
    const render::WarpEntry* warp;  // null: nothing
};
std::string patternShader(const BentPattern& bent);

// What every shader begins with, and what the entries of render/catalog.h may use.
extern const std::string_view kHeader, kTools;
std::string joined(std::initializer_list<std::string_view> parts);

}  // namespace kortavo::gl
