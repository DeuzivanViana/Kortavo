#include "engine/target_follower.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <utility>

#include "engine/exact_frames.h"
#include "engine/solo.h"

namespace kortavo::engine {
namespace {

using timeline::Spot;

constexpr int kSide = 480;  // of the longer side of the pictures that are looked at
constexpr int kGrid = 14, kMostSpots = 70, kFewestSpots = 6;
constexpr int kReach = 4;            // of the window around a spot, on each side
constexpr int kTurns = 12;           // of the search for a spot on each copy, at most
constexpr float kEnough = 0.01f;     // pixels
constexpr float kLeastSlope = 4;     // of the light around a spot, for it to be told from its neighbours
constexpr float kThereAndBack = 0.8f;  // pixels a spot may be off after it was followed back
constexpr int kPatch = 24;           // points across the picture of the target that is kept
constexpr float kLeastContrast = 2.5f;
constexpr float kSame = 0.55f;       // likeness: below it is something else
constexpr float kSurelySame = 0.78f; // to be found again
constexpr float kLikeAtFirst = 0.65f, kKnownLook = 0.8f, kLearn = 0.08f;
constexpr float kSurely = 0.6f;     // of the spots: when so many agree, it is believed to be the same though it looks different
constexpr size_t kMostLooks = 10;
constexpr float kMostGrowth = 1.35f, kMostTurn = 0.5f;  // from one picture to the next
constexpr float kSmallest = 6;       // pixels, of the box
constexpr float kMostShrunk = 0.15f;
constexpr int kSearchPatch = 12;
constexpr float kFirstLook = 3, kLookFurther = 0.03f;  // times the box, and heights of the picture for each picture it is lost
constexpr int kLongLost = 30, kRestBetween = 3;        // pictures: after so many, it is looked for only now and then
constexpr int64_t kAtOnce = 30;      // pictures kept in memory on the way back

struct Vec {
    float x = 0, y = 0;
};

// Where the target is in a picture, in pixels, and how it lies there.
struct Pose {
    float x = 0, y = 0, size = 1, turn = 0;

