#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace kortavo::storage {

// What the user sets once for all projects.
struct Preferences {
    enum class Preview { Auto, Sharp, Smooth };

    std::string theme;  // an id of ui/theme.h; empty: dark or light, as the phone
    Preview preview = Preview::Smooth;
    enum class Controls { Compact, Medium, Large };
    Controls controls = Controls::Compact;  // the size of sliders and buttons in panels and settings
    bool vibration = true, snapping = true;
    bool thirds = false, safeAreas = false, scopes = false, health = false;  // over the preview, never in the movie
    bool sixtyFrames = true;  // the program draws itself no more often; movies have their own number
    bool layerSnapping = true;  // a layer that is moved, sized or turned stops at the canvas, at other layers and at straight angles
    bool pointLens = true, pointSnapping = false, pointLock = false;  // while points are edited

    static constexpr size_t kMostColors = 24;
    std::vector<uint32_t> colors;  // those the user has kept, as 0xRRGGBB, the last one first

    // What new projects begin with: the last choice.
    int ratioWidth = 9, ratioHeight = 16;
    bool formatOfFirst = true;  // they take the one of the first video instead

    // What the export begins with: the last choice.
    int shortSide = 1080, framesPerSecond = 30, codec = 0;
    float quality = 0.5f;

    std::string speechModel;  // a file; empty: none yet
    std::string speechLanguage;  // "auto" or "pt+en": found out by listening; empty: as the phone
    bool speechToEnglish = false;  // a translation besides
    bool captionAudioLayers = true;  // captions are written from the audio layers too, not only from the videos
    float silenceShortest = 0.8f, silenceAir = 0.15f;  // seconds, as studio::SilenceRule
    int captionWords = 3;          // on the screen at once; 0: whole phrases

    bool operator==(const Preferences&) const = default;
};

// Keeps them in a file. A file that is damaged or missing gives the defaults.
class PreferencesFile {
public:
    explicit PreferencesFile(std::string path);

    const Preferences& get() const { return now_; }
    // The path of another file that belongs to no project, in the same folder.
    std::string beside(const std::string& name) const;
    // Writes the file at once.
    template <typename Change>
    void change(Change change) {
        Preferences next = now_;
        change(next);
        if (next == now_) return;
        now_ = next;
        save();
    }

private:
    void save() const;

    std::string path_;
    Preferences now_;
};

}  // namespace kortavo::storage
