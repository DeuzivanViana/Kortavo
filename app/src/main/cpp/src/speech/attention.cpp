#include "speech/attention.h"

#include <array>
#include <cstdint>
#include <fstream>

namespace kortavo::speech {
namespace {

// What a file with a model begins with.
struct Header {
    int32_t magic, words, soundLength, soundWidth, soundHeads, soundLayers, textLength, textWidth, textHeads, textLayers, pitches, kind;
};
constexpr int32_t kMagic = 0x67676d6c;
constexpr int32_t kEnglishOnly = 51864, kManyLanguages = 51865, kThirdLarge = 51866;  // how many words a model knows

// In each model a few parts are known to follow the voice. whisper.cpp has the list, and has to be told which model it is.
struct Known {
    int32_t soundLayers, textLayers, words;
    whisper_alignment_heads_preset heads;
};
constexpr std::array kKnown = std::to_array<Known>({
    {4, 4, kEnglishOnly, WHISPER_AHEADS_TINY_EN},
    {4, 4, kManyLanguages, WHISPER_AHEADS_TINY},
    {6, 6, kEnglishOnly, WHISPER_AHEADS_BASE_EN},
    {6, 6, kManyLanguages, WHISPER_AHEADS_BASE},
    {12, 12, kEnglishOnly, WHISPER_AHEADS_SMALL_EN},
    {12, 12, kManyLanguages, WHISPER_AHEADS_SMALL},
    {24, 24, kEnglishOnly, WHISPER_AHEADS_MEDIUM_EN},
    {24, 24, kManyLanguages, WHISPER_AHEADS_MEDIUM},
    {32, 32, kManyLanguages, WHISPER_AHEADS_LARGE_V2},
    {32, 32, kThirdLarge, WHISPER_AHEADS_LARGE_V3},
    {32, 4, kThirdLarge, WHISPER_AHEADS_LARGE_V3_TURBO},
});

}  // namespace

whisper_context_params attentive(const std::string& file) {
    whisper_context_params params = whisper_context_default_params();
    params.use_gpu = false;
    Header header{};
    std::ifstream(file, std::ios::binary).read(reinterpret_cast<char*>(&header), sizeof header);
    if (header.magic != kMagic || header.textLayers < 1) return params;
    params.flash_attn = false;  // the quicker way does not tell where it listens
    params.dtw_token_timestamps = true;
    params.dtw_aheads_preset = WHISPER_AHEADS_N_TOP_MOST;  // of an unknown model the last layer, which follows it well enough
    params.dtw_n_top = 1;
    for (const Known& known : kKnown) {
        if (known.soundLayers == header.soundLayers && known.textLayers == header.textLayers && known.words == header.words) params.dtw_aheads_preset = known.heads;
    }
    return params;
}

}  // namespace kortavo::speech
