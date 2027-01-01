#include "speech/whisper_transcriber.h"

#include <whisper.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <map>
#include <memory>
#include <thread>

#include "base/files.h"
#include "base/text.h"
#include "captions/languages.h"
#include "captions/spoken_language.h"
#include "captions/voiced_sound.h"
#include "speech/voice_finder.h"

namespace kortavo::speech {
namespace {

using captions::Transcript;
using timeline::TimedWord;

constexpr Micros kTick = kSecond / 100;  // Whisper counts hundredths

using Whisper = std::unique_ptr<whisper_context, decltype(&whisper_free)>;

// What a run reports, as a part of the whole.
struct Part {
    Progress& progress;
    captions::TranscriptionWatch& watch;
    const captions::VoicedSound& sound;  // the watch is told the times in the whole of it
    double from, length;
};

// The sound of one run within all of it, and how far the run has come. Whisper hears a window of up to 30 seconds at a
// time and calls back rarely; the marks of time between its words tell the rest.
struct Run {
    Part part;
    Micros begins, length;
    std::atomic<Micros> window{0};    // where the one it hears now begins
    std::atomic<Micros> furthest{0};  // when whisper tries a window again, the bar waits for it

    void hasHeard(Micros until) {
        until = std::clamp<Micros>(until, 0, length);
        Micros before = furthest;
        while (before < until && !furthest.compare_exchange_weak(before, until)) {}
        if (before > until) return;
        part.watch.hasHeard(part.sound.timeOf(begins + until));
        if (length > 0) part.progress.report(part.from + part.length * static_cast<double>(until) / static_cast<double>(length));
    }
};

// As many threads as there are fast cores on most phones. The slow ones would only hold the others up.
int threads() { return std::clamp(static_cast<int>(std::thread::hardware_concurrency()) / 2, 1, 4); }

// "Small, Q5_1, 190 MB". The numbers are those of ggml_ftype.
std::string describe(whisper_context* whisper, const std::string& file) {
    static const std::map<int, const char*> kKinds{{0, "F32"}, {1, "F16"}, {2, "Q4_0"}, {3, "Q4_1"}, {7, "Q8_0"}, {8, "Q5_0"}, {9, "Q5_1"}};
    std::string text = whisper_model_type_readable(whisper);
    if (!text.empty()) text.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(text.front())));
    if (const auto kind = kKinds.find(whisper_model_ftype(whisper) % 1000); kind != kKinds.end()) text += std::string(", ") + kind->second;
    char size[32];
    std::snprintf(size, sizeof size, ", %.0f MB", static_cast<double>(files::sizeOf(file)) / 1e6);
    return text + size;
}

// Whisper writes "[Music]", "(applause)" or notes where nobody speaks.
bool isNoSpeech(std::string_view text) {
    text = trimmed(text);
    return text.empty() || text.front() == '[' || text.front() == '(' || text.front() == '*' || text.starts_with("♪");
}

bool isWholeText(std::string_view text) { return validUtf8(text).size() == text.size(); }

// Tokens are pieces of words, and can be pieces of letters. A space before a token begins a new word; in languages without
// spaces every whole letter may.
void addWords(whisper_context* whisper, int segment, bool spaces, std::vector<TimedWord>& words) {
    const whisper_token firstSpecial = whisper_token_eot(whisper);
    bool begins = true;
    for (int i = 0; i < whisper_full_n_tokens(whisper, segment); i++) {
        const whisper_token_data token = whisper_full_get_token_data(whisper, segment, i);
        if (token.id >= firstSpecial) continue;
        const std::string_view text = whisper_full_get_token_text(whisper, segment, i);
        if (text.empty()) continue;
        begins |= spaces ? text.front() == ' ' : isWholeText(words.empty() ? "" : words.back().text);
        const Micros start = token.t0 * kTick, end = std::max(token.t1 * kTick, start);
        if (begins) words.push_back({std::string(trimmed(text)), start, end});
        else {
            words.back().text += text;
            words.back().end = std::max(words.back().end, end);
        }
        begins = false;
    }
}

