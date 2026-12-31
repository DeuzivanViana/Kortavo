#pragma once

#include <array>
#include <memory>

#include "studio/importer.h"
#include "ui/desk.h"
#include "ui/export_screen.h"
#include "ui/inspector.h"
#include "ui/library.h"
#include "ui/panel.h"
#include "ui/preview_view.h"
#include "ui/settings_view.h"
#include "ui/timeline_view.h"
#include "ui/tool_bar.h"

namespace kortavo::ui {

// The editor: the movie above, the timeline and the tools below, a panel in their place while one is open. A wide window of a
// computer has room for all of it at once.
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
    // Panels that lie over each other; the open one is not in `covered`, whose last one is right under it.
    struct Stack {
        std::unique_ptr<Panel> panel;
        std::vector<std::unique_ptr<Panel>> covered;
    };
    // A computer has two at once: what can be added, and what is about the clip. A phone only has the second.
    enum class Dock { Library, Clip };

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
    static bool canGoBack(const Stack& stack);
    void goBack(Stack& stack);
    void clear(Stack& stack);
    void leave();
    // ---------------------------------------------------------------- in a wide window of a computer: editor_desk.cpp
    void setAtDesk(bool on);
    void settleDocks();
    void drawAtDesk(Painter& p, Rect rest);
    void drawTopBar(Painter& p, Rect rect);
    void drawLibrary(Painter& p, Rect rect);
    void drawPlayer(Painter& p, Rect rect);
    void drawInspector(Painter& p, Rect rect);
    void drawTimeline(Painter& p, Rect rect);
    void drawEditBar(Painter& p, Rect rect);
    void drawStack(Painter& p, Rect rect, Dock dock, bool isPage);
    void drawSplitters(Painter& p, const Rect& library, const Rect& inspector, const Rect& timeline);
    void drawCarried(Painter& p);
    void openMenu(Point at);
    void carryFiles(std::shared_ptr<const Pixels> picture, Point at) override;
    bool dropFiles(std::vector<studio::PickedFile> files) override;
    TouchMap::Part use(Painter& p, std::optional<Dock> dock);
    void drawPreview(Painter& p, const Rect& rect);
    void onShortcut(Key key);
    void split();
    void trimToPlayhead(bool before);
    bool hasGap() const;  // between the selected clip and the one before it
    void closeGap();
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
    std::array<Stack, 2> stacks_;
    Stack& stack(Dock dock) { return stacks_[static_cast<size_t>(dock)]; }
    Stack& active() { return stack(active_); }
    // The one that shows something on the preview.
    const Stack& front() const;
    Panel* panel() const { return stacks_[static_cast<size_t>(Dock::Clip)].panel.get(); }
    Dock active_ = Dock::Clip;  // where the user did something last
    bool typesThere_ = false;   // whether keys go to it. Never of interest on a phone.
    timeline::ClipId shownClip_ = timeline::ClipId::None;  // that the panels of a computer are about
    Library library_;
    Inspector inspector_;
    std::unique_ptr<ExportSheet> export_;
    std::unique_ptr<SettingsView> settings_;
    // Closed, but a finger that is still down may point at them.
    std::vector<std::unique_ptr<Panel>> oldPanels_;
    std::unique_ptr<ExportSheet> oldExport_;
    std::unique_ptr<SettingsView> oldSettings_;
    bool wide_ = false;  // only the movie
    bool hasMouse_ = false;
    bool atDesk_ = false;       // in a wide window of a computer
    // The sizes of its parts there, as they were pulled, in units; 0: a good part of the window.
    float timelineHeight_ = 0, libraryWidth_ = 0, inspectorWidth_ = 0;
    struct CarriedFiles {
        std::shared_ptr<const Pixels> picture;
        Point at;
    };
    std::optional<CarriedFiles> carriedFiles_;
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