    Vec at(float across, float down) const {
        const float c = std::cos(turn) * size, s = std::sin(turn) * size;
        return {x + across * c - down * s, y + across * s + down * c};
    }
};

// Light between the pixels. Beyond the edges it is that of the edge.
float lightAt(const GrayPicture& picture, float x, float y) {
    x = std::clamp(x, 0.0f, static_cast<float>(picture.width - 1));
    y = std::clamp(y, 0.0f, static_cast<float>(picture.height - 1));
    const int ix = std::min(static_cast<int>(x), picture.width - 2), iy = std::min(static_cast<int>(y), picture.height - 2);
    const float fx = x - static_cast<float>(ix), fy = y - static_cast<float>(iy);
    return (picture.at(ix, iy) * (1 - fx) + picture.at(ix + 1, iy) * fx) * (1 - fy) + (picture.at(ix, iy + 1) * (1 - fx) + picture.at(ix + 1, iy + 1) * fx) * fy;
}

// ---------------------------------------------------------------- how it looks

// The target in small, without how bright it is and how strong its contrast: two of them are compared by a sum. Points
// near the corners of the box count nothing, because there is mostly what lies behind.
struct Patch {
    int side = 0;
    std::vector<float> light;
    float contrast = 0;
};

const std::vector<float>& weightsOf(int side) {
    static const auto make = [](int points) {
        std::vector<float> weights;
        for (int row = 0; row < points; row++) {
            for (int column = 0; column < points; column++) {
                const float x = (static_cast<float>(column) + 0.5f) / static_cast<float>(points) * 2 - 1, y = (static_cast<float>(row) + 0.5f) / static_cast<float>(points) * 2 - 1;
                weights.push_back(std::max(0.0f, 1 - (x * x + y * y) * 0.8f));
            }
        }
        return weights;
    };
    static const std::vector<float> fine = make(kPatch), coarse = make(kSearchPatch);
    return side == kPatch ? fine : coarse;
}

void normalize(Patch& patch) {
    const std::vector<float>& weights = weightsOf(patch.side);
    float all = 0, mean = 0, square = 0;
    for (size_t i = 0; i < patch.light.size(); i++) {
        all += weights[i];
        mean += weights[i] * patch.light[i];
    }
    mean /= all;
    for (size_t i = 0; i < patch.light.size(); i++) {
        patch.light[i] -= mean;
        square += weights[i] * patch.light[i] * patch.light[i];
    }
    patch.contrast = std::sqrt(square / all);
    const float by = 1 / std::max(std::sqrt(square), 1e-3f);
    for (float& light : patch.light) light *= by;
}

Patch patchAt(const GrayPicture& picture, const Pose& pose, float width, float height, int side = kPatch) {
    Patch patch{side, {}, 0};
    patch.light.reserve(static_cast<size_t>(side) * static_cast<size_t>(side));
    for (int row = 0; row < side; row++) {
        for (int column = 0; column < side; column++) {
            const Vec at = pose.at(((static_cast<float>(column) + 0.5f) / static_cast<float>(side) - 0.5f) * width, ((static_cast<float>(row) + 0.5f) / static_cast<float>(side) - 0.5f) * height);
            patch.light.push_back(lightAt(picture, at.x, at.y));
        }
    }
    normalize(patch);
    return patch;
}

// 1: the same, 0: nothing in common.
float likeness(const Patch& a, const Patch& b) {
    const std::vector<float>& weights = weightsOf(a.side);
    float sum = 0;
    for (size_t i = 0; i < a.light.size(); i++) sum += weights[i] * a.light[i] * b.light[i];
    return sum;
}

// ---------------------------------------------------------------- how it moves

// Where a spot of `before` is in `after`, by Lucas and Kanade's method, from the coarsest copy to the finest.
std::optional<Vec> followSpot(const std::vector<GrayPicture>& before, const std::vector<GrayPicture>& after, Vec from, Vec guess) {
    Vec way{(guess.x - from.x), (guess.y - from.y)};
    const auto coarsest = static_cast<float>(1 << (before.size() - 1));
    way = {way.x / coarsest, way.y / coarsest};
    for (size_t level = before.size(); level-- > 0;) {
        const auto scale = static_cast<float>(1 << level);
        // The middle of the first of four pixels is half a pixel from the middle of all of them.
        const float x = (from.x + 0.5f) / scale - 0.5f, y = (from.y + 0.5f) / scale - 0.5f;
        std::array<float, (2 * kReach + 1) * (2 * kReach + 1)> light{}, slopeX{}, slopeY{};
        float xx = 0, xy = 0, yy = 0;
        size_t i = 0;
        for (int row = -kReach; row <= kReach; row++) {
            for (int column = -kReach; column <= kReach; column++, i++) {
                const float px = x + static_cast<float>(column), py = y + static_cast<float>(row);
                light[i] = lightAt(before[level], px, py);
                slopeX[i] = (lightAt(before[level], px + 1, py) - lightAt(before[level], px - 1, py)) / 2;
                slopeY[i] = (lightAt(before[level], px, py + 1) - lightAt(before[level], px, py - 1)) / 2;
                xx += slopeX[i] * slopeX[i];
                xy += slopeX[i] * slopeY[i];
                yy += slopeY[i] * slopeY[i];
            }
        }
        const float whole = xx * yy - xy * xy;
        if (whole > 1) {
            for (int turn = 0; turn < kTurns; turn++) {
                float oddX = 0, oddY = 0;
                i = 0;
                for (int row = -kReach; row <= kReach; row++) {
                    for (int column = -kReach; column <= kReach; column++, i++) {
                        const float odd = light[i] - lightAt(after[level], x + way.x + static_cast<float>(column), y + way.y + static_cast<float>(row));
                        oddX += odd * slopeX[i];
                        oddY += odd * slopeY[i];
                    }
                }
                const Vec step{(yy * oddX - xy * oddY) / whole, (xx * oddY - xy * oddX) / whole};
                way = {way.x + step.x, way.y + step.y};
                if (std::hypot(step.x, step.y) < kEnough) break;
            }
        } else if (level == 0) {
            return std::nullopt;
        }
        if (level > 0) way = {way.x * 2, way.y * 2};
    }
    const Vec to{from.x + way.x, from.y + way.y};
    const GrayPicture& picture = after.front();
    if (!(to.x >= 0 && to.y >= 0 && to.x <= static_cast<float>(picture.width - 1) && to.y <= static_cast<float>(picture.height - 1))) return std::nullopt;
    return to;
}

struct Pair {
    Vec from, to;
};

float middleOf(std::vector<float>& values) {
    const auto half = values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2);
    std::nth_element(values.begin(), half, values.end());
    return *half;
}

// How the pairs moved together: `size` and `turn`, around a place, and where that place went.
struct Together {
    float size = 1, turn = 0;
    Vec from, to;
    float share = 0;  // of the spots, that agree

