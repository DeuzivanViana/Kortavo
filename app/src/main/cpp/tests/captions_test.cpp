#include <cmath>
#include <set>

#include "captions/caption_track.h"
#include "captions/cue_layout.h"
#include "captions/languages.h"
#include "captions/speech_finder.h"
#include "captions/spoken_language.h"
#include "captions/spoken_words.h"
#include "captions/subtitle_file.h"
#include "captions/translation.h"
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

TEST(words_begin_where_what_was_said_before_ends) {
    const std::vector<timeline::TimedWord> words = spokenWords({{" Hello", fromSeconds(1.4)}, {" every", fromSeconds(1.7)}, {"body", 2 * kSecond}}, kSecond, true);
    CHECK((words == std::vector<timeline::TimedWord>{{"Hello", kSecond, fromSeconds(1.4)}, {"everybody", fromSeconds(1.4), 2 * kSecond}}));
}

TEST(a_phrase_after_a_long_silence_does_not_begin_in_it) {
    // One phrase at the end of half a minute, as it came from a movie: nobody said anything for 24 seconds.
    const std::vector<timeline::TimedWord> words =
        spokenWords({{" All", fromSeconds(25.4)}, {" hail", fromSeconds(26.1)}, {" Mega", fromSeconds(27.3)}, {"tron", 28 * kSecond}, {"!", 28 * kSecond}}, 0, true);
    CHECK_EQ(size_t{3}, words.size());
    CHECK_EQ(fromSeconds(24.7), words[0].start);
    CHECK_EQ(fromSeconds(26.1), words[1].end);
    CHECK_EQ(std::string("Megatron!"), words[2].text);
    CHECK_EQ(28 * kSecond, words[2].end);
    for (const timeline::TimedWord& word : words) CHECK(word.end - word.start < 2 * kSecond);
}

TEST(a_pause_belongs_to_the_comma_and_not_to_the_word) {
    const std::vector<timeline::TimedWord> words = spokenWords({{" Well", fromSeconds(0.5)}, {",", fromSeconds(1.5)}, {" yes", fromSeconds(1.8)}}, 0, true);
    CHECK((words == std::vector<timeline::TimedWord>{{"Well,", 0, fromSeconds(0.5)}, {"yes", fromSeconds(1.5), fromSeconds(1.8)}}));
}

TEST(letters_without_spaces_are_words_once_they_are_whole) {
    // The second letter comes in two pieces.
    const std::vector<timeline::TimedWord> words = spokenWords({{"\u4F60", 100'000}, {"\xE5", 200'000}, {"\xA5\xBD", 300'000}}, 0, false);
    CHECK((words == std::vector<timeline::TimedWord>{{"\u4F60", 0, 100'000}, {"\u597D", 100'000, 300'000}}));
}

TEST(words_never_go_back_in_time) {
    const std::vector<timeline::TimedWord> words = spokenWords({{" one", fromSeconds(2.2)}, {" ", fromSeconds(2.2)}, {" two", fromSeconds(1.9)}, {" three", fromSeconds(2.6)}}, 2 * kSecond, true);
    CHECK_EQ(size_t{3}, words.size());
    Micros last = 2 * kSecond;
    for (const timeline::TimedWord& word : words) {
        CHECK(word.start >= last && word.end >= word.start);
        last = word.end;
    }
}
