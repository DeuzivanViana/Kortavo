#include "vision/person_net.h"

// The assembler puts the file into the program, as src/platform/own_fonts.cpp does with the fonts. KORTAVO_PERSON_MODEL is
// its path, from CMakeLists.txt.
__asm__(".pushsection .rodata\n.balign 16\n"
        ".hidden kortavo_person_model\n.global kortavo_person_model\nkortavo_person_model:\n"
        ".incbin \"" KORTAVO_PERSON_MODEL "\"\n"
        ".hidden kortavo_person_model_end\n.global kortavo_person_model_end\nkortavo_person_model_end:\n.byte 0\n.popsection\n");
extern "C" __attribute__((visibility("hidden"))) const std::byte kortavo_person_model[], kortavo_person_model_end[];

namespace kortavo::vision {

std::span<const std::byte> ownPersonModel() { return {kortavo_person_model, kortavo_person_model_end}; }

}  // namespace kortavo::vision
