#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "base/progress.h"
#include "media/media_library.h"

namespace kortavo::audio {

// How loud a part of a file is for the ear: the average of what is not silence, and its loudest sample.
struct Loudness {
    float level = 0, peak = 0;
};

// How loud each hundredth of a second of a file is, to draw it. In pieces, since a long file takes its time: those that
// are not made yet are null.
struct Waveform {
    static constexpr int kPerSecond = 100;
    static constexpr Micros kPieceLength = 10 * kSecond;
    static constexpr size_t kPerPiece = 10 * kPerSecond;

    // From 0 to 255.
    struct Piece {
        std::array<uint8_t, kPerPiece> peaks{}, levels{};
    };
    std::vector<std::shared_ptr<const Piece>> pieces;

    // The loudest sample between two times and the average, silence included. Nothing where no piece is made.
    std::optional<Loudness> between(Micros from, Micros to) const;
};

// The piece that begins where the reader is; behind the end of the sound there is silence. Nothing when it was cancelled
// or the decoder has failed.
std::optional<Waveform::Piece> waveformPiece(media::AudioReader& reader, const Progress& progress);

Loudness loudnessOf(media::AudioReader& reader, Micros from, Micros to, Progress& progress);

}  // namespace kortavo::audio
