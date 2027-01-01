#include <cmath>
#include <set>

#include "captions/caption_track.h"
#include "captions/cue_layout.h"
#include "captions/languages.h"
#include "captions/speech_finder.h"
#include "captions/spoken_language.h"
#include "captions/subtitle_file.h"
#include "captions/translation.h"
#include "captions/voiced_sound.h"
#include "check.h"
#include "samples.h"

using namespace kortavo;
using namespace kortavo::captions;

TEST(reads_subrip_with_any_line_ends) {
    const std::vector<Cue> cues = parse("1\r\n00:00:01,500 --> 00:00:03,000\r\nHello <i>there</i>\r\nyou\r\n\r\n2\r\n01:00:00,000 --> 01:00:01,000\r\nLate\r\n");
    CHECK_EQ(size_t{2}, cues.size());
    CHECK_EQ(Micros{1'500'000}, cues[0].start);
    CHECK_EQ(std::string("Hello there\nyou"), cues[0].text);
    CHECK_EQ(3600 * kSecond, cues[1].start);
}

TEST(reads_webvtt) {
    const std::vector<Cue> cues = parse("WEBVTT\n\nNOTE a comment\n\nintro\n00:01.5 --> 00:02.000 line:90% align:start\nTom &amp; Ana\n");
    CHECK_EQ(size_t{1}, cues.size());
    CHECK_EQ(Micros{1'500'000}, cues[0].start);
    CHECK_EQ(std::string("Tom & Ana"), cues[0].text);
}

TEST(leaves_out_what_is_no_cue) {
    CHECK(parse("").empty());
    CHECK(parse("just text\nand more").empty());
    CHECK(parse("1\n00:00:05,000 --> 00:00:04,000\nbackwards\n").empty());
    CHECK(parse("1\nxx --> yy\nno times\n").empty());
    CHECK(parse(std::string("\xff\xfe\0\0-->", 7)).empty());
}

TEST(what_is_written_can_be_read) {
    const std::vector<Cue> cues{{kSecond, 2 * kSecond, "Olá, coração", {}}, {3661 * kSecond + 7000, 3662 * kSecond, "two\nlines", {}}};
    CHECK(parse(toSubRip(cues)) == cues);
    CHECK(parse(toWebVtt(cues)) == cues);
}

TEST(signs_that_mean_something_to_webvtt_are_written_as_text) {
    const std::vector<Cue> cues{{kSecond, 2 * kSecond, "I <3 you & <b>him</b> &lt;", {}}};
    const std::string file = toWebVtt(cues);
    CHECK(file.find("I &lt;3 you &amp; &lt;b&gt;him") != std::string::npos);
    CHECK(parse(file) == cues);
}

TEST(an_empty_line_does_not_end_a_caption_in_a_file) {
    const std::vector<Cue> cues{{kSecond, 2 * kSecond, "\none\n\n \ntwo\n", {}}};
    for (const std::string& file : {toSubRip(cues), toWebVtt(cues)}) {
        const std::vector<Cue> read = parse(file);
        CHECK_EQ(size_t{1}, read.size());
        CHECK_EQ(std::string("one\ntwo"), read.front().text);
    }
}

TEST(words_become_cues_that_can_be_read) {
    const auto word = [](const char* text, double start) { return timeline::TimedWord{text, fromSeconds(start), fromSeconds(start + 0.3)}; };
    const std::vector<Cue> cues = layOut({word("Hi.", 0), word("How", 0.4), word("are", 0.8), word("you", 1.2), word("today", 3)}, {});
    CHECK_EQ(size_t{3}, cues.size());  // the end of a sentence, then a pause
    CHECK_EQ(std::string("How are you"), cues[1].text);
    CHECK_EQ(Micros{0}, cues[1].words[0].start);
    CHECK_EQ(3 * kSecond, cues[2].start);
}

TEST(long_cues_are_cut_into_short_ones) {
    const std::vector<Cue> cues = reflow({{0, 10 * kSecond, "one two three four five six seven eight nine ten", {}}}, {.characters = 20, .words = 3});
    CHECK(cues.size() >= 4);
    CHECK_EQ(10 * kSecond, cues.back().end);
    for (size_t i = 1; i < cues.size(); i++) CHECK(cues[i].start >= cues[i - 1].end);
}

