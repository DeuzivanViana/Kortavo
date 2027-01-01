#include <cmath>
#include <numbers>
#include <random>

#include "audio/pcm_converter.h"
#include "check.h"
#include "samples.h"
#include "media/exif.h"
#include "media/frame_pairs.h"
#include "media/media_library.h"
#include "media/picture_size.h"

using namespace kortavo;

namespace {

// The start of a JPEG whose Exif part says `orientation`, with its numbers in the byte order of `order`.
std::vector<uint8_t> photo(char order, uint8_t orientation) {
    const auto number = [&](int value, int bytes) {
        std::vector<uint8_t> out(static_cast<size_t>(bytes));
        for (int i = 0; i < bytes; i++) out[static_cast<size_t>(order == 'I' ? i : bytes - 1 - i)] = static_cast<uint8_t>(value >> (8 * i));
        return out;
    };
    std::vector<uint8_t> tiff{static_cast<uint8_t>(order), static_cast<uint8_t>(order)};
    const auto add = [&](const std::vector<uint8_t>& bytes) { tiff.insert(tiff.end(), bytes.begin(), bytes.end()); };
    add(number(42, 2));
    add(number(8, 4));       // where the directory is
    add(number(1, 2));       // one entry
    add(number(0x0112, 2));  // the orientation
    add(number(3, 2));       // a short
    add(number(1, 4));
    add(number(orientation, 2));
    add(number(0, 2));
    std::vector<uint8_t> file{0xFF, 0xD8, 0xFF, 0xE1, 0, static_cast<uint8_t>(2 + 6 + tiff.size()), 'E', 'x', 'i', 'f', 0, 0};
    file.insert(file.end(), tiff.begin(), tiff.end());
    return file;
}

int rotationOf(const std::vector<uint8_t>& file) { return media::exifRotation(file.data(), file.size()); }

}  // namespace

TEST(photos_are_turned_the_way_they_were_held) {
    for (const char order : {'I', 'M'}) {
        CHECK_EQ(0, rotationOf(photo(order, 1)));
        CHECK_EQ(180, rotationOf(photo(order, 3)));
        CHECK_EQ(90, rotationOf(photo(order, 6)));
        CHECK_EQ(270, rotationOf(photo(order, 8)));
    }
}

TEST(a_broken_photo_is_upright) {
    const std::vector<uint8_t> whole = photo('M', 6);
    for (size_t size = 0; size < whole.size() - 4; size++) CHECK_EQ(0, media::exifRotation(whole.data(), size));
    CHECK_EQ(0, rotationOf({'P', 'N', 'G', 0, 0, 0}));
}

TEST(a_picture_too_large_for_the_memory_is_known_before_it_is_unpacked) {
    using namespace std::string_literals;
    const auto is = [](const std::string& file, int64_t width, int64_t height) {
        const auto size = media::pictureSize(file);
        return size && size->width == width && size->height == height;
    };
    const std::string png = "\x89PNG\r\n\x1a\n\0\0\0\rIHDR"s, jpeg = "\xFF\xD8\xFF\xE0\0\4ab\xFF\xFF\xC2\0\x11\x08"s;
    const std::string webp = "RIFF\0\0\0\0WEBPVP8X\n\0\0\0\0\0\0\0"s;
    CHECK(is(png + "\0\0\1\0\0\0\0\2"s, 256, 2));
    CHECK(is(jpeg + "\0\2\1\0"s, 256, 2));
    CHECK(is(webp + "\xFF\0\0\1\0\0"s, 256, 2));
    CHECK(media::fitsInMemory(jpeg + "\x23\x28\x2E\xE0"s));                    // 12000 x 9000, the largest camera of a phone
    CHECK(!media::fitsInMemory(jpeg + "\xFF\xFF\xFF\xFF"s));                   // 65535 x 65535: 17 GB
    CHECK(!media::fitsInMemory(png + "\x7F\xFF\xFF\xFF\x7F\xFF\xFF\xFF"s));
    CHECK(media::fitsInMemory("GIF89a") && media::fitsInMemory(""));           // those who read it have their own say
    for (size_t size = 0; size < jpeg.size(); size++) CHECK(!media::pictureSize(jpeg.substr(0, size)));
}

TEST(sound_of_another_rate_keeps_its_length_and_pitch) {
    constexpr int kRate = 44'100;
    audio::PcmConverter converter(kRate, 1);
    std::vector<float> in(kRate), out;
    for (size_t i = 0; i < in.size(); i++) in[i] = static_cast<float>(std::sin(2 * std::numbers::pi * 440 * static_cast<double>(i) / kRate));
    // In uneven blocks, the way decoders give it.
    for (size_t at = 0; at < in.size();) {
        const size_t frames = std::min<size_t>(1000 + at % 77, in.size() - at);
        converter.convert(in.data() + at, frames, out);
        at += frames;
    }
    converter.finish(out);
    CHECK(std::abs(static_cast<int>(out.size() / 2) - media::kSampleRate) <= 2);
    int crossings = 0;
    float steepest = 0;
    for (size_t i = 2; i < out.size(); i += 2) {
        crossings += out[i - 2] < 0 && out[i] >= 0;
        steepest = std::max(steepest, std::abs(out[i] - out[i - 2]));
    }
    CHECK(std::abs(crossings - 440) <= 1);
    CHECK(steepest < 0.065f);  // no click between the blocks
}