// How sure whisper is of a phrase: the mean of its words and their pieces.
float surenessOf(whisper_context* whisper, int segment) {
    const whisper_token firstSpecial = whisper_token_eot(whisper);
    float sum = 0;
    int count = 0;
    for (int i = 0; i < whisper_full_n_tokens(whisper, segment); i++) {
        if (whisper_full_get_token_id(whisper, segment, i) >= firstSpecial) continue;
        sum += whisper_full_get_token_p(whisper, segment, i);
        count++;
    }
    return count == 0 ? 0 : sum / static_cast<float>(count);
}

void onNewSegments(whisper_context* whisper, whisper_state*, int fresh, void* of) {
    Run& run = *static_cast<Run*>(of);
    const bool spaces = captions::writesSpaces(whisper_lang_str(whisper_full_lang_id(whisper)));
    const int count = whisper_full_n_segments(whisper);
    for (int i = count - fresh; i < count; i++) {
        const std::string text = validUtf8(trimmed(whisper_full_get_segment_text(whisper, i)));
        run.hasHeard(whisper_full_get_segment_t1(whisper, i) * kTick);
        if (isNoSpeech(text)) continue;
        std::vector<TimedWord> words;
        addWords(whisper, i, spaces, words);
        run.part.watch.hasPhrase({run.part.sound.timeOf(run.begins + whisper_full_get_segment_t0(whisper, i) * kTick), text}, static_cast<int>(words.size()), surenessOf(whisper, i));
    }
}

// Before each token: `tokens` are those of the window so far. Several threads may be here when whisper tries again.
void onToken(whisper_context* whisper, whisper_state*, const whisper_token_data* tokens, int count, float*, void* of) {
    Run& run = *static_cast<Run*>(of);
    const whisper_token firstSpecial = whisper_token_eot(whisper), firstTime = whisper_token_beg(whisper);
    std::string text;
    Micros at = 0;
    for (int i = 0; i < count; i++) {
        if (tokens[i].id < firstSpecial) text += whisper_token_to_str(whisper, tokens[i].id);
        else if (tokens[i].id >= firstTime) at = (tokens[i].id - firstTime) * 2 * kTick;
    }
    run.part.watch.hasDraft(isNoSpeech(text) ? "" : validUtf8(trimmed(text)));
    if (at > 0) run.hasHeard(run.window + at);
}

// Times are a guess of the model: they shall at least not go backwards.
void straighten(std::vector<TimedWord>& words) {
    Micros last = 0;
    for (TimedWord& word : words) {
        word.text = validUtf8(word.text);
        word.start = std::max(word.start, last);
        word.end = std::max(word.end, word.start);
        last = word.end;
    }
    std::erase_if(words, [](const TimedWord& word) { return word.text.empty(); });
}

Status run(whisper_context* whisper, const captions::Speech& speech, const std::string& language, bool toEnglish, const Part& part, Transcript& transcript, Micros begins = 0) {
    Run now{part, begins, speech.duration()};
    whisper_full_params params = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
    params.n_threads = threads();
    params.language = language.c_str();
    params.translate = toEnglish;
    params.token_timestamps = true;
    params.no_context = true;  // one mistake does not lead to the next
    params.suppress_nst = true;
    params.print_progress = params.print_realtime = params.print_timestamps = params.print_special = false;
    params.progress_callback = [](whisper_context*, whisper_state*, int percent, void* to) {
        Run& run = *static_cast<Run*>(to);
        run.window = run.length * percent / 100;
        run.hasHeard(run.window);
    };
    params.encoder_begin_callback = [](whisper_context*, whisper_state*, void* of) {
        static_cast<Run*>(of)->part.watch.enter(captions::TranscriptionWatch::Stage::Encoding);
        return true;
    };
    params.logits_filter_callback = onToken;
    params.new_segment_callback = onNewSegments;
    params.abort_callback = [](void* of) { return static_cast<Run*>(of)->part.progress.cancelled(); };
    params.progress_callback_user_data = params.encoder_begin_callback_user_data = params.logits_filter_callback_user_data = params.new_segment_callback_user_data =
        params.abort_callback_user_data = &now;

    const int result = whisper_full(whisper, params, speech.samples.data(), static_cast<int>(speech.samples.size()));
    if (part.progress.cancelled()) return Status::cancelled();
    if (result != 0) return Status::failure("The speech could not be recognized");

    transcript.language = toEnglish ? "en" : whisper_lang_str(whisper_full_lang_id(whisper));
    for (int i = 0; i < whisper_full_n_segments(whisper); i++) {
        if (isNoSpeech(whisper_full_get_segment_text(whisper, i))) continue;
        std::vector<TimedWord> words;
        addWords(whisper, i, captions::writesSpaces(transcript.language), words);
        straighten(words);
        if (words.empty()) continue;
        captions::Cue cue{words.front().start, words.back().end, {}, {}};
        for (TimedWord& word : words) {
            cue.text += (cue.text.empty() ? "" : " ") + word.text;
            cue.words.push_back({std::move(word.text), word.start - cue.start, word.end - cue.start});
        }
        transcript.cues.push_back(std::move(cue));
    }
    return Status::success();
}