TEST(short_captions_follow_the_voice) {
    const auto word = [](const char* text, double start) { return timeline::TimedWord{text, fromSeconds(start), fromSeconds(start + 0.3)}; };
    const std::vector<timeline::TimedWord> said{word("one", 0), word("two", 0.4), word("three", 0.8), word("four", 1.2), word("Five.", 3), word("Six", 3.4)};
    const std::vector<Cue> cues = layOut(said, limitsFor("pt", 3));
    CHECK_EQ(size_t{4}, cues.size());
    CHECK_EQ(std::string("one two"), cues[0].text);  // and not one word alone after three
    CHECK_EQ(std::string("three four"), cues[1].text);
    CHECK_EQ(cues[1].start, cues[0].end);              // no gap while somebody speaks
    CHECK(cues[2].start - cues[1].end > kSecond);      // one in a pause
    CHECK_EQ(Micros{0}, cues[1].words[0].start);
    CHECK_EQ(size_t{6}, layOut(said, limitsFor("pt", 1)).size());
    CHECK_EQ(size_t{3}, layOut(said, limitsFor("pt")).size());
}

TEST(captions_can_be_cut_again) {
    timeline::Project project;
    addToProject(project, {{0, 3 * kSecond, "one two six ten", {}}, {3 * kSecond, 7 * kSecond / 2, "end", {}}}, true, "pt");
    project.tracks.back().clips.front().as<timeline::TextContent>()->style.font = "serif";
    CHECK_EQ(size_t{4}, wordsAtOnce(project, "pt"));
    setWordsAtOnce(project, "pt", 1);
    CHECK_EQ(size_t{5}, fromProject(project, "pt").size());
    CHECK_EQ(std::string("serif"), project.tracks.back().clips.back().as<timeline::TextContent>()->style.font);
    setWordsAtOnce(project, "pt", 0);
    const std::vector<Cue> cues = fromProject(project, "pt");
    CHECK_EQ(size_t{1}, cues.size());
    CHECK_EQ(std::string("one two six ten end"), cues.front().text);
    CHECK_EQ(7 * kSecond / 2, cues.front().end);
}

TEST(very_short_words_do_not_need_a_second_track) {
    std::vector<timeline::TimedWord> said;
    for (int i = 0; i < 40; i++) said.push_back({"a", i * kSecond / 25, (i + 1) * kSecond / 25});
    timeline::Project project;
    addToProject(project, layOut(said, limitsFor("pt", 1)), true, "pt");
    CHECK_EQ(size_t{1}, static_cast<size_t>(std::count_if(project.tracks.begin(), project.tracks.end(), [](const timeline::Track& t) { return t.kind == timeline::TrackKind::Caption; })));
}

TEST(captions_keep_the_style_of_the_track) {
    timeline::Project project;
    addToProject(project, {{0, kSecond, "a", {}}}, true);
    timeline::Clip first = project.tracks.back().clips.front();
    first.as<timeline::TextContent>()->style.color = {1, 2, 3};
    styleAll(project, first);
    addToProject(project, {{0, 2 * kSecond, "b", {}}, {kSecond, 3 * kSecond, "c", {}}}, true);
    const std::vector<Cue> cues = fromProject(project, "");
    CHECK_EQ(size_t{2}, cues.size());
    CHECK_EQ(kSecond, cues[0].end);  // shortened: the next one begins
    CHECK((project.tracks.back().clips.back().as<timeline::TextContent>()->style.color == Color{1, 2, 3}));
}

TEST(finds_when_somebody_speaks) {
    Speech speech;
    speech.samples.resize(Speech::kRate * 6);
    for (size_t i = 0; i < speech.samples.size(); i++) {
        const double t = static_cast<double>(i) / Speech::kRate;
        const bool talking = (t > 1 && t < 2) || (t > 4 && t < 5);
        speech.samples[i] = static_cast<float>((talking ? 0.3 : 0.001) * std::sin(t * 2000) + 0.05 * std::sin(t * 100));  // over a hum
    }
    Progress progress;
    TranscriptionWatch watch;
    std::vector<Transcript> found;
    CHECK(SpeechFinder().transcribe(speech, {}, progress, watch, found).ok());
    const std::vector<Cue>& cues = found.front().cues;
    CHECK_EQ(size_t{2}, cues.size());
    CHECK(std::llabs(cues[0].start - kSecond) < kSecond / 10 && std::llabs(cues[0].end - 2 * kSecond) < kSecond / 10);
}

