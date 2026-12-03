#ifndef GR4_PRESENT_GEOMETRY_HPP
#define GR4_PRESENT_GEOMETRY_HPP

#include <cmath>
#include <cstddef>
#include <expected>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace gr::present {

inline constexpr float kTurnRadians = 2.0f * std::numbers::pi_v<float>;

struct Point {
    float x = 0.0f;
    float y = 0.0f;

    bool operator==(const Point&) const = default;
};

/// a 2-D affine transform as SVG and plutovg write it: x' = a x + c y + e, y' = b x + d y + f
struct Affine {
    float a = 1.0f;
    float b = 0.0f;
    float c = 0.0f;
    float d = 1.0f;
    float e = 0.0f;
    float f = 0.0f;

    bool operator==(const Affine&) const = default;
};

[[nodiscard]] constexpr Point lerp(Point a, Point b, float t) noexcept { return {std::lerp(a.x, b.x, t), std::lerp(a.y, b.y, t)}; }

[[nodiscard]] inline float distance(Point a, Point b) noexcept { return std::hypot(b.x - a.x, b.y - a.y); }

[[nodiscard]] constexpr Point mapped(const Affine& m, Point p) noexcept { return Point{.x = m.a * p.x + m.c * p.y + m.e, .y = m.b * p.x + m.d * p.y + m.f}; }

[[nodiscard]] constexpr Affine translation(float x, float y) noexcept { return Affine{.a = 1.0f, .b = 0.0f, .c = 0.0f, .d = 1.0f, .e = x, .f = y}; }

[[nodiscard]] constexpr Affine scalingAbout(float x, float y, Point about) noexcept { return Affine{.a = x, .b = 0.0f, .c = 0.0f, .d = y, .e = about.x * (1.0f - x), .f = about.y * (1.0f - y)}; }

[[nodiscard]] inline Affine turnAbout(float radians, Point about) noexcept {
    const float cosine = std::cos(radians);
    const float sine   = std::sin(radians);
    return Affine{.a = cosine, .b = sine, .c = -sine, .d = cosine, .e = about.x - (cosine * about.x - sine * about.y), .f = about.y - (sine * about.x + cosine * about.y)};
}

/// within half a turn either way
[[nodiscard]] inline float shorterTurn(float fromRadians, float toRadians) noexcept { return std::remainder(toRadians - fromRadians, kTurnRadians); }

/// an affine transform as the parts a tween moves one by one: translate · rotate · skew-x · scale, so a rotation stays a
/// rotation and a mirror flips one axis through zero instead of turning; a mirror carries a negative scale
struct AffineParts {
    float translateX      = 0.0f;
    float translateY      = 0.0f;
    float rotationRadians = 0.0f;
    float skewXTangent    = 0.0f;
    float scaleX          = 1.0f;
    float scaleY          = 1.0f;
};

[[nodiscard]] AffineParts decompose(const Affine& matrix) noexcept;
[[nodiscard]] Affine      compose(const AffineParts& parts) noexcept;

/// by parts, the rotation the shorter way round; between a mirrored end and one that is not, one axis scales through
/// zero, whichever leaves the shorter turn
[[nodiscard]] Affine interpolate(const Affine& from, const Affine& to, float t) noexcept;

/// turning about the point the move from `from` to `to` leaves in place (Chasles), so a needle turned about its hub stays
/// on its hub and a scaling keeps its centre; a move without a single fixed point (a shift, a one-axis scaling, a pure
/// mirror) or from a singular `from` goes by parts
[[nodiscard]] Affine interpolateAboutFixedPoint(const Affine& from, const Affine& to, float t) noexcept;

/// `outer` applied after `inner`, as SVG nests transforms
[[nodiscard]] Affine composed(const Affine& outer, const Affine& inner) noexcept;

/// the transform that undoes `matrix`; `matrix` must not be singular
[[nodiscard]] Affine inverseOf(const Affine& matrix) noexcept;

/// one sub-path of an outline as cubic Bézier segments: the start point, then three points (two controls and the end)
/// per segment, as plutovg and SVG write them; a straight line is a cubic with its controls on it
struct CubicPath {
    std::vector<Point> points;
    bool               closed = true;
};

/// points evenly spaced along a sub-path's length; a closed ring does not repeat its first point
struct Ring {
    std::vector<Point> points;
    bool               closed = true;
};

enum class MorphMode {
    linear,
    rotational // each point turns about its outline's centre and changes its distance from it (GSAP: `type: "rotational"`)
};

/// the spacing the outlines are resampled at, in the drawing's units, and the most points one sub-path gets
inline constexpr float       kMorphSpacing    = 4.0f;
inline constexpr std::size_t kMorphMostPoints = 512UZ;

struct MorphOptions {
    std::optional<std::size_t> startIndex = {}; // `start=`: the target's point the source's first travels to, in the largest closed pair; elsewhere, or empty, least travel (GSAP: `shapeIndex`)
    MorphMode                  mode       = MorphMode::linear;
    float                      spacing    = kMorphSpacing;
};

enum class PathMorphError { empty, zeroLength, openAgainstClosed };

[[nodiscard]] constexpr std::string_view message(PathMorphError error) noexcept {
    switch (error) {
    case PathMorphError::empty: return "an outline without a segment";
    case PathMorphError::zeroLength: return "an outline of zero length";
    case PathMorphError::openAgainstClosed: return "an open outline cannot become a closed one";
    }
    return "unknown path morph error";
}

/// two outlines brought to the same shape of data: sub-paths paired, each pair resampled to one point count, wound alike
/// and started where the travel is least; `from[i]` becomes `to[i]`, point by point
/// inspired by flubber's normalisation (N. Veltman, `veltman/flubber`), written from its feature description
struct MorphPlan {
    std::vector<Ring> from;
    std::vector<Ring> to;
    MorphMode         mode = MorphMode::linear;
};

/// closed sub-paths pair by area and open ones by length, largest with largest; one without a partner grows from, or
/// shrinks to, its own centroid; outlines that share no kind (all open against all closed) are refused
[[nodiscard]] std::expected<MorphPlan, PathMorphError> planMorph(std::span<const CubicPath> from, std::span<const CubicPath> to, const MorphOptions& options = {});

/// `t` 0 to 1; exactly `plan.from` and `plan.to` at the ends
[[nodiscard]] std::vector<Ring> morphAt(const MorphPlan& plan, float t);

/// SVG path data, `M x y L … Z`
[[nodiscard]] std::string pathDataOf(std::span<const Ring> rings);

/// SVG path data, `M x y C … Z`
[[nodiscard]] std::string pathDataOf(std::span<const CubicPath> outline);

/// its curves flattened finely enough for resampling
[[nodiscard]] float lengthOf(const CubicPath& path);

/// `count` points from the sub-path's first; a path without a segment gives its start point `count` times
[[nodiscard]] Ring resampled(const CubicPath& path, std::size_t count);

/// signed area by the shoelace formula, positive for a ring wound clockwise in SVG's y-down coordinates
[[nodiscard]] float signedAreaOf(std::span<const Point> ring) noexcept;

/// the index `to` is rotated by so that `from[i]` travels to `to[(i + k) % n]` with the least summed squared distance
[[nodiscard]] std::size_t leastTravelStart(std::span<const Point> from, std::span<const Point> to) noexcept;

} // namespace gr::present

#endif // GR4_PRESENT_GEOMETRY_HPP