// What the model thinks is spoken in a part of the sound, only among `candidates` when there are some.
captions::Likelihoods hear(whisper_context* whisper, const captions::Speech& speech, captions::Stretch part, const std::vector<std::string>& candidates) {
    captions::Likelihoods heard;
    std::vector<float> all(static_cast<size_t>(whisper_lang_max_id()) + 1);
    if (whisper_pcm_to_mel(whisper, speech.samples.data() + part.from, static_cast<int>(part.length), threads()) != 0) return heard;
    if (whisper_lang_auto_detect(whisper, 0, threads(), all.data()) < 0) return heard;
    float sum = 0;
    for (size_t id = 0; id < all.size(); id++) {
        const std::string code = whisper_lang_str(static_cast<int>(id));
        if (!candidates.empty() && std::find(candidates.begin(), candidates.end(), code) == candidates.end()) continue;
        heard[code] = all[id];
        sum += all[id];
    }
    for (auto& [code, likelihood] : heard) likelihood /= std::max(sum, 1e-9f);
    return heard;
}

// The mean of what the parts say.
float sureOf(const std::vector<captions::Likelihoods>& all, const std::string& language) {
    float sum = 0;
    for (const captions::Likelihoods& heard : all) {
        if (const auto found = heard.find(language); found != heard.end()) sum += found->second;
    }
    return all.empty() ? 0 : sum / static_cast<float>(all.size());
}

// A stretch of the sound in one language.
struct Passage {
    std::string language;
    captions::Stretch part;
};

// Listens to where most is said. When the parts do not agree, the speakers change their language, and every part is asked.
struct Heard {
    std::string language;
    std::vector<Passage> passages;  // empty: all in that language
};
Heard findLanguage(whisper_context* whisper, const captions::Speech& speech, const std::vector<std::string>& candidates, Part part) {
    constexpr size_t kStretch = captions::Speech::kRate * 28, kProbes = 4;  // whisper hears 30 seconds at once
    constexpr float kSure = 0.7f;
    const std::vector<captions::Stretch> stretches = part.sound.stretches(kStretch), probes = captions::mostSpoken(speech, stretches, kProbes);
    std::vector<captions::Likelihoods> all;
    std::map<size_t, captions::Likelihoods> known;  // by where the stretch begins
    bool agree = true;
    for (const captions::Stretch probe : probes) {
        if (part.progress.cancelled()) return {};
        all.push_back(known[probe.from] = hear(whisper, speech, probe, candidates));
        const std::string likely = captions::likeliest(all);
        if (!likely.empty()) part.watch.hasLanguage(likely, sureOf(all, likely));
        agree &= captions::likeliest({all.back()}) == captions::likeliest({all.front()});
        part.progress.report(part.from + part.length * static_cast<double>(all.size()) / static_cast<double>(probes.size()));
    }
    Heard heard{captions::likeliest(all), {}};
    // Among all languages one part is guessed too easily.
    if (agree || candidates.empty()) return heard;
    for (const captions::Stretch stretch : stretches) {
        if (part.progress.cancelled()) return {};
        if (!known.contains(stretch.from)) known[stretch.from] = hear(whisper, speech, stretch, candidates);
        const captions::Likelihoods& here = known[stretch.from];
        const std::string best = captions::likeliest({here}), language = !best.empty() && here.at(best) >= kSure ? best : heard.language;
        if (!heard.passages.empty() && heard.passages.back().language == language) heard.passages.back().part.length += stretch.length;
        else heard.passages.push_back({language, stretch});
    }
    return heard;
}

