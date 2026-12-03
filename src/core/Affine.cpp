#include <gr4-present/Affine.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <functional>
#include <limits>
#include <numbers>
#include <ranges>

namespace gr::present {

namespace {

constexpr float kSingularTolerance = 1e-6f; // relative to the matrix's largest entry squared

[[nodiscard]] float determinantOf(const Affine& m) noexcept { return m.a * m.d - m.b * m.c; }

} // namespace

AffineParts decompose(const Affine& matrix) noexcept {
    // M = translate · rotate(r) · skewX(k) · scale(sx, sy): the first column is sx (cos r, sin r); the second, turned
    // back by r, is sy (k, 1)
    const float scaleX = std::hypot(matrix.a, matrix.b);
    const float angle  = std::atan2(matrix.b, matrix.a);
    const float cosine = std::cos(angle);
    const float sine   = std::sin(angle);
    const float scaleY = -matrix.c * sine + matrix.d * cosine;
    const float shear  = matrix.c * cosine + matrix.d * sine;
    return AffineParts{.translateX = matrix.e, .translateY = matrix.f, .rotationRadians = angle, .skewXTangent = scaleY != 0.0f ? shear / scaleY : 0.0f, .scaleX = scaleX, .scaleY = scaleY};
}

Affine compose(const AffineParts& parts) noexcept {
    const float cosine = std::cos(parts.rotationRadians);
    const float sine   = std::sin(parts.rotationRadians);
    return Affine{.a = cosine * parts.scaleX, .b = sine * parts.scaleX, .c = parts.scaleY * (parts.skewXTangent * cosine - sine), .d = parts.scaleY * (parts.skewXTangent * sine + cosine), .e = parts.translateX, .f = parts.translateY};
}

Affine interpolate(const Affine& from, const Affine& to, float t) noexcept {
    const AffineParts here     = decompose(from);
    AffineParts       there    = decompose(to);
    const auto        turnOf   = [&here](const AffineParts& parts) { return shorterTurn(here.rotationRadians, parts.rotationRadians); };
    const bool        mirrored = (determinantOf(from) < 0.0f) != (determinantOf(to) < 0.0f);
    if (mirrored) {
        // the same matrix written with the other axis flipped: rotate by half a turn more, both scales negated
        const AffineParts other{.translateX = there.translateX, .translateY = there.translateY, .rotationRadians = there.rotationRadians + std::numbers::pi_v<float>, .skewXTangent = there.skewXTangent, .scaleX = -there.scaleX, .scaleY = -there.scaleY};
        if (std::abs(turnOf(other)) < std::abs(turnOf(there))) {
            there = other;
        }
    }
    return compose(AffineParts{
        .translateX      = std::lerp(here.translateX, there.translateX, t),
        .translateY      = std::lerp(here.translateY, there.translateY, t),
        .rotationRadians = here.rotationRadians + turnOf(there) * t,
        .skewXTangent    = std::lerp(here.skewXTangent, there.skewXTangent, t),
        .scaleX          = std::lerp(here.scaleX, there.scaleX, t),
        .scaleY          = std::lerp(here.scaleY, there.scaleY, t),
    });
}

Affine composed(const Affine& outer, const Affine& inner) noexcept {
    return Affine{
        .a = outer.a * inner.a + outer.c * inner.b,
        .b = outer.b * inner.a + outer.d * inner.b,
        .c = outer.a * inner.c + outer.c * inner.d,
        .d = outer.b * inner.c + outer.d * inner.d,
        .e = outer.a * inner.e + outer.c * inner.f + outer.e,
        .f = outer.b * inner.e + outer.d * inner.f + outer.f,
    };
}

Affine inverseOf(const Affine& matrix) noexcept {
    const float determinant = determinantOf(matrix);
    const float a           = matrix.d / determinant;
    const float b           = -matrix.b / determinant;
    const float c           = -matrix.c / determinant;
    const float d           = matrix.a / determinant;
    return Affine{.a = a, .b = b, .c = c, .d = d, .e = -(a * matrix.e + c * matrix.f), .f = -(b * matrix.e + d * matrix.f)};
}

Affine interpolateAboutFixedPoint(const Affine& from, const Affine& to, float t) noexcept {
    const float fromScale = std::max({std::abs(from.a), std::abs(from.b), std::abs(from.c), std::abs(from.d)});
    if (std::abs(determinantOf(from)) <= kSingularTolerance * fromScale * fromScale) [[unlikely]] {
        return interpolate(from, to, t); // a singular `from` has no inverse to measure the move by
    }
    // the move from `from` to `to`, x -> A x + s; its fixed point solves (I - A) p = s
    const Affine    relative    = composed(to, inverseOf(from));
    const float     oneMinusA   = 1.0f - relative.a;
    const float     oneMinusD   = 1.0f - relative.d;
    const float     determinant = oneMinusA * oneMinusD - relative.b * relative.c;
    const float     scale       = std::max({std::abs(relative.a), std::abs(relative.b), std::abs(relative.c), std::abs(relative.d), 1.0f});
    constexpr float kShiftOnly  = 1e-4f; // I - A nearly singular: no single fixed point, and by parts is exact there
    if (std::abs(determinant) < kShiftOnly * scale * scale) {
        return interpolate(from, to, t);
    }
    const float  pivotX = (oneMinusD * relative.e + relative.c * relative.f) / determinant;
    const float  pivotY = (relative.b * relative.e + oneMinusA * relative.f) / determinant;
    const Affine turned = interpolate(Affine{}, Affine{.a = relative.a, .b = relative.b, .c = relative.c, .d = relative.d, .e = 0.0f, .f = 0.0f}, t);
    const Affine aboutPivot{.a = turned.a, .b = turned.b, .c = turned.c, .d = turned.d, .e = pivotX - (turned.a * pivotX + turned.c * pivotY), .f = pivotY - (turned.b * pivotX + turned.d * pivotY)};
    return composed(aboutPivot, from);
}

namespace {

constexpr int kFlatteningStepsPerCubic = 32; // under 0.1 % length error for a quarter circle

[[nodiscard]] float squaredDistance(Point a, Point b) noexcept {
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    return dx * dx + dy * dy;
}

[[nodiscard]] Point cubicAt(Point p0, Point p1, Point p2, Point p3, float t) noexcept {
    const float u = 1.0f - t;
    const float a = u * u * u;
    const float b = 3.0f * u * u * t;
    const float c = 3.0f * u * t * t;
    const float d = t * t * t;
    return {a * p0.x + b * p1.x + c * p2.x + d * p3.x, a * p0.y + b * p1.y + c * p2.y + d * p3.y};
}

[[nodiscard]] std::vector<Point> flattened(const CubicPath& path) {
    std::vector<Point> line;
    if (path.points.empty()) {
        return line;
    }
    line.push_back(path.points.front());
    for (std::size_t at = 1UZ; at + 2UZ < path.points.size(); at += 3UZ) {
        const Point start = path.points[at - 1UZ];
        for (int step = 1; step <= kFlatteningStepsPerCubic; ++step) {
            line.push_back(cubicAt(start, path.points[at], path.points[at + 1UZ], path.points[at + 2UZ], static_cast<float>(step) / static_cast<float>(kFlatteningStepsPerCubic)));
        }
    }
    if (path.closed && line.back() != line.front()) {
        line.push_back(line.front());
    }
    return line;
}

[[nodiscard]] Point centroidOf(std::span<const Point> points) noexcept {
    const Point sum = std::ranges::fold_left(points, Point{}, [](Point total, Point point) { return Point{total.x + point.x, total.y + point.y}; });
    const float n   = static_cast<float>(std::max<std::size_t>(points.size(), 1UZ));
    return {sum.x / n, sum.y / n};
}

struct Measured {
    const CubicPath* path        = nullptr;
    float            length      = 0.0f;
    float            pairingSize = 0.0f; // the area a closed one encloses, else its length
};

[[nodiscard]] std::expected<std::vector<Measured>, PathMorphError> measured(std::span<const CubicPath> outline) {
    if (outline.empty()) [[unlikely]] {
        return std::unexpected(PathMorphError::empty);
    }
    std::vector<Measured> pieces;
    for (const CubicPath& path : outline) {
        if (path.points.size() < 4UZ) [[unlikely]] {
            return std::unexpected(path.points.empty() ? PathMorphError::empty : PathMorphError::zeroLength);
        }
        const float length = lengthOf(path);
        if (!(length > 0.0f)) [[unlikely]] {
            return std::unexpected(PathMorphError::zeroLength);
        }
        pieces.push_back({.path = &path, .length = length, .pairingSize = path.closed ? std::abs(signedAreaOf(flattened(path))) : length});
    }
    std::ranges::stable_sort(pieces, std::ranges::greater{}, &Measured::pairingSize);
    return pieces;
}

[[nodiscard]] std::size_t pointCountFor(float longerLength, float spacing, bool closed) {
    const float wanted = std::ceil(longerLength / std::max(spacing, 1e-3f));
    if (!(wanted < static_cast<float>(kMorphMostPoints))) [[unlikely]] {
        return kMorphMostPoints;
    }
    return std::clamp(static_cast<std::size_t>(std::max(wanted, 0.0f)) + (closed ? 0UZ : 1UZ), closed ? 3UZ : 2UZ, kMorphMostPoints);
}

} // namespace

float lengthOf(const CubicPath& path) { return std::ranges::fold_left(flattened(path) | std::views::pairwise_transform(distance), 0.0f, std::plus{}); }

Ring resampled(const CubicPath& path, std::size_t count) {
    const std::vector<Point> line = flattened(path);
    if (count == 0UZ || line.size() < 2UZ) [[unlikely]] {
        return Ring{.points = std::vector<Point>(count, line.empty() ? Point{} : line.front()), .closed = path.closed};
    }
    std::vector<float> along(line.size(), 0.0f);
    for (std::size_t at = 1UZ; at < line.size(); ++at) {
        along[at] = along[at - 1UZ] + distance(line[at - 1UZ], line[at]);
    }
    const float total = along.back();
    const float step  = total / static_cast<float>(path.closed ? count : std::max<std::size_t>(count - 1UZ, 1UZ));
    Ring        ring{.points = {}, .closed = path.closed};
    ring.points.reserve(count);
    std::size_t segment = 1UZ;
    for (std::size_t index = 0UZ; index < count; ++index) {
        const float wanted = std::min(step * static_cast<float>(index), total);
        while (segment + 1UZ < line.size() && along[segment] < wanted) {
            ++segment;
        }
        const float span = along[segment] - along[segment - 1UZ];
        const float t    = span > 0.0f ? (wanted - along[segment - 1UZ]) / span : 0.0f;
        ring.points.push_back(lerp(line[segment - 1UZ], line[segment], t));
    }
    if (!path.closed) {
        ring.points.back() = line.back(); // the end exactly, not where the sums of lengths put it
    }
    return ring;
}

float signedAreaOf(std::span<const Point> ring) noexcept {
    float twice = 0.0f;
    for (std::size_t at = 0UZ; at < ring.size(); ++at) {
        const Point a = ring[at];
        const Point b = ring[(at + 1UZ) % ring.size()];
        twice += a.x * b.y - b.x * a.y;
    }
    return 0.5f * twice;
}

std::size_t leastTravelStart(std::span<const Point> from, std::span<const Point> to) noexcept {
    const std::size_t n          = std::min(from.size(), to.size());
    std::size_t       best       = 0UZ;
    float             leastTotal = std::numeric_limits<float>::infinity();
    for (std::size_t offset = 0UZ; offset < n; ++offset) {
        float total = 0.0f;
        for (std::size_t index = 0UZ; index < n && total < leastTotal; ++index) {
            total += squaredDistance(from[index], to[(index + offset) % n]);
        }
        if (total < leastTotal) {
            leastTotal = total;
            best       = offset;
        }
    }
    return best;
}

std::expected<MorphPlan, PathMorphError> planMorph(std::span<const CubicPath> from, std::span<const CubicPath> to, const MorphOptions& options) {
    const auto sources = measured(from);
    const auto targets = measured(to);
    if (!sources || !targets) [[unlikely]] {
        return std::unexpected(!sources ? sources.error() : targets.error());
    }
    const auto ofKind  = [](const std::vector<Measured>& pieces, bool closed) { return pieces | std::views::filter([closed](const Measured& piece) { return piece.path->closed == closed; }) | std::ranges::to<std::vector<Measured>>(); };
    const auto hasKind = [](const std::vector<Measured>& pieces, bool closed) { return std::ranges::contains(pieces, closed, [](const Measured& piece) { return piece.path->closed; }); };
    if (!std::ranges::any_of(std::array{true, false}, [&](bool closed) { return hasKind(*sources, closed) && hasKind(*targets, closed); })) [[unlikely]] {
        return std::unexpected(PathMorphError::openAgainstClosed);
    }
    // each kind pairs apart: sorted together, a long line could outrank a small square on one side and not on the other
    MorphPlan plan{.from = {}, .to = {}, .mode = options.mode};
    for (const bool closed : {true, false}) {
        const std::vector<Measured> sourcesOfKind = ofKind(*sources, closed);
        const std::vector<Measured> targetsOfKind = ofKind(*targets, closed);
        const std::size_t           pairs         = std::max(sourcesOfKind.size(), targetsOfKind.size());
        for (std::size_t index = 0UZ; index < pairs; ++index) {
            const Measured*   source = index < sourcesOfKind.size() ? &sourcesOfKind[index] : nullptr;
            const Measured*   target = index < targetsOfKind.size() ? &targetsOfKind[index] : nullptr;
            const float       longer = std::max(source != nullptr ? source->length : 0.0f, target != nullptr ? target->length : 0.0f);
            const std::size_t count  = pointCountFor(longer, options.spacing, closed);
            if (source == nullptr || target == nullptr) {
                Ring alone = resampled(*(source != nullptr ? source : target)->path, count);
                Ring partner{.points = std::vector<Point>(count, centroidOf(alone.points)), .closed = closed};
                if (source == nullptr) {
                    std::swap(alone, partner);
                }
                plan.from.push_back(std::move(alone));
                plan.to.push_back(std::move(partner));
                continue;
            }
            Ring here  = resampled(*source->path, count);
            Ring there = resampled(*target->path, count);
            if (closed) {
                if ((signedAreaOf(here.points) < 0.0f) != (signedAreaOf(there.points) < 0.0f)) {
                    std::ranges::reverse(there.points | std::views::drop(1UZ)); // wound the other way, from the same start
                }
                const bool        hinted = index == 0UZ && options.startIndex.has_value();
                const std::size_t start  = hinted ? *options.startIndex % count : leastTravelStart(here.points, there.points);
                std::ranges::rotate(there.points, there.points.begin() + static_cast<std::ptrdiff_t>(start));
            } else {
                const auto travel = [&here](auto&& points) { return std::ranges::fold_left(std::views::zip_transform(squaredDistance, here.points, points), 0.0f, std::plus{}); };
                if (travel(there.points | std::views::reverse) < travel(there.points)) {
                    std::ranges::reverse(there.points);
                }
            }
            plan.from.push_back(std::move(here));
            plan.to.push_back(std::move(there));
        }
    }
    return plan;
}

std::vector<Ring> morphAt(const MorphPlan& plan, float t) {
    if (t <= 0.0f) {
        return plan.from;
    }
    if (t >= 1.0f) {
        return plan.to;
    }
    const auto between = [&plan, t](const Ring& from, const Ring& to) {
        if (plan.mode == MorphMode::linear || from.points.empty()) {
            return Ring{.points = std::views::zip_transform([t](Point here, Point there) { return lerp(here, there, t); }, from.points, to.points) | std::ranges::to<std::vector>(), .closed = from.closed};
        }
        const Point centreFrom = centroidOf(from.points);
        const Point centreTo   = centroidOf(to.points);
        const Point centre     = lerp(centreFrom, centreTo, t);
        const auto  angleOf    = [](Point point, Point about) { return std::atan2(point.y - about.y, point.x - about.x); };
        // one turn for the whole ring, each point unwrapped against it: points half a turn apart would otherwise round to
        // opposite ways and tear the ring
        const float ringTurn = shorterTurn(angleOf(from.points.front(), centreFrom), angleOf(to.points.front(), centreTo));
        const auto  turned   = [&](Point here, Point there) {
            const float fromAngle = angleOf(here, centreFrom);
            const float turn      = ringTurn + std::remainder(angleOf(there, centreTo) - fromAngle - ringTurn, kTurnRadians);
            const float radius    = std::lerp(distance(centreFrom, here), distance(centreTo, there), t);
            return Point{centre.x + radius * std::cos(fromAngle + turn * t), centre.y + radius * std::sin(fromAngle + turn * t)};
        };
        return Ring{.points = std::views::zip_transform(turned, from.points, to.points) | std::ranges::to<std::vector>(), .closed = from.closed};
    };
    return std::views::zip_transform(between, plan.from, plan.to) | std::ranges::to<std::vector>();
}

std::string pathDataOf(std::span<const Ring> rings) {
    constexpr std::size_t kCharactersPerPoint = 16UZ; // a guess: the output is the same however it is off
    std::string           data;
    data.reserve(std::ranges::fold_left(rings, 0UZ, [](std::size_t sum, const Ring& ring) { return sum + ring.points.size(); }) * kCharactersPerPoint);
    for (const Ring& ring : rings) {
        for (std::size_t at = 0UZ; at < ring.points.size(); ++at) {
            std::format_to(std::back_inserter(data), "{}{} {}", at == 0UZ ? (data.empty() ? "M" : " M") : " L", ring.points[at].x, ring.points[at].y);
        }
        if (ring.closed && !ring.points.empty()) {
            data += " Z";
        }
    }
    return data;
}

std::string pathDataOf(std::span<const CubicPath> outline) {
    // a cubic with its controls at the thirds of its chord is the straight line it came from: written as one, a stroke
    // joins it to its neighbours as the shape it was converted from did
    const auto straight = [](Point p0, Point p1, Point p2, Point p3) {
        const auto near = [scale = 1e-4f * (1.0f + distance(p0, p3))](Point a, Point b) { return distance(a, b) <= scale; };
        return near(p1, lerp(p0, p3, 1.0f / 3.0f)) && near(p2, lerp(p0, p3, 2.0f / 3.0f));
    };
    std::string data;
    for (const CubicPath& path : outline) {
        if (path.points.empty()) {
            continue;
        }
        std::format_to(std::back_inserter(data), "{}M{} {}", data.empty() ? "" : " ", path.points[0].x, path.points[0].y);
        for (std::size_t at = 1UZ; at + 2UZ < path.points.size(); at += 3UZ) {
            const Point p1 = path.points[at];
            const Point p2 = path.points[at + 1UZ];
            const Point p3 = path.points[at + 2UZ];
            if (straight(path.points[at - 1UZ], p1, p2, p3)) {
                std::format_to(std::back_inserter(data), " L{} {}", p3.x, p3.y);
            } else {
                std::format_to(std::back_inserter(data), " C{} {} {} {} {} {}", p1.x, p1.y, p2.x, p2.y, p3.x, p3.y);
            }
        }
        if (path.closed) {
            data += " Z";
        }
    }
    return data;
}

} // namespace gr::present
