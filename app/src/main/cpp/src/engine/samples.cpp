#include "engine/samples.h"

#include <algorithm>

#include "base/threads.h"

namespace kortavo::engine {
namespace {

constexpr Color kGround = Color::fromHex(0x2B2B2A), kInk = Color::fromHex(0xE8EAED), kFirst = Color::fromHex(0x2A2D3A), kWarm = Color::fromHex(0xD9C3A5);
constexpr float kMoment = 0.4f;  // of what moves
constexpr Micros kShapeMoment = kSecond * 7 / 10;
constexpr size_t kMostFilms = 20, kMostStills = 80;  // 1.1 MB and 80 KB each
constexpr std::chrono::milliseconds kSeen{600};      // a little longer than a panel stands still between two frames
constexpr std::chrono::seconds kStaysAtLeast{3}, kRests{5};  // kRests: then the thread gives its graphics back
constexpr int kRestsFor = 4;  // times as long as it worked, while a movie plays
constexpr std::chrono::milliseconds kShortestRest{15}, kLongestRest{250};
constexpr Micros kLoopTime = 2 * kSecond, kWordTime = kSecond * 45 / 100;
constexpr float kSaidSize = 0.225f;
constexpr Micros kBackdropFrom = 2 * kSecond, kBackdropStep = kSecond * 11 / 100;
constexpr const char* kGrid = "mesh";
constexpr float kCells = 9, kSampleLine = 0.009f;
constexpr float kSinceHit = 0.08f;  // seconds, for effects with a rhythm

bool needsBase(SampleKind kind) { return kind == SampleKind::Filter || kind == SampleKind::Effect || kind == SampleKind::Transition; }

bool needsRoom(render::EffectGroup group) {
    using enum render::EffectGroup;
    return group == Edge || group == Depth || group == Move || group == Repeat;
}

class OnePicture final : public media::FrameProvider {
public:
    explicit OnePicture(const std::shared_ptr<const Pixels>& pixels) {
        if (pixels && !pixels->empty()) frame_ = std::make_shared<media::PixelFrame>(*pixels);
    }
    media::FramePtr frame(timeline::ClipId, timeline::AssetId, Micros) override { return frame_; }
    float aspect() const { return static_cast<float>(frame_->width) / static_cast<float>(frame_->height); }
    bool empty() const { return frame_ == nullptr; }

private:
    media::FramePtr frame_;
};

render::Layer backdropLayer(const timeline::BackdropContent& backdrop, Micros time) {
    render::Layer layer;
    layer.source = render::patternAt(backdrop, time);
    layer.width = layer.height = 1;
    return layer;
}

render::Layer patternLayer(std::string_view pattern) {
    timeline::BackdropContent backdrop = render::makeBackdrop(pattern);
    backdrop.first = kFirst;
    backdrop.second = kWarm;
    return backdropLayer(backdrop, fromSeconds(kMoment));
}

// As it is when it is chosen, but with lines that are seen in a small picture. What bends is shown on a grid.
timeline::BackdropContent sampleOf(SampleKind kind, const std::string& id, const Samples::Backdrops& own) {
    timeline::BackdropContent backdrop;
    if (kind == SampleKind::Backdrop) {
        const auto presets = render::backdropPresets();
        const auto preset = std::find_if(presets.begin(), presets.end(), [&](const auto& entry) { return entry.id == id; });
        if (preset != presets.end()) backdrop = render::makeBackdrop(*preset);
    } else if (kind == SampleKind::OwnBackdrop) {
        if (const auto found = own.find(id); found != own.end()) backdrop = found->second;
    } else {
        backdrop = render::makeBackdrop(kind == SampleKind::Pattern ? id : kGrid);
        if (kind == SampleKind::Warp) {
            backdrop.warp = id;
            backdrop.dials = {kCells, 0, 0};
        }
    }
    backdrop.line = std::max(backdrop.line.base(), kSampleLine);
    return backdrop;
}

// The picture filling the square, or a gradient while there is none.
render::Layer baseLayer(const OnePicture& picture) {
    if (picture.empty()) return patternLayer("gradient");
    render::Layer layer;
    layer.source = render::MediaSource{timeline::AssetId{1}, 0};
    layer.height = std::max(1.0f, 1 / picture.aspect());
    layer.width = layer.height * picture.aspect();
    layer.seconds = kMoment;
    return layer;
}

// A small movie of only a text.
render::FramePlan planOfText(timeline::TextContent text, timeline::Motion motion, Micros time) {
    timeline::Project project;
    project.canvas.ratioWidth = project.canvas.ratioHeight = 1;
    project.canvas.background = kGround;
    timeline::Clip clip;
    clip.id = project.newId<timeline::ClipId>();
    clip.duration = 4 * kSecond;
    clip.content = std::move(text);
    clip.look.motion = std::move(motion);
    timeline::Track track;
    track.id = project.newId<timeline::TrackId>();
    track.kind = timeline::TrackKind::Overlay;
    track.clips.push_back(std::move(clip));
    project.tracks.push_back(std::move(track));
    return render::planFrame(project, time);
}

render::FramePlan planOfMovement(SampleKind kind, const std::string& id, int moment) {
    timeline::TextContent text;
    text.text = "Your\ntext";
    text.style.font = "poppins";
    text.style.size = 0.27f;
    text.style.color = kInk;
    text.style.lineSpacing = 0.95f;
    const bool comes = kind == SampleKind::Entrance;
    timeline::Motion motion;
    (comes ? motion.in : motion.loop) = id;
    motion.inTime = kSecond;
    return planOfText(std::move(text), std::move(motion), comes ? kSecond * moment / (Samples::kMoments - 1) : kLoopTime * moment / Samples::kMoments);
}

// Three words said one after the other, in a ready look or in a plain one.
render::FramePlan planOfSaying(SampleKind kind, const std::string& id, int moment) {
    timeline::TextContent text;
    timeline::Motion motion;
    if (kind == SampleKind::TextPreset) {
        render::findTextPreset(id)->apply(text, motion);
    } else {
        text.style.font = "poppins";
        text.style.color = kInk;
        text.karaoke = render::findSpokenWay(id)->karaoke;
    }
    text.style.size = kSaidSize;
    text.style.lineSpacing = 1.05f;
    text.text = "Say it\nloud";
    text.words = {{"Say", 0, kWordTime}, {"it", kWordTime, 2 * kWordTime}, {"loud", 2 * kWordTime, 4 * kSecond}};
    return planOfText(std::move(text), std::move(motion), 3 * kWordTime * moment / (Samples::kMoments - 1));
}

render::FramePlan planFor(SampleKind kind, const std::string& id, int moment, const OnePicture& picture, const Samples::Backdrops& own) {
    if (kind == SampleKind::TextPreset || kind == SampleKind::Spoken) return planOfSaying(kind, id, moment);
    if (kind == SampleKind::Entrance || kind == SampleKind::Loop) return planOfMovement(kind, id, moment);
    render::FramePlan plan;
    plan.background = kGround;
    switch (kind) {
        case SampleKind::Filter: {
            render::Layer layer = baseLayer(picture);
            layer.filter = {id, 1};
            plan.steps.push_back(render::DrawLayer{layer});
            break;
        }
        case SampleKind::Effect: {
            const timeline::EffectUse use = render::makeEffect(id);
            render::EffectNow effect{use.id, use.amount.base(), {use.dials[0].base(), use.dials[1].base(), use.dials[2].base()}, use.color, kMoment, kMoment / 2};
            if (use.timing.by != timeline::Rhythm::Always) effect.since = kSinceHit;
            render::Layer layer = baseLayer(picture);
            // Those about the edge or the place of a clip need room around it.
            if (needsRoom(render::findEffect(id)->group) || id.starts_with("aura")) layer.scale = 0.6f;
            // Half of what they take away at full strength.
            if (id == "wipe" || id == "dissolve") effect.amount = 0.5f;
            layer.effects.push_back(std::move(effect));
            plan.steps.push_back(render::DrawLayer{layer});
            break;
        }
        case SampleKind::Transition: plan.steps.push_back(render::DrawTransition{baseLayer(picture), patternLayer("glow"), id, 0.42f}); break;
        case SampleKind::Shape: {
            render::Layer layer;
            const render::ShapeSource shape = render::shapeAt(render::makeShape(id, kInk), kShapeMoment);
            layer.width = shape.allWidth;
            layer.height = shape.allHeight;
            layer.scale = 0.66f / std::max({shape.allWidth, shape.allHeight, 0.01f});
            layer.source = shape;
            plan.steps.push_back(render::DrawLayer{layer});
            break;
        }
        case SampleKind::Body: {
            render::Layer layer;
            layer.source = render::ModelSource{id, timeline::AssetId::None, std::nullopt, kInk, {1, 1, 1}, 0.4f};
            layer.scale = 0.56f;
            plan.view = render::viewAt({}, 0);
            layer.placement = render::placementOf(plan.view, 0, 0, 0, 0, -24, 32, false);
            plan.steps.push_back(render::DrawLayer{layer});
            break;
        }
        case SampleKind::Backdrop:
        case SampleKind::OwnBackdrop:
        case SampleKind::Pattern:
        case SampleKind::Warp: plan.steps.push_back(render::DrawLayer{backdropLayer(sampleOf(kind, id, own), kBackdropFrom + kBackdropStep * moment)}); break;
        case SampleKind::Font: {
            render::TextSource text;
            text.text = "Ag";
            text.style.font = id;
            text.style.size = 0.5f;
            text.style.bold = false;
            text.maxWidth = 2;
            render::Layer layer;
            layer.source = text;
            plan.steps.push_back(render::DrawLayer{layer});
            break;
        }
        case SampleKind::Entrance:
        case SampleKind::Loop:
        case SampleKind::TextPreset:
        case SampleKind::Spoken: break;  // above
    }
    return plan;
}

}  // namespace

Samples::Samples(Graphics& graphics, std::function<void()> wake) : graphics_(graphics), wake_(std::move(wake)), thread_([this] { work(); }) {}

Samples::~Samples() {
    {
        const std::lock_guard lock(mutex_);
        ends_ = true;
    }
    wished_.notify_one();
    thread_.join();
}

void Samples::setBase(std::shared_ptr<const Pixels> base) {
    const std::lock_guard lock(mutex_);
    if (base == base_) return;
    base_ = std::move(base);
    std::erase_if(done_, [](const auto& entry) { return needsBase(entry.first.kind); });
    std::erase_if(wishes_, [](const Key& key) { return needsBase(key.kind); });
}

void Samples::setOwnBackdrops(Backdrops backdrops) {
    auto own = std::make_shared<const Backdrops>(std::move(backdrops));
    const std::lock_guard lock(mutex_);
    own_ = std::move(own);
}

std::shared_ptr<const Pixels> Samples::get(SampleKind kind, std::string_view id) {
    const std::shared_ptr<const Film> pictures = film(kind, id);
    return pictures ? pictures->front() : nullptr;
}

std::shared_ptr<const Samples::Film> Samples::film(SampleKind kind, std::string_view id) {
    const std::lock_guard lock(mutex_);
    const auto [slot, isNew] = done_.try_emplace(Key{kind, std::string(id)});
    slot->second.used = Clock::now();
    if (isNew) {
        wishes_.push_back(slot->first);
        wished_.notify_one();
        forgetOld(false);
    }
    return slot->second.film;
}

void Samples::forgetAll() {
    const std::lock_guard lock(mutex_);
    done_.clear();
    wishes_.clear();
}

void Samples::setGentle(bool gentle) {
    {
        const std::lock_guard lock(mutex_);
        if (gentle == gentle_) return;
        gentle_ = gentle;
    }
    wished_.notify_one();
}

void Samples::forgetUnseen() {
    const std::lock_guard lock(mutex_);
    forgetOld(true);
}

std::optional<Samples::Key> Samples::nextWish() {
    Clock::time_point latest{};
    for (const Key& key : wishes_) latest = std::max(latest, done_[key].used);
    std::erase_if(wishes_, [&](const Key& key) {
        const auto slot = done_.find(key);
        const bool isGone = latest - slot->second.used > kSeen;
        if (isGone) done_.erase(slot);  // asked for again when it comes back
        return isGone;
    });
    const auto rank = [this](const Key& key) {
        const Slot& slot = done_[key];
        return std::pair(slot.film == nullptr, slot.used);
    };
    const auto next = std::max_element(wishes_.begin(), wishes_.end(), [&](const Key& a, const Key& b) { return rank(a) < rank(b); });
    if (next == wishes_.end()) return std::nullopt;
    Key key = *next;
    wishes_.erase(next);
    return key;
}

void Samples::forgetOld(bool all) {
    const Clock::time_point lately = Clock::now() - (all ? std::chrono::milliseconds(kSeen) : std::chrono::milliseconds(kStaysAtLeast));
    for (const bool films : {true, false}) {
        std::vector<std::map<Key, Slot>::iterator> slots;
        for (auto slot = done_.begin(); slot != done_.end(); ++slot) {
            if (isFilm(slot->first.kind) == films) slots.push_back(slot);
        }
        const size_t most = all ? 0 : films ? kMostFilms : kMostStills;
        if (slots.size() <= most) continue;
        std::sort(slots.begin(), slots.end(), [](const auto& a, const auto& b) { return a->second.used < b->second.used; });
        // Never one that is on the screen, however large that is.
        for (size_t i = 0; i + most < slots.size() && slots[i]->second.used < lately; i++) {
            std::erase(wishes_, slots[i]->first);
            done_.erase(slots[i]);
        }
    }
}

void Samples::rest(std::unique_lock<std::mutex>& lock, Clock::duration worked) {
    if (!gentle_) return;
    const Clock::duration time = std::clamp<Clock::duration>(worked * kRestsFor, kShortestRest, kLongestRest);
    wished_.wait_for(lock, time, [this] { return ends_ || !gentle_; });
}

void Samples::work() {
    stepBack();
    std::unique_ptr<OffscreenPainter> painter;
    std::shared_ptr<const Pixels> base;
    OnePicture picture(nullptr);
    std::unique_lock lock(mutex_);
    while (true) {
        const auto hasWork = [this] { return ends_ || !wishes_.empty(); };
        if (!painter) {
            wished_.wait(lock, hasWork);
        } else if (!wished_.wait_for(lock, kRests, hasWork)) {
            lock.unlock();
            painter.reset();
            picture = OnePicture(base = nullptr);
            lock.lock();
            continue;
        }
        if (ends_) return;
        const std::optional<Key> wish = nextWish();
        if (!wish) continue;
        const Key& key = *wish;
        const bool changed = base != base_;
        // Something to look at soon, for every tile, before the first one moves.
        const bool isFirstLook = gentle_ && isFilm(key.kind) && done_[key].film == nullptr;
        base = base_;
        const std::shared_ptr<const Backdrops> own = own_;
        lock.unlock();
        if (changed) picture = OnePicture(base);
        if (!painter) painter = graphics_.makeOffscreen();
        auto film = std::make_shared<Film>();
        const int first = isFirstLook ? kMoments - 1 : 0, end = isFilm(key.kind) ? kMoments : 1;
        for (int moment = first; painter && moment < end; moment++) {
            const Clock::time_point began = Clock::now();
            film->push_back(std::make_shared<const Pixels>(painter->paint(planFor(key.kind, key.id, moment, picture, *own), picture, kSide, kSide)));
            std::unique_lock again(mutex_);
            rest(again, Clock::now() - began);
            if (ends_ || !done_.contains(key)) break;
        }
        lock.lock();
        // Of an old picture by now: it was asked for again.
        const auto slot = done_.find(key);
        // One that was forgotten on the way has only some of its pictures.
        const bool isWhole = film->empty() || film->size() == static_cast<size_t>(end - first);
        if (slot != done_.end() && !ends_ && isWhole && (base == base_ || !needsBase(key.kind))) {
            if (isFirstLook && !film->empty()) wishes_.push_back(key);
            slot->second.film = film->empty() ? nullptr : std::move(film);
        }
        lock.unlock();
        if (wake_) wake_();
        lock.lock();
    }
}

}  // namespace kortavo::engine