    Vec at(Vec p) const {
        const float c = std::cos(turn) * size, s = std::sin(turn) * size, x = p.x - from.x, y = p.y - from.y;
        return {to.x + x * c - y * s, to.y + x * s + y * c};
    }
};

Together fit(const std::vector<Pair>& pairs) {
    Together all;
    const auto count = static_cast<float>(pairs.size());
    for (const Pair& pair : pairs) {
        all.from = {all.from.x + pair.from.x / count, all.from.y + pair.from.y / count};
        all.to = {all.to.x + pair.to.x / count, all.to.y + pair.to.y / count};
    }
    float same = 0, across = 0, square = 0;
    for (const Pair& pair : pairs) {
        const Vec a{pair.from.x - all.from.x, pair.from.y - all.from.y}, b{pair.to.x - all.to.x, pair.to.y - all.to.y};
        same += a.x * b.x + a.y * b.y;
        across += a.x * b.y - a.y * b.x;
        square += a.x * a.x + a.y * a.y;
    }
    if (square > 1) {
        all.size = std::hypot(same, across) / square;
        all.turn = std::atan2(across, same);
    }
    return all;
}

// By what most of them say. Nothing when they do not agree.
std::optional<Together> agree(std::vector<Pair> pairs, size_t asked, float reach) {
    if (pairs.size() < kFewestSpots) return std::nullopt;
    std::vector<float> sizes, turns, xs, ys;
    for (size_t i = 0; i < pairs.size(); i++) {
        for (size_t j = i + 1; j < pairs.size(); j++) {
            const Vec a{pairs[j].from.x - pairs[i].from.x, pairs[j].from.y - pairs[i].from.y}, b{pairs[j].to.x - pairs[i].to.x, pairs[j].to.y - pairs[i].to.y};
            const float length = std::hypot(a.x, a.y);
            if (length < 4) continue;
            sizes.push_back(std::hypot(b.x, b.y) / length);
            turns.push_back(std::atan2(a.x * b.y - a.y * b.x, a.x * b.x + a.y * b.y));
        }
    }
    Together most;
    if (!sizes.empty()) {
        most.size = middleOf(sizes);
        most.turn = middleOf(turns);
    }
    for (const Pair& pair : pairs) {
        const Vec to = most.at(pair.from);
        xs.push_back(pair.to.x - to.x);
        ys.push_back(pair.to.y - to.y);
    }
    most.to = {middleOf(xs), middleOf(ys)};
    const size_t before = pairs.size();
    // Closer and closer to those that fit.
    for (const float near : {std::max(2.0f, reach * 0.12f), std::max(1.2f, reach * 0.05f)}) {
        std::vector<Pair> fitting;
        for (const Pair& pair : pairs) {
            const Vec to = most.at(pair.from);
            if (std::hypot(to.x - pair.to.x, to.y - pair.to.y) < near) fitting.push_back(pair);
        }
        if (fitting.size() < kFewestSpots || fitting.size() * 3 < before) return std::nullopt;
        most = fit(fitting);
        pairs = std::move(fitting);
    }
    if (most.size > kMostGrowth || most.size < 1 / kMostGrowth || std::fabs(most.turn) > kMostTurn) return std::nullopt;
    most.share = static_cast<float>(pairs.size()) / static_cast<float>(asked);
    return most;
}

}  // namespace

// ---------------------------------------------------------------- one picture after the other

struct TargetFollower::State {
    float width, height;  // of the box at size 1, in pixels
    Pose pose;
    Vec speed;
    std::vector<GrayPicture> before;
    std::vector<Patch> looks;  // the first one, and others it had when it was surely there
    float share = 0;           // of the spots that agreed on the last step
    float usual = 1;  // size, over the last second or two that it was surely there
    bool seen = true;
    int lost = 0;  // pictures ago

    float narrow() const { return std::min(width, height) * pose.size; }

