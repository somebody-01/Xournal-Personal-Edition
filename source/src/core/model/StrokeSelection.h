// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

#include "model/Point.h"
#include "model/StrokeCapStyle.h"
#include "util/Range.h"

namespace xoj::selection {

namespace detail {
inline bool intersectsDot(const Range& box, const Point& p, double radius) {
    const double dx = p.x - std::clamp(p.x, box.minX, box.maxX);
    const double dy = p.y - std::clamp(p.y, box.minY, box.maxY);
    return dx * dx + dy * dy <= radius * radius;
}

inline bool intersectsSegment(const Range& box, const Point& p, const Point& q, double radius, StrokeCapStyle start,
                              StrokeCapStyle end) {
    if ((start == ROUND && intersectsDot(box, p, radius)) || (end == ROUND && intersectsDot(box, q, radius))) {
        return true;
    }

    const double length = std::hypot(q.x - p.x, q.y - p.y);
    if (length == 0) {
        return false;
    }

    // The body of a thick segment is a rotated rectangle. Test the four separating axes
    // (page x/y and the segment's tangent/normal) even when both endpoints are outside.
    const double tx = (q.x - p.x) / length;
    const double ty = (q.y - p.y) / length;
    const double first = start == SQUARE ? -radius : 0;
    const double last = end == SQUARE ? length + radius : length;
    const double halfLength = (last - first) * 0.5;
    const double mid = (first + last) * 0.5;
    const double dx = (box.minX + box.maxX) * 0.5 - (p.x + mid * tx);
    const double dy = (box.minY + box.maxY) * 0.5 - (p.y + mid * ty);
    const double halfWidth = (box.maxX - box.minX) * 0.5;
    const double halfHeight = (box.maxY - box.minY) * 0.5;
    const double ax = std::abs(tx);
    const double ay = std::abs(ty);
    return std::abs(dx) <= halfWidth + ax * halfLength + ay * radius &&
           std::abs(dy) <= halfHeight + ay * halfLength + ax * radius &&
           std::abs(dx * tx + dy * ty) <= halfLength + ax * halfWidth + ay * halfHeight &&
           std::abs(dx * ty - dy * tx) <= radius + ay * halfWidth + ax * halfHeight;
}
}  // namespace detail

inline bool intersectsStroke(const Range& box, std::span<const Point> points, double width, bool filled,
                             StrokeCapStyle cap, bool usePressure = true) {
    if (points.empty()) {
        return false;
    }
    const auto radius = [width, usePressure](const Point& p) {
        return 0.5 * (usePressure && p.z != Point::NO_PRESSURE ? p.z : width);
    };
    if (points.size() == 1) {
        return detail::intersectsDot(box, points.front(), radius(points.front()));
    }

    // Interior joins are round. Each pressure sample gives the width of the following segment.
    for (std::size_t i = 1; i < points.size(); ++i) {
        const auto& p = points[i - 1];
        if (detail::intersectsSegment(box, p, points[i], radius(p), i == 1 ? cap : ROUND,
                                      i + 1 == points.size() ? cap : ROUND)) {
            return true;
        }
    }
    if (!filled || points.size() < 3) {
        return false;
    }

    // A fill implicitly closes the path. If no boundary crosses the box, one corner
    // suffices to detect a box entirely inside the fill using Cairo's nonzero winding rule.
    if (detail::intersectsSegment(box, points.back(), points.front(), 0, BUTT, BUTT)) {
        return true;
    }
    int winding = 0;
    const Point* p = &points.back();
    for (const auto& q: points) {
        if ((p->y > box.minY) != (q.y > box.minY)) {
            const double x = p->x + (q.x - p->x) * (box.minY - p->y) / (q.y - p->y);
            if (x > box.minX) {
                winding += q.y > p->y ? 1 : -1;
            }
        }
        p = &q;
    }
    return winding != 0;
}
}  // namespace xoj::selection