TEST(a_watch_tells_how_far_a_recognizer_is) {
    TranscriptionWatch watch;
    watch.hasSound(10 * kSecond, {0.5f, 1});
    watch.beginPass(0, 2);
    watch.hasHeard(6 * kSecond);
    watch.hasHeard(4 * kSecond);  // it tries a part again
    CHECK_EQ(6 * kSecond, watch.state().heard);
    watch.hasHeard(30 * kSecond);  // the window it hears is longer than the sound
    CHECK_EQ(10 * kSecond, watch.state().heard);

    watch.hasDraft("ol\u00E1 mun");
    CHECK_EQ(std::string("ol\u00E1 mun"), watch.state().draft);
    watch.hasPhrase({0, "ol\u00E1 mundo"}, 3, 0.9f);
    watch.hasPhrase({kSecond, "tudo"}, 1, 0.5f);
    CHECK(watch.state().draft.empty());
    CHECK_EQ(2, watch.state().phrases);
    CHECK_EQ(4, watch.state().words);
    CHECK(std::abs(watch.state().sureness - 0.8f) < 0.001f);

    for (int i = 0; i < 20; i++) watch.hasPhrase({i * kSecond, std::to_string(i)}, 1, 1);
    CHECK_EQ(std::string("19"), watch.state().lines.back().text);
    CHECK(watch.state().lines.size() < 10);

    watch.beginPass(1, 2);
    CHECK_EQ(Micros{0}, watch.state().heard);
    CHECK_EQ(0, watch.state().phrases);
    CHECK(watch.state().levels != nullptr);
}

TEST(each_language_has_its_own_track_and_place) {
    timeline::Project project;
    addToProject(project, {{0, kSecond, "olá", {}}}, true, "pt");
    addToProject(project, {{0, kSecond, "hello", {}}}, true, "en");
    addToProject(project, {{0, kSecond, "hola", {}}}, true, "es");
    CHECK(languagesOf(project) == (std::vector<std::string>{"pt", "en", "es"}));
    std::vector<float> places;
    for (const timeline::Track& track : project.tracks) {
        if (track.kind == timeline::TrackKind::Caption) places.push_back(track.clips.front().look.transform.y.at(0));
    }
    CHECK(places.size() == 3 && places[0] != places[1] && places[1] != places[2] && places[0] != places[2]);

    // Writing one again, or changing its style, leaves the others alone.
    addToProject(project, {{0, kSecond, "oi", {}}}, true, "pt");
    CHECK_EQ(std::string("oi"), fromProject(project, "pt").front().text);
    CHECK_EQ(std::string("hello"), fromProject(project, "en").front().text);
    timeline::Clip english;
    for (const timeline::Track& track : project.tracks) {
        if (track.language == "en") english = track.clips.front();
    }
    english.as<timeline::TextContent>()->style.color = {1, 2, 3};
    styleAll(project, english);
    int changed = 0;
    for (const timeline::Track& track : project.tracks) {
        for (const timeline::Clip& clip : track.clips) changed += clip.as<timeline::TextContent>()->style.color == Color{1, 2, 3} ? 1 : 0;
    }
    CHECK_EQ(1, changed);
    removeLanguage(project, "en");
    CHECK(languagesOf(project) == (std::vector<std::string>{"pt", "es"}));
}

TEST(a_translation_comes_back_by_its_numbers) {
    const std::vector<Cue> cues{{0, kSecond, "Olá\namigo", {}}, {kSecond, 2 * kSecond, "tudo bem?", {}}, {2 * kSecond, 3 * kSecond, "tchau", {}}};
    CHECK(toLines(cues, "English").find("1| Olá amigo\n2| tudo bem?\n") != std::string::npos);
    const std::vector<Cue> back = fromLines("Sure! Here are 3 lines:\r\n\r\n1| Hello friend\r\n 3 | bye\r\n2. how are you?\r\n9| what\r\n4\r\n", cues);
    CHECK_EQ(size_t{3}, back.size());
    CHECK_EQ(std::string("Hello friend"), back[0].text);
    CHECK_EQ(std::string("how are you?"), back[1].text);
    CHECK_EQ(kSecond, back[1].start);
    CHECK_EQ(std::string("bye"), back[2].text);
    CHECK(fromLines("something else that was in the clipboard", cues).empty());
}

