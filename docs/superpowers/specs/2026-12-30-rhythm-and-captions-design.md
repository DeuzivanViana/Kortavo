# Stage 4: the beat, and captions in Portuguese and English

Asked for by Deuzivan on 2026-12-30, who gave a free hand for the details.

**Auto beat.** A tool of the project. It listens to the audio tracks (or to all there is, without one), and puts marks of the playhead on every beat, every second, every bar, or the strong hits. Two buttons use the marks, whoever made them: cut the main clips there, or make each clip last from one mark to the next. `audio/rhythm.*` measures jumps of loudness in three bands, finds the distance at which they repeat, and lays an even row of beats along them, so beats are there where the drums pause. Music without a steady beat gets marks on its hits; a plain tone gets none.

**Captions.** See "The language" in `docs/CAPTIONS.md`.

Approaches considered for the language: trusting the first 30 seconds as Whisper does (fails on an intro with music), or asking each half minute of every movie (twice the work). Four probes first, and all parts only when they disagree, costs little and follows a change of language.

Tried on a computer with Whisper tiny: a Portuguese voice made by a computer, a speech in English, and both one after the other. Each was written in its own language.