    // Places inside of the box where the light changes in both directions, the best ones.
    std::vector<Vec> spots() const {
        const GrayPicture& picture = before.front();
        std::vector<std::pair<float, Vec>> found;
        for (int row = 0; row < kGrid; row++) {
            for (int column = 0; column < kGrid; column++) {
                const float across = (static_cast<float>(column) + 0.5f) / kGrid - 0.5f, down = (static_cast<float>(row) + 0.5f) / kGrid - 0.5f;
                if (across * across + down * down > 0.22f) continue;
                const Vec at = pose.at(across * width, down * height);
                if (at.x < 1 || at.y < 1 || at.x > static_cast<float>(picture.width - 2) || at.y > static_cast<float>(picture.height - 2)) continue;
                float xx = 0, xy = 0, yy = 0;
                for (int y = -2; y <= 2; y++) {
                    for (int x = -2; x <= 2; x++) {
                        const float px = at.x + static_cast<float>(x), py = at.y + static_cast<float>(y);
                        const float slopeX = (lightAt(picture, px + 1, py) - lightAt(picture, px - 1, py)) / 2, slopeY = (lightAt(picture, px, py + 1) - lightAt(picture, px, py - 1)) / 2;
                        xx += slopeX * slopeX;
                        xy += slopeX * slopeY;
                        yy += slopeY * slopeY;
                    }
                }
                const float least = (xx + yy - std::hypot(xx - yy, 2 * xy)) / 2 / 25;
                if (least > kLeastSlope) found.emplace_back(least, at);
            }
        }
        std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        if (found.size() > kMostSpots) found.resize(kMostSpots);
        std::vector<Vec> spots;
        for (const auto& [least, at] : found) spots.push_back(at);
        return spots;
    }

    float likenessOf(const Patch& now) const {
        float best = 0;
        for (const Patch& look : looks) best = std::max(best, likeness(look, now));
        return best;
    }
    float likenessAt(const GrayPicture& picture, const Pose& at) const {
        return likenessOf(patchAt(picture, at, width, height));
    }

    std::optional<Pose> moved(const std::vector<GrayPicture>& after) {
        std::vector<Pair> pairs;
        const std::vector<Vec> asked = spots();
        for (const Vec& from : asked) {
            const auto to = followSpot(before, after, from, {from.x + speed.x, from.y + speed.y});
            if (!to) continue;
            const auto back = followSpot(after, before, *to, from);
            if (back && std::hypot(back->x - from.x, back->y - from.y) < kThereAndBack) pairs.push_back({from, *to});
        }
        const auto all = agree(std::move(pairs), asked.size(), narrow());
        share = all ? all->share : 0;
        if (!all) return std::nullopt;
        const Vec to = all->at({pose.x, pose.y});
        return Pose{to.x, to.y, pose.size * all->size, pose.turn + all->turn};
    }

    // Small errors of every step add up. Where it still looks as it did at first, that says better where it is.
    Pose settled(const GrayPicture& picture, Pose at) const {
        float best = likeness(looks.front(), patchAt(picture, at, width, height));
        if (best < kLikeAtFirst) return at;
        const float pixel = std::max(0.5f, narrow() / kPatch / 2);
        for (float step = pixel; step > pixel / 5; step /= 2) {
            const float grow = 1 + step / std::max(narrow(), 1.0f), turn = step / std::max(narrow(), 1.0f);
            for (const Pose& way : {Pose{step, 0, 1, 0}, Pose{-step, 0, 1, 0}, Pose{0, step, 1, 0}, Pose{0, -step, 1, 0}, Pose{0, 0, grow, 0}, Pose{0, 0, 1 / grow, 0}, Pose{0, 0, 1, turn}, Pose{0, 0, 1, -turn}}) {
                const Pose there{at.x + way.x, at.y + way.y, at.size * way.size, at.turn + way.turn};
                if (const float now = likeness(looks.front(), patchAt(picture, there, width, height)); now > best) {
                    best = now;
                    at = there;
                }
            }
        }
        return at;
    }

