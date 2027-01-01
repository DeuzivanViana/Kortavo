# Captions from speech

```
project -> engine::listen -> captions::Transcriber -> captions::reflow -> a caption track for each language
           mixes all sound    speech to cues           cuts long cues     one step to undo
           to 16 kHz, mono                             into readable ones
```

With a clip selected, only that clip is heard, from its beginning, and only the captions over it are replaced (`captions::replaceBetween`).

Two recognizers go this way. `speech::WhisperTranscriber` writes what is said, and `captions::SpeechFinder` finds only when somebody
speaks, by loudness, and leaves the text to the user.

## Whisper

`src/speech/` (of `app/src/main/cpp`, like every path here) is the only place that knows [whisper.cpp](https://github.com/ggml-org/whisper.cpp) (MIT), the library `whisper` of
NativeForge. It runs on the processor of the phone, without a network.

* **The model** is a file that is downloaded once. `captions/speech_model.cpp` lists the ones offered, with the SHA-256 each must have:
  larger ones understand more and take longer. `studio::downloadModel` brings one through `Phone::download` (`nf_download` of the
  android-bridge) and keeps it next to the preferences, and `studio::importModel` does so with a file the user has.
* **The language** is found out by listening. On a phone in Portuguese or English the choice begins as "pt+en": only between those
  two, which is surer than among a hundred. `captions/spoken_language.h` picks the four parts where most is said, and Whisper tells how
  likely each language is there. When the parts disagree, the speakers change: then every half minute is asked, cut in a pause, and
  written in its own language. "Any language" and a fixed one can be chosen too.
* **When a word is said** is read from where in the sound Whisper listened while it wrote the word (its alignment heads, and "DTW" in
  whisper.cpp). `speech/attention.cpp` says which heads those are in each model. The times Whisper writes itself are a guess: a phrase that
  comes at the end of half a minute of music is said to begin with the music, and its words were spread over all of it. Listening gives
  the end of each word. `captions::spokenWords` lets it begin where the one before ends, but no longer before its end than its letters take,
  so that the first word after a silence does not begin in it. It costs time: at the size of *Small*, encoding takes about 40 % longer.
* **Words** are put together from Whisper's tokens, each with its time, so that they light up when they are said. Languages without
  spaces are cut by letters instead: `captions::limitsFor`.
* **How many words** are seen at once is a choice: `Request::wordsAtOnce`, three at first. `captions::layOut` leaves no word alone
  at the end of a phrase and no gap while somebody speaks, and `captions::setWordsAtOnce` cuts captions again that are there already.
* **English** is the one language Whisper translates into. It listens a second time for it.
* What it writes for noise, such as "[Music]", is left out.
* **While it works** it tells a `captions::TranscriptionWatch` the model, the language, each token and each phrase, and
  `ui::TranscriptionProgress` shows them. Within a window of 30 seconds the marks of time between the words say how far it is.

Without the library, `CMakeLists.txt` leaves `src/speech/` out and the button is not there. Everything else works the same.

## Several languages

`timeline::Track::language` says whose captions a track holds. `captions::addToProject` makes one track for each and puts a new one
below or above the others, and a change of style goes to the captions of one language.

Any language can be made with any translator: `captions::toLines` writes numbered lines for the clipboard, and `captions::fromLines`
finds them again in the answer by their numbers, whatever was written around them.

## Another recognizer

A class, a library, an entry in `transcribers()` in `main.cpp`. `src/captions/transcriber.h` is the interface:

```cpp
virtual bool writesText() const = 0;
virtual bool needsModel() const { return false; }
virtual Status transcribe(const Speech& speech, const Request& request, Progress& progress, TranscriptionWatch& watch, std::vector<Transcript>& found) = 0;
```

* `speech.samples` is one channel at 16 000 samples a second from -1 to 1. It holds the videos and the audio layers. What is
  muted stays out, and so do all audio layers when the user turns them off, since songs only make it harder.
* It runs on a worker thread and may take minutes. Call `progress.report(0..1)`, and stop when `progress.cancelled()`.
* Tell `watch` what you know meanwhile, such as the model, the language and each phrase: the user sees it while waiting. All of it
  is optional.
* Add a `Transcript` to `found`: its language and its cues, with times from the start of `speech`. Any length will do: they are cut
  into captions that can be read (`captions::CueLimits`).
* If the recognizer knows when each word is said, put that into `Cue::words`, counted from the start of the cue. Without it, words
  share the time by their length.
* A new folder in `src/` is a layer: add it to `CMakeLists.txt` and to the map in `tests/layering_test.cpp`.
* For a server, tell the user before the sound leaves the phone.