// Each passage in its language, into one transcript.
Status runPassages(whisper_context* whisper, const captions::Speech& speech, const Heard& heard, const Part& part, Transcript& transcript) {
    transcript.language = heard.language;
    const auto all = static_cast<double>(speech.samples.size());
    for (const Passage& passage : heard.passages) {
        captions::Speech piece;
        const auto from = speech.samples.begin() + static_cast<std::ptrdiff_t>(passage.part.from);
        piece.samples.assign(from, from + static_cast<std::ptrdiff_t>(passage.part.length));
        Transcript spoken;
        const Part share{part.progress, part.watch, part.sound, part.from + part.length * static_cast<double>(passage.part.from) / all, part.length * static_cast<double>(passage.part.length) / all};
        const Micros begins = static_cast<Micros>(passage.part.from) * kSecond / captions::Speech::kRate;
        part.watch.hasLanguage(passage.language, 0);
        if (Status status = run(whisper, piece, passage.language, false, share, spoken, begins); !status.ok()) return status;
        for (captions::Cue& cue : spoken.cues) {
            cue.start += begins;
            cue.end += begins;
            transcript.cues.push_back(std::move(cue));
        }
    }
    return Status::success();
}

// The same with the times of the whole sound.
Transcript putBack(Transcript transcript, const captions::VoicedSound& sound) {
    for (captions::Cue& cue : transcript.cues) sound.putBack(cue);
    return transcript;
}

}  // namespace

Status WhisperTranscriber::transcribe(const captions::Speech& whole, const captions::Request& request, Progress& progress, captions::TranscriptionWatch& watch, std::vector<Transcript>& found) {
    whisper_log_set([](ggml_log_level, const char*, void*) {}, nullptr);
    const std::string file = model_();
    whisper_context_params params = whisper_context_default_params();
    params.use_gpu = false;
    const Whisper whisper(whisper_init_from_file_with_params(file.c_str(), params), whisper_free);
    if (!whisper) return Status::failure("The speech model cannot be read. Choose another in the panel of the captions");
    if (progress.cancelled()) return Status::cancelled();

    watch.hasModel(describe(whisper.get(), file), threads());

    const captions::VoicedSound voiced(whole, findVoices(whole, progress));
    if (progress.cancelled()) return Status::cancelled();
    const captions::Speech& speech = voiced.speech();

    const bool knowsAll = whisper_is_multilingual(whisper.get()) != 0;
    std::vector<std::string> candidates = knowsAll ? captions::candidatesOf(request.language) : std::vector<std::string>{"en"};
    std::erase_if(candidates, [](const std::string& code) { return whisper_lang_id(code.c_str()) < 0; });
    if (candidates.empty() && request.language != "auto") return Status::failure("The model does not know this language");
    double done = 0;
    Heard heard;
    if (candidates.size() == 1) {
        heard.language = candidates.front();
        watch.hasLanguage(heard.language, 0);
    } else {
        constexpr double kFinding = 0.15;
        watch.enter(captions::TranscriptionWatch::Stage::Language);
        heard = findLanguage(whisper.get(), speech, candidates, {progress, watch, voiced, 0, kFinding});
        done = kFinding;
        if (progress.cancelled()) return Status::cancelled();
        if (heard.language.empty()) return Status::failure("The language could not be found out. Choose it above");
    }

    const bool twice = request.alsoEnglish && knowsAll && heard.language != "en";
    const Part first{progress, watch, voiced, done, (1 - done) * (twice ? 0.5 : 1)};
    watch.beginPass(0, twice ? 2 : 1);
    Transcript spoken;
    const Status status = heard.passages.empty() ? run(whisper.get(), speech, heard.language, false, first, spoken) : runPassages(whisper.get(), speech, heard, first, spoken);
    if (!status.ok()) return status;
    found.push_back(putBack(std::move(spoken), voiced));
    if (!twice) return Status::success();
    watch.beginPass(1, 2);
    Transcript english;
    if (Status translated = run(whisper.get(), speech, heard.language, true, {progress, watch, voiced, first.from + first.length, first.length}, english); !translated.ok()) return translated;
    found.push_back(putBack(std::move(english), voiced));
    return Status::success();
}

}  // namespace kortavo::speech
