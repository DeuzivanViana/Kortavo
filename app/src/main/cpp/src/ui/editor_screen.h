#pragma once

#include <memory>

#include "studio/importer.h"
#include "ui/desk.h"
#include "ui/export_screen.h"
#include "ui/panel.h"
#include "ui/preview_view.h"
#include "ui/settings_view.h"
#include "ui/timeline_view.h"
#include "ui/tool_bar.h"

namespace kortavo::ui {

// The editor: the movie above, the timeline and the tools below, a panel in their place while one is open. A wide window of a
// computer has room for the panel beside the movie.
class EditorScreen final : public Screen, private Desk {
public:
    EditorScreen(Host& host, std::string id, timeline::Project project);

    // As if they were chosen with "Add media".
    void addMedia(std::vector<studio::PickedFile> files) { studio::importFiles(session_, host_.worker(), std::move(files), studio::ImportAs::Main); }

    // Opens the panel for that.
    void swapMedia();

    void update() override;
    void draw(Painter& p, const Rect& safe) override;
    bool onKey(Key key) override;
    void onText(std::string_view text) override;
    bool takeFiles(const std::vector<studio::PickedFile>& files) override;
    bool wantsKeyboard() const override;
    bool wantsWholeScreen() const override { return wide_ && !export_; }
    bool isAtWork() const override { return export_ && export_->isRunning(); }
    void onPause() override;
    void onLowMemory() override;
    void onGraphicsLost() override;

private:
    // Desk
    studio::Session& session() override { return session_; }
    Host& host() override { return host_; }
    void open(std::unique_ptr<Panel> panel) override;
    void closePanel() override;

    void updateSamples();
    void drawBar(Painter& p, Rect rect);
    void drawGroupBar(Painter& p, Rect rect);
    void jumpButton(Painter& p, const Rect& rect, Icon icon, int direction);
    void drawTransport(Painter& p, Rect rect);
    void drawPanel(Painter& p, Rect rect);
    bool canGoBack() const;
    void goBack();
    void leave();
    void drawAtDesk(Painter& p, Rect rest);
    void drawPreview(Painter& p, const Rect& rect);
    void onShortcut(Key key);
    void split();
    void trimToPlayhead(bool before);
    void jump(int direction);
    void chooseAll();
    void exportMovie();
    // The selected clip, or without one that of the main track at the playhead.
    timeline::ClipId clipHere() const;
    void togglePlay();
    void toggleKeyframe();
    void enterGroup(timeline::ClipId group);
    void openTransition(timeline::ClipId clip);
    void showSettings() override;
    void closeSettings();
    void drawSettings(Painter& p, Rect rect);

    Host& host_;
    studio::Session session_;
    PreviewView preview_;
    TimelineView timeline_;
    ToolBar tools_;
    std::unique_ptr<Panel> panel_;
    std::vector<std::unique_ptr<Panel>> covered_;  // by the one that is open, the last one right under it
    std::unique_ptr<ExportSheet> export_;
    std::unique_ptr<SettingsView> settings_;
    // Closed, but a finger that is still down may point at them.
    std::vector<std::unique_ptr<Panel>> oldPanels_;
    std::unique_ptr<ExportSheet> oldExport_;
    std::unique_ptr<SettingsView> oldSettings_;
    bool wide_ = false;  // only the movie
    bool atDesk_ = false;       // on a computer
    float timelineHeight_ = 0;  // there, as it was pulled, in units; 0: a good part of the window
    // What the samples of filters, effects and transitions are painted on, and where it comes from.
    struct SampledFrom {
        timeline::AssetId asset = timeline::AssetId::None;
        Micros time = 0;
        bool operator==(const SampledFrom&) const = default;
    };
    SampledFrom sampledFrom_;
    std::shared_ptr<const Pixels> sampled_;
};

}  // namespace kortavo::ui
