#include "platform/own_fonts.h"

#include <algorithm>
#include <iterator>

// The assembler puts the files into the program, so that they are there on every system without being unpacked.
// KORTAVO_FONTS is the folder, from CMakeLists.txt.
#define KORTAVO_FONT(name)                                          \
    __asm__(".pushsection .rodata\n.balign 16\n"                    \
            ".hidden kortavo_font_" #name "\n"                      \
            ".global kortavo_font_" #name "\n"                      \
            "kortavo_font_" #name ":\n"                             \
            ".incbin \"" KORTAVO_FONTS "/" #name ".ttf\"\n"         \
            ".hidden kortavo_font_end_" #name "\n"                  \
            ".global kortavo_font_end_" #name "\n"                  \
            "kortavo_font_end_" #name ":\n.byte 0\n.popsection\n"); \
    extern "C" __attribute__((visibility("hidden"))) const std::byte kortavo_font_##name[], kortavo_font_end_##name[];

KORTAVO_FONT(Anton)
KORTAVO_FONT(BebasNeue)
KORTAVO_FONT(Montserrat)
KORTAVO_FONT(Poppins)
KORTAVO_FONT(Oswald)
KORTAVO_FONT(ArchivoBlack)
KORTAVO_FONT(Bangers)
KORTAVO_FONT(LuckiestGuy)
KORTAVO_FONT(Bungee)
KORTAVO_FONT(Fredoka)
KORTAVO_FONT(Righteous)
KORTAVO_FONT(Pacifico)
KORTAVO_FONT(Lobster)
KORTAVO_FONT(Caveat)
KORTAVO_FONT(PermanentMarker)
KORTAVO_FONT(PlayfairDisplay)
KORTAVO_FONT(AbrilFatface)
KORTAVO_FONT(Orbitron)
KORTAVO_FONT(PressStart2P)
KORTAVO_FONT(Monoton)

namespace kortavo::platform {
namespace {

struct OwnFont {
    std::string_view id;
    const std::byte *begin, *end;
};

#define KORTAVO_OWN(id, name) OwnFont{id, kortavo_font_##name, kortavo_font_end_##name}

const OwnFont kOwn[] = {
    KORTAVO_OWN("anton", Anton),
    KORTAVO_OWN("bebas", BebasNeue),
    KORTAVO_OWN("montserrat", Montserrat),
    KORTAVO_OWN("poppins", Poppins),
    KORTAVO_OWN("oswald", Oswald),
    KORTAVO_OWN("archivo", ArchivoBlack),
    KORTAVO_OWN("bangers", Bangers),
    KORTAVO_OWN("luckiest", LuckiestGuy),
    KORTAVO_OWN("bungee", Bungee),
    KORTAVO_OWN("fredoka", Fredoka),
    KORTAVO_OWN("righteous", Righteous),
    KORTAVO_OWN("pacifico", Pacifico),
    KORTAVO_OWN("lobster", Lobster),
    KORTAVO_OWN("caveat", Caveat),
    KORTAVO_OWN("marker", PermanentMarker),
    KORTAVO_OWN("playfair", PlayfairDisplay),
    KORTAVO_OWN("abril", AbrilFatface),
    KORTAVO_OWN("orbitron", Orbitron),
    KORTAVO_OWN("pixel", PressStart2P),
    KORTAVO_OWN("monoton", Monoton),
};

}  // namespace

std::span<const std::byte> ownFont(std::string_view id) {
    const auto found = std::find_if(std::begin(kOwn), std::end(kOwn), [id](const OwnFont& font) { return font.id == id; });
    return found == std::end(kOwn) ? std::span<const std::byte>{} : std::span(found->begin, found->end);
}

}  // namespace kortavo::platform