TEST(languages_without_spaces_are_cut_too) {
    std::vector<timeline::TimedWord> words;
    for (int i = 0; i < 40; i++) words.push_back({"字", i * kSecond / 10, (i + 1) * kSecond / 10});
    const std::vector<Cue> cues = layOut(words, limitsFor("ja"));
    CHECK(cues.size() >= 3);
    CHECK_EQ(std::string::npos, cues.front().text.find(' '));
    CHECK(limitsFor("pt").spaces && !limitsFor("zh").spaces);
}

TEST(languages_are_listed_once) {
    std::set<std::string_view> codes;
    for (const Language& language : languages()) CHECK(codes.insert(language.code).second && !language.name.empty());
    CHECK_EQ(std::string_view("Português (Brasil)"), languageName("pt"));
    CHECK_EQ(std::string_view("xx"), languageName("xx"));
}

TEST(the_language_is_asked_where_most_is_said) {
    // Ten seconds each: silence, speech, a pause at the end of the next, loud speech.
    Speech speech;
    speech.samples.resize(Speech::kRate * 40);
    for (size_t i = 0; i < speech.samples.size(); i++) {
        const size_t second = i / Speech::kRate;
        const float loud = second < 10 ? 0 : second < 28 ? 0.2f : second < 29 ? 0 : 0.6f;
        speech.samples[i] = i % 2 == 0 ? loud : -loud;
    }
    const std::vector<Stretch> stretches = stretchesOf(speech, Speech::kRate * 30);
    CHECK_EQ(size_t{2}, stretches.size());
    const size_t cut = stretches[1].from;
    CHECK(cut >= Speech::kRate * 28 && cut <= Speech::kRate * 29 && stretches[0].length == cut && cut + stretches[1].length == speech.samples.size());
    CHECK(mostSpoken(speech, stretches, 1) == std::vector<Stretch>{stretches[1]});
    CHECK(mostSpoken(speech, stretches, 4) == stretches);
    CHECK(stretchesOf({}, 100).empty());

    CHECK(candidatesOf("pt+en") == (std::vector<std::string>{"pt", "en"}));
    CHECK(candidatesOf("fr") == std::vector<std::string>{"fr"} && candidatesOf("auto").empty());
    CHECK_EQ(std::string("en"), likeliest({{{"pt", 0.6f}, {"en", 0.4f}}, {{"pt", 0.1f}, {"en", 0.9f}}}));
    CHECK_EQ(std::string(), likeliest({}));
}

namespace {

// A sound in which each sample says where it was.
Speech numbered(int seconds) {
    Speech speech;
    speech.samples.resize(static_cast<size_t>(Speech::kRate * seconds));
    for (size_t i = 0; i < speech.samples.size(); i++) speech.samples[i] = static_cast<float>(i);
    return speech;
}

Stretch between(double from, double to) { return {static_cast<size_t>(from * Speech::kRate), static_cast<size_t>((to - from) * Speech::kRate)}; }

// What a recognizer writes: a cue of words that last half a second each.
Cue said(const std::vector<std::pair<const char*, double>>& words) {
    Cue cue;
    for (const auto& [text, at] : words) {
        const Micros start = fromSeconds(at);
        if (cue.words.empty()) cue.start = start;
        cue.text += (cue.text.empty() ? "" : " ") + std::string(text);
        cue.words.push_back({text, start - cue.start, start - cue.start + kSecond / 2});
        cue.end = start + kSecond / 2;
    }
    return cue;
}

}  // namespace

TEST(a_recognizer_hears_a_late_voice_soon) {
    const Speech whole = numbered(30);
    const VoicedSound voiced(whole, {between(20, 25)});
    const std::vector<float>& heard = voiced.speech().samples;
    // The voice, with a little of what is around it.
    CHECK_EQ(static_cast<float>(19.6 * Speech::kRate), heard.front());
    CHECK_EQ(static_cast<float>(25.4 * Speech::kRate - 1), heard.back());
    CHECK_EQ(fromSeconds(5.8), voiced.speech().duration());
}

