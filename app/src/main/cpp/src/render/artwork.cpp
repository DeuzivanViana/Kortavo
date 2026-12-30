#include "render/catalog.h"

namespace kortavo::render {
namespace {

constexpr NamedEntry kFonts[] = {
    // Of the system.
    {"sans", "Sans"}, {"serif", "Serif"}, {"mono", "Mono"}, {"script", "Script"}, {"hand", "Hand"}, {"caps", "Small caps"},
    {"typewriter", "Typewriter"},
    // In the folder fonts/.
    {"anton", "Anton"}, {"bebas", "Bebas Neue"}, {"montserrat", "Montserrat"}, {"poppins", "Poppins"}, {"oswald", "Oswald"}, {"archivo", "Archivo"},
    {"bangers", "Bangers"}, {"luckiest", "Luckiest"}, {"bungee", "Bungee"}, {"fredoka", "Fredoka"}, {"righteous", "Righteous"}, {"pacifico", "Pacifico"},
    {"lobster", "Lobster"}, {"caveat", "Caveat"}, {"marker", "Marker"}, {"playfair", "Playfair"}, {"abril", "Abril"}, {"orbitron", "Orbitron"},
    {"pixel", "Pixel"}, {"monoton", "Monoton"},
};

}  // namespace

std::span<const NamedEntry> fonts() { return kFonts; }

}  // namespace kortavo::render
