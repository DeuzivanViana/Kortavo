#include "speech/voice_finder.h"

#include <whisper.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <span>

// The assembler puts the file into the program, as src/vision/own_model.cpp does with the model that finds people.
// KORTAVO_VOICE_MODEL is its path, from CMakeLists.txt: Silero VAD 6.2 (MIT) as whisper.cpp reads it.
__asm__(".pushsection .rodata\n.balign 16\n"
        ".hidden kortavo_voice_model\n.global kortavo_voice_model\nkortavo_voice_model:\n"
        ".incbin \"" KORTAVO_VOICE_MODEL "\"\n"
        ".hidden kortavo_voice_model_end\n.global kortavo_voice_model_end\nkortavo_voice_model_end:\n.byte 0\n.popsection\n");
extern "C" __attribute__((visibility("hidden"))) const std::byte kortavo_voice_model[], kortavo_voice_model_end[];

namespace kortavo::speech {
namespace {

using Network = std::unique_ptr<whisper_vad_context, decltype(&whisper_vad_free)>;
using Voices = std::unique_ptr<whisper_vad_segments, decltype(&whisper_vad_free_segments)>;

constexpr size_t kAtOnce = captions::Speech::kRate * 60;  // between two looks at whether the user has had enough

Network openNetwork() {
    std::span<const std::byte> left{kortavo_voice_model, kortavo_voice_model_end};
    whisper_model_loader loader{};
    loader.context = &left;
    loader.read = [](void* of, void* to, size_t size) {
        auto& left = *static_cast<std::span<const std::byte>*>(of);
        const size_t count = std::min(size, left.size());
        std::memcpy(to, left.data(), count);
        left = left.subspan(count);
        return count;
    };
    loader.eof = [](void* of) { return static_cast<std::span<const std::byte>*>(of)->empty(); };
    loader.close = [](void*) {};
    whisper_vad_context_params params = whisper_vad_default_context_params();
    params.n_threads = 1;  // so small that more would wait for each other
    params.use_gpu = false;
    return {whisper_vad_init_with_params(&loader, params), whisper_vad_free};
}

// Rather a noise too many than a word too few: what is not found here nobody writes.
whisper_vad_params carefully() {
    whisper_vad_params params = whisper_vad_default_params();
    params.threshold = 0.35f;
    params.min_speech_duration_ms = 100;
    return params;
}

}  // namespace

std::vector<captions::Stretch> findVoices(const captions::Speech& speech, const Progress& progress) {
    constexpr double kTick = captions::Speech::kRate / 100.0;  // it counts hundredths
    const Network network = openNetwork();
    if (!network) return {};
    std::vector<captions::Stretch> found;
    for (size_t at = 0; at < speech.samples.size(); at += kAtOnce) {
        if (progress.cancelled()) return {};
        const size_t count = std::min(kAtOnce, speech.samples.size() - at);
        const Voices voices(whisper_vad_segments_from_samples(network.get(), carefully(), speech.samples.data() + at, static_cast<int>(count)), whisper_vad_free_segments);
        if (!voices) return {};
        for (int i = 0; i < whisper_vad_segments_n_segments(voices.get()); i++) {
            const auto from = static_cast<size_t>(whisper_vad_segments_get_segment_t0(voices.get(), i) * kTick), to = static_cast<size_t>(whisper_vad_segments_get_segment_t1(voices.get(), i) * kTick);
            if (from < std::min(to, count)) found.push_back({at + from, std::min(to, count) - from});
        }
    }
    return found;
}

}  // namespace kortavo::speech
