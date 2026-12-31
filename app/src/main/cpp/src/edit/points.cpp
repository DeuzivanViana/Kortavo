#include "edit/points.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace kortavo::edit {
namespace {

using timeline::Animated;
using timeline::Contour;
using timeline::Keyframe;
using timeline::Node;

constexpr float kTiny = 1e-5f;

Node& nodeAt(Path& path, NodePlace place) { return path[place.contour].nodes[place.node]; }

Point between(Point a, Point b, float t) { return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t}; }

// The path as it is at one time, or at all times when it stands still.
void set(Animated& value, std::optional<Micros> key, float to) {
    if (key) value.addKey({*key, to, {}});
    else value = to;
}

// Runs a change for the path as it stands, or once for each of its keyframes. `change` reads at a time and writes with
// set().
template <typename Change>
void atAllTimes(const Path& path, Change change) {
    const std::vector<Micros> times = keyTimes(path);
    if (times.empty()) change(Micros{0}, std::optional<Micros>());
    else for (const Micros time : times) change(time, std::optional(time));
}

void copyEasings(const Animated& from, Node& to) {
    timeline::forEachNumber(to, [&](Animated& value) {
        for (const Keyframe& key : from.keys()) {
            if (&key != &from.keys().back()) value.setEasing(key.at, key.easing);
        }
    });
}

}  // namespace

bool exists(const Path& path, NodePlace place) { return place.contour < path.size() && place.node < path[place.contour].nodes.size(); }

size_t nodeCount(const Path& path) {
    size_t count = 0;
    for (const Contour& contour : path) count += contour.nodes.size();
    return count;
}

std::optional<NodePlace> insertNode(Path& path, NodePlace after, float part) {
    if (!exists(path, after) || nodeCount(path) >= timeline::kMostNodes) return std::nullopt;
    Contour& contour = path[after.contour];
    const size_t next = (after.node + 1) % contour.nodes.size();
    if (contour.nodes.size() < 2 || (next == 0 && !contour.closed)) return std::nullopt;
    const Node a = contour.nodes[after.node], b = contour.nodes[next];
    Node &from = contour.nodes[after.node], &to = contour.nodes[next], middle;
    bool isCurved = false;
    // De Casteljau: the two halves together are the same curve.
    atAllTimes(path, [&](Micros time, std::optional<Micros> key) {
        const Point p0{a.x.at(time), a.y.at(time)}, p3{b.x.at(time), b.y.at(time)};
        const Point p1{p0.x + a.outX.at(time), p0.y + a.outY.at(time)}, p2{p3.x + b.inX.at(time), p3.y + b.inY.at(time)};
        const bool curves = std::hypot(p1.x - p0.x, p1.y - p0.y) > kTiny || std::hypot(p2.x - p3.x, p2.y - p3.y) > kTiny;
        const Point q0 = between(p0, p1, part), q1 = between(p1, p2, part), q2 = between(p2, p3, part);
        const Point r0 = between(q0, q1, part), r1 = between(q1, q2, part), at = curves ? between(r0, r1, part) : between(p0, p3, part);
        set(middle.x, key, at.x);
        set(middle.y, key, at.y);
        isCurved |= curves;
        set(middle.inX, key, curves ? r0.x - at.x : 0);
        set(middle.inY, key, curves ? r0.y - at.y : 0);
        set(middle.outX, key, curves ? r1.x - at.x : 0);
        set(middle.outY, key, curves ? r1.y - at.y : 0);
        set(middle.round, key, 0);
        set(from.outX, key, q0.x - p0.x);
        set(from.outY, key, q0.y - p0.y);
        set(to.inX, key, q2.x - p3.x);
        set(to.inY, key, q2.y - p3.y);
    });
    middle.smooth = isCurved;
    copyEasings(a.x, middle);
    contour.nodes.insert(contour.nodes.begin() + static_cast<std::ptrdiff_t>(after.node + 1), middle);
    return NodePlace{after.contour, after.node + 1};
}

std::optional<NodePlace> addNode(Path& path, NodePlace after, Point at) {
    if (!exists(path, after) || nodeCount(path) >= timeline::kMostNodes) return std::nullopt;
    Node node = nodeAt(path, after);  // with its keyframes
    timeline::forEachNumber(node, [&](Animated& value) {
        const float to = &value == &node.x ? at.x : &value == &node.y ? at.y : 0;
        if (!value.isAnimated()) value = to;
        else for (const Keyframe& key : std::vector<Keyframe>(value.keys())) value.addKey({key.at, to, {}});
    });
    node.smooth = false;
    std::vector<Node>& nodes = path[after.contour].nodes;
    nodes.insert(nodes.begin() + static_cast<std::ptrdiff_t>(after.node + 1), node);
    return NodePlace{after.contour, after.node + 1};
}

void removeNodes(Path& path, std::vector<NodePlace> places) {
    std::sort(places.rbegin(), places.rend());
    for (const NodePlace place : places) {
        if (!exists(path, place)) continue;
        std::vector<Node>& nodes = path[place.contour].nodes;
        nodes.erase(nodes.begin() + static_cast<std::ptrdiff_t>(place.node));
    }
    std::erase_if(path, [](const Contour& contour) { return contour.nodes.size() < 2; });
}

void moveNodes(Path& path, const std::vector<NodePlace>& places, Micros time, Point by) {
    for (const NodePlace place : places) {
        if (!exists(path, place)) continue;
        Node& node = nodeAt(path, place);
        node.x.set(time, node.x.at(time) + by.x);
        node.y.set(time, node.y.at(time) + by.y);
    }
}

