#include "edit/pen.h"

#include <algorithm>
#include <cmath>

#include "edit/operations.h"

namespace kortavo::edit {
namespace {

using timeline::Point;
using timeline::ShapeContent;

constexpr float kSmallest = 0.01f;  // side of a shape: a straight line has no height to measure its points by
constexpr float kLead = 1.0f / 3;   // of the way to the next point, a soft handle reaches

bool isNone(Point p) { return p.x == 0 && p.y == 0; }

void soften(PenLine& line) {
    std::vector<PenPoint>& points = line.points;
    for (size_t i = 0; i < points.size(); i++) {
        PenPoint& point = points[i];
        const bool isEnd = i == 0 || i + 1 == points.size();
        if (!point.smooth || !isNone(point.in) || !isNone(point.out) || points.size() < 3 || (isEnd && !line.closed)) continue;
        const Point before = points[(i + points.size() - 1) % points.size()].at, after = points[(i + 1) % points.size()].at;
        const float length = std::hypot(after.x - before.x, after.y - before.y);
        if (length <= 0) continue;
        const Point way{(after.x - before.x) / length, (after.y - before.y) / length};
        const float back = std::hypot(point.at.x - before.x, point.at.y - before.y) * kLead, on = std::hypot(after.x - point.at.x, after.y - point.at.y) * kLead;
        point.in = {-way.x * back, -way.y * back};
        point.out = {way.x * on, way.y * on};
    }
}

}  // namespace

PenLine penLineOf(const timeline::Clip& clip) {
    const auto* shape = clip.as<ShapeContent>();
    if (shape == nullptr || shape->outline != "path" || shape->path.size() != 1) return {};
    const Point half{shape->width.base() / 2, shape->height.base() / 2}, middle{clip.look.transform.x.base(), clip.look.transform.y.base()};
    PenLine line{{}, shape->path.front().closed};
    for (const timeline::Node& node : shape->path.front().nodes) {
        line.points.push_back({{middle.x + node.x.base() * half.x, middle.y + node.y.base() * half.y},
                               {node.inX.base() * half.x, node.inY.base() * half.y},
                               {node.outX.base() * half.x, node.outY.base() * half.y},
                               node.smooth});
    }
    return line;
}

void setPenLine(timeline::Clip& clip, PenLine line) {
    auto* shape = clip.as<ShapeContent>();
    if (shape == nullptr || line.points.size() < 2) return;
    soften(line);
    Point low = line.points.front().at, high = low;
    for (const PenPoint& point : line.points) {
        low = {std::min(low.x, point.at.x), std::min(low.y, point.at.y)};
        high = {std::max(high.x, point.at.x), std::max(high.y, point.at.y)};
    }
    const float width = std::max(high.x - low.x, kSmallest), height = std::max(high.y - low.y, kSmallest);
    const Point middle{(low.x + high.x) / 2, (low.y + high.y) / 2}, half{width / 2, height / 2};
    timeline::Contour contour;
    contour.closed = line.closed;
    for (const PenPoint& point : line.points) {
        timeline::Node node;
        node.x = (point.at.x - middle.x) / half.x;
        node.y = (point.at.y - middle.y) / half.y;
        node.inX = point.in.x / half.x;
        node.inY = point.in.y / half.y;
        node.outX = point.out.x / half.x;
        node.outY = point.out.y / half.y;
        node.smooth = point.smooth;
        contour.nodes.push_back(node);
    }
    shape->path = {contour};
    shape->width = width;
    shape->height = height;
    shape->fill = line.closed ? timeline::Fill::Plain : timeline::Fill::None;
    shape->stroke = line.closed ? 0 : kPenWidth / std::min(width, height);
    clip.look.transform.x = middle.x;
    clip.look.transform.y = middle.y;
}

ClipId addPenLine(Project& project, PenLine line, Color color, Micros at, Micros duration) {
    if (line.points.size() < 2) return ClipId::None;
    ShapeContent shape;
    shape.outline = "path";
    shape.color = shape.strokeColor = color;
    const ClipId id = addClip(project, std::move(shape), at, duration);
    setPenLine(*project.clip(id), std::move(line));
    return id;
}

}  // namespace kortavo::edit