TEST(captions_of_a_late_voice_begin_with_it) {
    const Speech whole = numbered(30);
    const VoicedSound voiced(whole, {between(20, 25)});
    Cue cue = said({{"hello", 0.4}, {"there", 1}});
    voiced.putBack(cue);
    CHECK_EQ(20 * kSecond, cue.start);
    CHECK_EQ(fromSeconds(21.1), cue.end);
    CHECK_EQ(size_t{2}, cue.words.size());
    CHECK_EQ(fromSeconds(0.6), cue.words[1].start);  // still from the start of the cue
    CHECK_EQ(fromSeconds(1.1), cue.words[1].end);
}

TEST(a_phrase_over_a_long_silence_becomes_two_captions) {
    const Speech whole = numbered(60);
    // Heard are 0 to 3.4 s, and then 42.6 to 45.4 s.
    const VoicedSound voiced(whole, {between(1, 3), between(43, 45)});
    CHECK_EQ(fromSeconds(3.4 + 2.8), voiced.speech().duration());
    // The second word begins just before the cut, and the third just after it: each is where most of it is.
    Cue cue = said({{"one", 2.5}, {"two", 3}, {"three", 3.3}, {"four", 4}});
    voiced.putBack(cue);
    CHECK_EQ(fromSeconds(3.4), cue.start + cue.words[1].end);
    CHECK_EQ(fromSeconds(42.6), cue.start + cue.words[2].start);
    CHECK_EQ(fromSeconds(43.2), cue.start + cue.words[3].start);
    const std::vector<Cue> cues = reflow({cue}, CueLimits{});
    CHECK_EQ(size_t{2}, cues.size());
    CHECK_EQ(std::string("one two"), cues.front().text);
    CHECK_EQ(fromSeconds(3.4), cues.front().end);
    CHECK_EQ(fromSeconds(42.6), cues.back().start);
}

TEST(short_silences_are_heard_as_they_are) {
    const Speech whole = numbered(10);
    const VoicedSound voiced(whole, {between(0.9, 4), between(4.9, 9.2)});
    CHECK(&voiced.speech() == &whole);  // not even copied
    Cue cue = said({{"hello", 5}});
    const Cue before = cue;
    voiced.putBack(cue);
    CHECK(cue == before);
}

TEST(all_is_heard_where_no_voice_was_found) {
    const Speech whole = numbered(30);
    CHECK(&VoicedSound(whole, {}).speech() == &whole);
}

TEST(a_bar_passes_over_the_silences_that_nobody_hears) {
    const Speech whole = numbered(60);
    const VoicedSound voiced(whole, {between(20, 22), between(43, 45)});
    CHECK_EQ(fromSeconds(19.6), voiced.timeOf(0));
    CHECK_EQ(21 * kSecond, voiced.timeOf(fromSeconds(1.4)));
    CHECK_EQ(fromSeconds(42.6), voiced.timeOf(fromSeconds(2.8)));
    CHECK_EQ(60 * kSecond, voiced.timeOf(voiced.speech().duration()));  // nothing is left to hear
}

TEST(voices_far_apart_are_asked_for_their_language_one_by_one) {
    // The whole sound is quiet enough to be cut anywhere. What is heard lasts 9 s: as one part, the second voice would be
    // written in the language of the first.
    Speech whole;
    whole.samples.resize(Speech::kRate * 90);
    const VoicedSound voiced(whole, {between(20, 24), between(80, 83.5)});
    const std::vector<Stretch> stretches = voiced.stretches(Speech::kRate * 28);
    CHECK_EQ(size_t{2}, stretches.size());  // and none of the bit of air after the second, which is cut off from it
    CHECK(stretches.front() == between(0, 4.8));
    CHECK_EQ(voiced.speech().samples.size(), stretches.back().from + stretches.back().length);
    CHECK_EQ(stretches.front().length, stretches.back().from);
    // A sound that is heard as it is has the parts it always had.
    CHECK(VoicedSound(whole, {}).stretches(Speech::kRate * 28) == stretchesOf(whole, Speech::kRate * 28));
}