void moveHandle(Path& path, NodePlace place, Handle handle, Micros time, Point to, Point size) {
    if (!exists(path, place)) return;
    Node& node = nodeAt(path, place);
    const bool isOut = handle == Handle::Out;
    (isOut ? node.outX : node.inX).set(time, to.x);
    (isOut ? node.outY : node.inY).set(time, to.y);
    if (!node.smooth) return;
    // The other one turns along and keeps its length.
    Animated &x = isOut ? node.inX : node.outX, &y = isOut ? node.inY : node.outY;
    const float length = std::hypot(to.x * size.x, to.y * size.y), other = std::hypot(x.at(time) * size.x, y.at(time) * size.y);
    if (length < kTiny) return;
    x.set(time, -to.x * other / length);
    y.set(time, -to.y * other / length);
}

void setRound(Path& path, const std::vector<NodePlace>& places, Micros time, float round) {
    for (const NodePlace place : places) {
        if (exists(path, place)) nodeAt(path, place).round.set(time, round);
    }
}

void setSmooth(Path& path, const std::vector<NodePlace>& places, bool smooth, Point size) {
    for (const NodePlace place : places) {
        if (!exists(path, place)) continue;
        const Contour& contour = path[place.contour];
        const size_t count = contour.nodes.size();
        const bool isFirst = !contour.closed && place.node == 0, isLast = !contour.closed && place.node + 1 == count;
        const Node before = contour.nodes[(place.node + count - 1) % count], after = contour.nodes[(place.node + 1) % count];
        Node& node = nodeAt(path, place);
        node.smooth = smooth;
        atAllTimes(path, [&](Micros time, std::optional<Micros> key) {
            Point in, out;
            if (smooth) {
                // Along the line between its neighbours, a third of the way to each.
                const Point here{node.x.at(time) * size.x, node.y.at(time) * size.y};
                const Point a = isFirst ? here : Point{before.x.at(time) * size.x, before.y.at(time) * size.y}, b = isLast ? here : Point{after.x.at(time) * size.x, after.y.at(time) * size.y};
                const float way = std::max(std::hypot(b.x - a.x, b.y - a.y), kTiny);
                const Point along{(b.x - a.x) / way, (b.y - a.y) / way};
                const float back = std::hypot(here.x - a.x, here.y - a.y) / 3, on = std::hypot(b.x - here.x, b.y - here.y) / 3;
                in = {-along.x * back / size.x, -along.y * back / size.y};
                out = {along.x * on / size.x, along.y * on / size.y};
            }
            set(node.inX, key, in.x);
            set(node.inY, key, in.y);
            set(node.outX, key, out.x);
            set(node.outY, key, out.y);
        });
    }
}

std::optional<size_t> addContour(Path& path, Point size) {
    if (nodeCount(path) + 4 > timeline::kMostNodes) return std::nullopt;
    const float side = std::min(size.x, size.y) * 0.3f;
    Contour contour;
    for (const Point corner : {Point{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}) {
        Node node;
        node.x = corner.x * side / size.x;
        node.y = corner.y * side / size.y;
        contour.nodes.push_back(node);
    }
    const std::vector<Micros> times = keyTimes(path);
    for (Node& node : contour.nodes) {
        timeline::forEachNumber(node, [&](Animated& value) {
            for (const Micros time : times) value.addKey({time, value.at(time), {}});
        });
    }
    path.push_back(std::move(contour));
    return path.size() - 1;
}

std::optional<size_t> duplicateContour(Path& path, size_t contour) {
    if (contour >= path.size() || nodeCount(path) + path[contour].nodes.size() > timeline::kMostNodes) return std::nullopt;
    Contour copy = path[contour];
    // A little aside, or nobody would see it.
    for (Node& node : copy.nodes) {
        atAllTimes(path, [&](Micros time, std::optional<Micros> key) {
            set(node.x, key, node.x.at(time) + 0.12f);
            set(node.y, key, node.y.at(time) + 0.12f);
        });
    }
    path.insert(path.begin() + static_cast<std::ptrdiff_t>(contour + 1), std::move(copy));
    return contour + 1;
}

void removeContour(Path& path, size_t contour) {
    if (contour < path.size()) path.erase(path.begin() + static_cast<std::ptrdiff_t>(contour));
}

// ---------------------------------------------------------------- keyframes

std::vector<Micros> keyTimes(const Path& path) {
    std::vector<Micros> times;
    timeline::forEachNumber(const_cast<Path&>(path), [&](const Animated& value) {
        for (const Keyframe& key : value.keys()) times.push_back(key.at);
    });
    std::sort(times.begin(), times.end());
    times.erase(std::unique(times.begin(), times.end(), [](Micros a, Micros b) { return std::llabs(a - b) <= timeline::kKeyframeReach; }), times.end());
    return times;
}

bool isMoving(const Path& path) {
    bool moves = false;
    timeline::forEachNumber(const_cast<Path&>(path), [&](const Animated& value) { moves |= value.isAnimated(); });
    return moves;
}

bool hasKey(const Path& path, Micros time) {
    bool has = false;
    timeline::forEachNumber(const_cast<Path&>(path), [&](const Animated& value) { has |= value.keyAt(time) != nullptr; });
    return has;
}

void setKey(Path& path, Micros time, bool on) {
    timeline::forEachNumber(path, [&](Animated& value) {
        if (on) value.addKey({time, value.at(time), {}});
        else value.removeKey(time);
    });
}

void setEasing(Path& path, Micros time, const timeline::Easing& easing) {
    timeline::forEachNumber(path, [&](Animated& value) { value.setEasing(time, easing); });
}

}  // namespace kortavo::edit