    // Further and further around where it was last, on a copy that is just fine enough, and then closer where it is most alike.
    std::optional<Pose> found(const std::vector<GrayPicture>& after) const {
        size_t level = 0;
        while (level + 1 < after.size() && narrow() / static_cast<float>(2 << level) >= kSearchPatch) level++;
        const GrayPicture& small = after[level];
        const auto scale = static_cast<float>(1 << level);
        const Pose own{0, 0, usual, pose.turn};
        // The kept picture of the target in fewer points.
        const auto coarse = [](const Patch& from) {
            Patch patch{kSearchPatch, {}, 0};
            for (int row = 0; row < kPatch; row += 2) {
                for (int column = 0; column < kPatch; column += 2) {
                    const auto at = [&](int x, int y) { return from.light[static_cast<size_t>((row + y) * kPatch + column + x)]; };
                    patch.light.push_back((at(0, 0) + at(1, 0) + at(0, 1) + at(1, 1)) / 4);
                }
            }
            normalize(patch);
            return patch;
        };
        std::vector<Patch> wanted;
        for (const Patch& look : looks) wanted.push_back(coarse(look));
        const float stride = std::max(1.0f, narrow() / scale / 10);
        std::vector<std::pair<float, Pose>> places;
        const float around = (narrow() * kFirstLook + static_cast<float>(lost) * kLookFurther * static_cast<float>(after.front().height)) / scale;
        const float left = std::max(0.0f, pose.x / scale - around), right = std::min(static_cast<float>(small.width), pose.x / scale + around);
        const float top = std::max(0.0f, pose.y / scale - around), bottom = std::min(static_cast<float>(small.height), pose.y / scale + around);
        for (const float size : {1.0f, 0.8f, 1.25f}) {
            for (float y = top; y < bottom; y += stride) {
                for (float x = left; x < right; x += stride) {
                    const Patch now = patchAt(small, {x, y, own.size * size / scale, own.turn}, width, height, kSearchPatch);
                    float alike = 0;
                    for (const Patch& look : wanted) alike = std::max(alike, likeness(look, now));
                    if (alike > kSame) places.emplace_back(alike, Pose{(x + 0.5f) * scale - 0.5f, (y + 0.5f) * scale - 0.5f, own.size * size, own.turn});
                }
            }
        }
        const size_t most = std::min<size_t>(places.size(), 6);
        std::partial_sort(places.begin(), places.begin() + static_cast<std::ptrdiff_t>(most), places.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        std::optional<Pose> best;
        float alike = kSurelySame;
        for (size_t i = 0; i < most; i++) {
            Pose at = places[i].second;
            float here = likenessAt(after.front(), at);
            for (float step = stride * scale / 2; step > 0.2f; step /= 2) {
                for (const Pose& way : {Pose{step, 0, 1, 0}, Pose{-step, 0, 1, 0}, Pose{0, step, 1, 0}, Pose{0, -step, 1, 0}, Pose{0, 0, 1 + step / narrow(), 0}, Pose{0, 0, 1 / (1 + step / narrow()), 0}}) {
                    const Pose there{at.x + way.x, at.y + way.y, at.size * way.size, at.turn};
                    if (const float now = likenessAt(after.front(), there); now > here) {
                        here = now;
                        at = there;
                    }
                }
            }
            if (here > alike) {
                alike = here;
                best = at;
            }
        }
        return best;
    }

    void learn(const GrayPicture& picture) {
        Patch now = patchAt(picture, pose, width, height);
        const float alike = likenessOf(now);
        if (alike > kSame) usual += (pose.size - usual) * kLearn;
        if (share < kSurely || alike > kKnownLook) return;
        if (looks.size() >= kMostLooks) looks.erase(looks.begin() + 1);
        looks.push_back(std::move(now));
    }
};

TargetFollower::TargetFollower(const GrayPicture& first, const Area& area) : state_(std::make_unique<State>()) {
    State& s = *state_;
    const auto height = static_cast<float>(first.height);
    s.width = std::max(area.width * height, kSmallest);
    s.height = std::max(area.height * height, kSmallest);
    s.pose = {area.x * height + static_cast<float>(first.width - 1) / 2, area.y * height + static_cast<float>(first.height - 1) / 2, 1, 0};
    s.before = copiesOf(first);
    s.looks = {patchAt(first, s.pose, s.width, s.height)};
}

TargetFollower::~TargetFollower() = default;

bool TargetFollower::canFollow() const { return state_->looks.front().contrast >= kLeastContrast; }

Spot TargetFollower::next(const GrayPicture& picture) {
    State& s = *state_;
    std::vector<GrayPicture> after = copiesOf(picture);
    std::optional<Pose> now = s.seen ? s.moved(after) : std::nullopt;
    const float tiny = std::max(kSmallest / std::min(s.width, s.height) / 2, kMostShrunk), huge = static_cast<float>(picture.height) * 3 / std::max(s.width, s.height);
    const auto isThere = [&](const Pose& at) {
        return at.size > tiny && at.size < huge && at.x > 0 && at.y > 0 && at.x < static_cast<float>(picture.width - 1) && at.y < static_cast<float>(picture.height - 1);
    };
    if (now && (!isThere(*now) || (s.share < kSurely && s.likenessAt(after.front(), *now) < kSame))) now.reset();
    if (now) now = s.settled(after.front(), *now);
    else if (s.lost < kLongLost || s.lost % kRestBetween == 0) now = s.found(after);
    s.seen = now.has_value();
    s.lost = s.seen ? 0 : s.lost + 1;
    if (now) {
        s.speed = {now->x - s.pose.x, now->y - s.pose.y};
        s.pose = *now;
        s.learn(after.front());
    } else {
        s.speed = {};
    }
    s.before = std::move(after);
    const auto height = static_cast<float>(picture.height);
    return {(s.pose.x - static_cast<float>(picture.width - 1) / 2) / height, (s.pose.y - static_cast<float>(picture.height - 1) / 2) / height, s.pose.size, s.pose.turn * 180 / std::numbers::pi_v<float>, s.seen};
}

// ---------------------------------------------------------------- a file

Status followTarget(const timeline::Asset& asset, const Area& area, Micros at, Micros from, Micros to, media::MediaLibrary& library, Graphics& graphics, Progress& progress, timeline::TargetPath& path) {
    const std::unique_ptr<OffscreenPainter> painter = graphics.makeOffscreen();
    if (!painter) return Status::failure("The graphics chip gives no room for this");
    const timeline::Project solo = soloProject(asset, 0, asset.duration);
    ExactFrames frames(library, solo);
    const double scale = static_cast<double>(kSide) / std::max({asset.width, asset.height, 1});
    const auto side = [scale](int length) { return std::max(32, static_cast<int>(std::lround(length * scale / 2)) * 2); };
    at = std::clamp<Micros>(at, 0, std::max<Micros>(asset.duration - 1, 0));
    const int64_t back = std::max<Micros>(at - from, 0) / path.step, on = std::max<Micros>(std::min(to, asset.duration) - at, 0) / path.step;
    const auto pictureAt = [&](int64_t i) { return grayOf(painter->paint(render::planFrame(solo, std::clamp<Micros>(at + i * path.step, 0, asset.duration - 1)), frames, side(asset.width), side(asset.height))); };

    path.from = at - back * path.step;
    path.spots.assign(static_cast<size_t>(back + on + 1), {});
    const auto spotOf = [&](int64_t i) -> Spot& { return path.spots[static_cast<size_t>(back + i)]; };
    spotOf(0) = {area.x, area.y};
    const GrayPicture first = pictureAt(0);
    int64_t done = 0;
    const auto count = [&] { progress.count(++done, back + on, Progress::Unit::Frames); };
    TargetFollower forwards(first, area);
    if (!frames.missedOne() && !forwards.canFollow()) return Status::failure("There is too little to see in the box");
    for (int64_t i = 1; i <= on; i++) {
        if (progress.cancelled()) return Status::cancelled();
        spotOf(i) = forwards.next(pictureAt(i));
        if (frames.missedOne()) return Status::failure("The video cannot be read");
        count();
    }
    // Decoders only go forwards, so the way back is read in short pieces, the last one first.
    TargetFollower backwards(first, area);
    for (int64_t end = 0; end < back; end += kAtOnce) {
        const int64_t length = std::min(kAtOnce, back - end);
        std::vector<GrayPicture> pictures;
        for (int64_t i = length; i > 0; i--) {
            if (progress.cancelled()) return Status::cancelled();
            pictures.push_back(pictureAt(-end - i));
            if (frames.missedOne()) return Status::failure("The video cannot be read");
        }
        for (int64_t i = 1; i <= length; i++) {
            if (progress.cancelled()) return Status::cancelled();
            spotOf(-end - i) = backwards.next(pictures[static_cast<size_t>(length - i)]);
            count();
        }
    }
    return Status::success();
}

}  // namespace kortavo::engine