TEST(high_tones_of_another_rate_stay_clean) {
    constexpr int kRate = 44'100;
    constexpr double kTone = 12'000;
    audio::PcmConverter converter(kRate, 1);
    std::vector<float> in(kRate / 2), out;
    for (size_t i = 0; i < in.size(); i++) in[i] = static_cast<float>(std::sin(2 * std::numbers::pi * kTone * static_cast<double>(i) / kRate));
    converter.convert(in.data(), in.size(), out);
    // What is left without the tone itself is noise.
    double sine = 0, cosine = 0, all = 0;
    const size_t from = 1000, count = 16'000;
    for (size_t i = from; i < from + count; i++) {
        const double angle = 2 * std::numbers::pi * kTone * static_cast<double>(i) / media::kSampleRate, value = out[i * 2];
        sine += value * std::sin(angle);
        cosine += value * std::cos(angle);
        all += value * value;
    }
    const double tone = 2 * (sine * sine + cosine * cosine) / count;
    CHECK(tone / count > 0.45);
    CHECK((all - tone) / all < 1e-5);
}

TEST(a_converter_knows_which_sound_it_was_made_for) {
    const audio::PcmConverter converter(44'100, 6);
    CHECK(converter.takes(44'100, 6));
    CHECK(!converter.takes(48'000, 6) && !converter.takes(44'100, 2));
    CHECK(audio::PcmConverter(0, 0).takes(0, 0));
}

TEST(the_middle_channel_is_heard_on_both_sides) {
    audio::PcmConverter converter(media::kSampleRate, 6);
    std::vector<float> in(6 * 100, 0.0f), out;
    for (size_t i = 0; i < 100; i++) in[i * 6 + 2] = 1;
    converter.convert(in.data(), 100, out);
    CHECK(out[100] > 0.3f);
    CHECK_EQ(out[100], out[101]);
}

TEST(a_walk_through_a_video_finds_every_picture) {
    for (const samples::PhoneDecoder::Traits traits : {samples::PhoneDecoder::Traits{}, samples::PhoneDecoder::Traits{.begins = 70'000}, samples::PhoneDecoder::Traits{.leftOut = 3}}) {
        samples::PhoneDecoder decoder(traits);
        media::FrameWalk walk(decoder);
        std::mt19937 random(5);
        for (int i = 0; i < 400; i++) {
            const Micros time = static_cast<Micros>(random() % 59'000'000);
            for (int turn = 0; turn < 2; turn++) {
                const auto patience = turn == 0 ? std::optional<media::FrameWalk::Clock::time_point>() : std::optional(media::FrameWalk::Clock::now());
                bool there = false;
                media::FramePtr frame;
                int calls = 0;
                for (; !there && calls < 200; calls++) frame = walk.to(time, patience, there);
                CHECK(there && frame);
                // The one before `time`, or the first there is.
                const Micros most = (traits.leftOut + 1) * traits.every + traits.begins;
                CHECK(frame && std::llabs(frame->time - time) <= most);
            }
        }
        const int before = decoder.seeks;
        for (int i = 0; i < 10; i++) {
            bool there = false;
            while (walk.to(i * 100, media::FrameWalk::Clock::now(), there) && !there) {}
        }
        CHECK(decoder.seeks <= before + 1);  // nothing lies before the first one
    }
}

TEST(two_pictures_next_to_each_other_are_read_without_going_back) {
    std::atomic<int> seeks{0};
    media::FramePairs pairs(std::make_unique<samples::PhoneVideo>(samples::PhoneDecoder::Traits{.begins = kSecond / 50, .length = 3 * kSecond}, seeks));
    const media::FramePair first = pairs.at(0, true);  // the file begins a little later
    CHECK_EQ(kSecond / 50, first.before->time);
    CHECK_EQ(0.0f, first.partOf(0));
    const int begun = seeks;
    media::FramePtr last;
    for (Micros time = 0; time < 3 * kSecond + kSecond / 5; time += kSecond / 120) {
        // Whoever stops asking for both, as where a clip gets faster, does not send the decoder back either.
        const media::FramePair pair = pairs.at(time, time % kSecond < kSecond / 2);
        CHECK(pair.before && (pair.before->time <= time + media::kFrameTolerance || time < kSecond / 50));
        if (pair.after) CHECK(pair.after->time > time && pair.after->time - pair.before->time <= kSecond / 30 + 1);
        last = pair.before;
    }
    CHECK_EQ(begun, seeks.load());
    CHECK(last->time > 3 * kSecond - kSecond / 20);
    CHECK(!pairs.at(3 * kSecond, true).after);  // nothing comes after the end
    const media::FramePair back = pairs.at(kSecond, true);
    CHECK(back.before->time <= kSecond && back.after->time > kSecond);
    CHECK(std::fabs(back.partOf((back.before->time + back.after->time) / 2) - 0.5f) < 0.01f);
}
