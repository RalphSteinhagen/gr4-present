#include <gr4-present/Affine.hpp>

#include <boost/ut.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <ranges>

using namespace boost::ut;
using namespace gr::present;

namespace {

constexpr float kPi            = std::numbers::pi_v<float>;
constexpr float kCircleControl = 0.5522847498f; // a quarter circle's cubic control distance, 4/3 (sqrt 2 - 1)

[[nodiscard]] CubicPath polygon(std::initializer_list<Point> corners, bool closed = true) {
    CubicPath                path{.points = {*corners.begin()}, .closed = closed};
    const std::vector<Point> all(corners);
    const std::size_t        edges = closed ? all.size() : all.size() - 1UZ;
    for (std::size_t at = 0UZ; at < edges; ++at) {
        const Point a = all[at];
        const Point b = all[(at + 1UZ) % all.size()];
        path.points.insert(path.points.end(), {Point{a.x + (b.x - a.x) / 3.0f, a.y + (b.y - a.y) / 3.0f}, Point{a.x + 2.0f * (b.x - a.x) / 3.0f, a.y + 2.0f * (b.y - a.y) / 3.0f}, b});
    }
    return path;
}

[[nodiscard]] CubicPath square(float x, float y, float side) { return polygon({{x, y}, {x + side, y}, {x + side, y + side}, {x, y + side}}); } // clockwise on screen

[[nodiscard]] CubicPath circle(float cx, float cy, float r, bool clockwise = true) {
    const float k    = kCircleControl * r;
    const float turn = clockwise ? 1.0f : -1.0f;
    CubicPath   path{.points = {{cx + r, cy}}, .closed = true};
    for (int quarter = 0; quarter < 4; ++quarter) {
        const float a0 = turn * static_cast<float>(quarter) * kPi / 2.0f;
        const float a1 = turn * static_cast<float>(quarter + 1) * kPi / 2.0f;
        const Point p0{cx + r * std::cos(a0), cy + r * std::sin(a0)};
        const Point p3{cx + r * std::cos(a1), cy + r * std::sin(a1)};
        path.points.insert(path.points.end(), {Point{p0.x - turn * k * std::sin(a0), p0.y + turn * k * std::cos(a0)}, Point{p3.x + turn * k * std::sin(a1), p3.y - turn * k * std::cos(a1)}, p3});
    }
    return path;
}

[[nodiscard]] float travelOf(std::span<const Point> from, std::span<const Point> to, std::size_t offset) {
    float total = 0.0f;
    for (std::size_t at = 0UZ; at < from.size(); ++at) {
        const Point b = to[(at + offset) % to.size()];
        total += (b.x - from[at].x) * (b.x - from[at].x) + (b.y - from[at].y) * (b.y - from[at].y);
    }
    return total;
}

[[nodiscard]] float distanceToSquareEdge(Point p, float x, float y, float side) {
    const float dx               = std::min(std::abs(p.x - x), std::abs(p.x - (x + side)));
    const float dy               = std::min(std::abs(p.y - y), std::abs(p.y - (y + side)));
    const bool  onVerticalSpan   = p.y >= y - 1e-3f && p.y <= y + side + 1e-3f;
    const bool  onHorizontalSpan = p.x >= x - 1e-3f && p.x <= x + side + 1e-3f;
    return std::min(onVerticalSpan ? dx : 1e9f, onHorizontalSpan ? dy : 1e9f);
}

[[nodiscard]] MorphPlan planned(std::span<const CubicPath> from, std::span<const CubicPath> to, const MorphOptions& options = {}) {
    auto plan = planMorph(from, to, options);
    expect(fatal(plan.has_value()));
    return std::move(*plan);
}

[[nodiscard]] Affine rotated(float degrees) {
    const float r = degrees * kPi / 180.0f;
    return Affine{.a = std::cos(r), .b = std::sin(r), .c = -std::sin(r), .d = std::cos(r), .e = 0.0f, .f = 0.0f};
}

[[nodiscard]] bool near(const Affine& x, const Affine& y, float tolerance = 1e-5f) { return std::abs(x.a - y.a) < tolerance && std::abs(x.b - y.b) < tolerance && std::abs(x.c - y.c) < tolerance && std::abs(x.d - y.d) < tolerance && std::abs(x.e - y.e) < tolerance && std::abs(x.f - y.f) < tolerance; }

} // namespace

const suite<"Affine: transforms by their parts"> transforms = [] {
    "a transform decomposed and composed again is itself, mirrored and skewed ones too"_test = [] {
        for (const Affine matrix : {Affine{.a = 2.0f, .b = 0.5f, .c = -0.3f, .d = 1.5f, .e = 10.0f, .f = -4.0f}, Affine{.a = -1.0f, .b = 0.0f, .c = 0.0f, .d = 1.0f, .e = 3.0f, .f = 0.0f}, Affine{.a = 1.0f, .b = 0.0f, .c = 0.7f, .d = 1.0f, .e = 0.0f, .f = 0.0f}, rotated(170.0f)}) {
            expect(near(compose(decompose(matrix)), matrix)) << matrix.a << matrix.b << matrix.c << matrix.d;
        }
    };

    "the parts of a known transform: translate(10 20) rotate(30) skewX(45) scale(2 3)"_test = [] {
        const AffineParts parts{.translateX = 10.0f, .translateY = 20.0f, .rotationRadians = kPi / 6.0f, .skewXTangent = 1.0f, .scaleX = 2.0f, .scaleY = 3.0f};
        const AffineParts found = decompose(compose(parts));
        expect(approx(found.rotationRadians, kPi / 6.0f, 1e-5f) and approx(found.skewXTangent, 1.0f, 1e-5f) and approx(found.scaleX, 2.0f, 1e-5f) and approx(found.scaleY, 3.0f, 1e-5f) and approx(found.translateY, 20.0f, 1e-5f));
    };

    "a rotation of 170 degrees stays a rotation: half-way it is a rotation of 85, not a shrink"_test = [] {
        expect(near(interpolate(Affine{}, rotated(170.0f), 0.5f), rotated(85.0f)));
        expect(near(interpolate(Affine{}, rotated(-170.0f), 0.5f), rotated(-85.0f)));
    };

    "a rotation past half a turn goes the shorter way round"_test = [] { expect(near(interpolate(Affine{}, rotated(190.0f), 0.5f), rotated(-85.0f))); };

    "a mirror flips one axis through zero without turning"_test = [] {
        const Affine mirrorX{.a = -1.0f, .b = 0.0f, .c = 0.0f, .d = 1.0f, .e = 0.0f, .f = 0.0f};
        expect(near(interpolate(Affine{}, mirrorX, 0.5f), Affine{.a = 0.0f, .b = 0.0f, .c = 0.0f, .d = 1.0f, .e = 0.0f, .f = 0.0f})) << "x scaled to nothing half-way, y untouched";
        const Affine mirrorY{.a = 1.0f, .b = 0.0f, .c = 0.0f, .d = -1.0f, .e = 0.0f, .f = 0.0f};
        expect(near(interpolate(Affine{}, mirrorY, 0.5f), Affine{.a = 1.0f, .b = 0.0f, .c = 0.0f, .d = 0.0f, .e = 0.0f, .f = 0.0f}));
    };

    "the ends of an interpolation are its ends, and translation is linear"_test = [] {
        const Affine from{.a = 1.0f, .b = 0.0f, .c = 0.0f, .d = 1.0f, .e = 0.0f, .f = 0.0f};
        const Affine to{.a = 0.5f, .b = 0.2f, .c = -0.1f, .d = 2.0f, .e = 40.0f, .f = -8.0f};
        expect(near(interpolate(from, to, 0.0f), from));
        expect(near(interpolate(from, to, 1.0f), to));
        expect(approx(interpolate(from, to, 0.25f).e, 10.0f, 1e-5f) and approx(interpolate(from, to, 0.25f).f, -2.0f, 1e-5f));
    };
};

const suite<"Affine: a point turned, scaled and moved"> builders = [] {
    "a turn about a point, and a scaling about it, leave it in place"_test = [] {
        const Point hub{.x = 800.0f, .y = 450.0f};
        const Point turned = mapped(turnAbout(kTurnRadians / 4.0f, hub), hub);
        expect(approx(turned.x, hub.x, 1e-3f) and approx(turned.y, hub.y, 1e-3f));
        expect(mapped(scalingAbout(2.0f, 3.0f, hub), hub) == hub);
        const Point tip = mapped(turnAbout(kTurnRadians / 4.0f, hub), Point{.x = 900.0f, .y = 450.0f});
        expect(approx(tip.x, 800.0f, 1e-3f) and approx(tip.y, 550.0f, 1e-3f)) << "a quarter turn takes +x to +y, down the screen";
        expect(mapped(translation(5.0f, -2.0f), hub) == Point{.x = 805.0f, .y = 448.0f});
    };

    "the shorter turn is within half a turn either way"_test = [] {
        expect(approx(shorterTurn(0.0f, 0.75f * kTurnRadians), -0.25f * kTurnRadians, 1e-5f));
        expect(approx(shorterTurn(0.75f * kTurnRadians, 0.0f), 0.25f * kTurnRadians, 1e-5f));
    };
};

const suite<"Affine: transforms about the point a move leaves in place"> fixedPoints = [] {
    const auto about = [](float degrees, float x, float y) { // SVG's rotate(degrees x y)
        const Affine turn = rotated(degrees);
        return Affine{.a = turn.a, .b = turn.b, .c = turn.c, .d = turn.d, .e = x - (turn.a * x + turn.c * y), .f = y - (turn.b * x + turn.d * y)};
    };

    "from a singular transform the move goes by parts, finite"_test = [&] {
        const Affine singular{.a = 0.0f, .b = 0.0f, .c = 0.0f, .d = 0.0f, .e = 10.0f, .f = 20.0f};
        const Affine half = interpolateAboutFixedPoint(singular, Affine{}, 0.5f);
        expect(std::isfinite(half.a) and std::isfinite(half.d) and std::isfinite(half.e) and std::isfinite(half.f));
        expect(near(half, interpolate(singular, Affine{}, 0.5f), 1e-6f));
    };
    "a needle turned by 170 degrees about its hub is, half-way, turned by 85 about the same hub"_test = [&] { expect(near(interpolateAboutFixedPoint(Affine{}, about(170.0f, 800.0f, 450.0f), 0.5f), about(85.0f, 800.0f, 450.0f), 1e-3f)); };

    "the hub stays where it is all the way"_test = [&] {
        for (const float t : {0.1f, 0.4f, 0.9f}) {
            const Affine at = interpolateAboutFixedPoint(Affine{}, about(170.0f, 800.0f, 450.0f), t);
            expect(approx(at.a * 800.0f + at.c * 450.0f + at.e, 800.0f, 1e-2f) and approx(at.b * 800.0f + at.d * 450.0f + at.f, 450.0f, 1e-2f)) << "t =" << t;
        }
    };

    "a scaling keeps its centre; a pure shift, and a mirror, go by parts"_test = [&] {
        const Affine doubled{.a = 2.0f, .b = 0.0f, .c = 0.0f, .d = 2.0f, .e = -100.0f, .f = -50.0f}; // scale(2) about (100, 50)
        const Affine half = interpolateAboutFixedPoint(Affine{}, doubled, 0.5f);
        expect(approx(half.a, 1.5f, 1e-5f) and approx(half.a * 100.0f + half.e, 100.0f, 1e-3f) and approx(half.d * 50.0f + half.f, 50.0f, 1e-3f));
        const Affine shift{.a = 1.0f, .b = 0.0f, .c = 0.0f, .d = 1.0f, .e = 40.0f, .f = -8.0f};
        expect(near(interpolateAboutFixedPoint(Affine{}, shift, 0.25f), interpolate(Affine{}, shift, 0.25f)));
        const Affine mirror{.a = -1.0f, .b = 0.0f, .c = 0.0f, .d = 1.0f, .e = 2600.0f, .f = 0.0f};
        expect(near(interpolateAboutFixedPoint(Affine{}, mirror, 0.5f), interpolate(Affine{}, mirror, 0.5f)));
    };

    "the ends are the ends, from a start that is not the identity"_test = [&] {
        const Affine start = composed(about(20.0f, 10.0f, 10.0f), Affine{.a = 1.5f, .b = 0.0f, .c = 0.0f, .d = 1.5f, .e = 5.0f, .f = 0.0f});
        const Affine end   = composed(about(150.0f, 300.0f, 200.0f), start);
        expect(near(interpolateAboutFixedPoint(start, end, 0.0f), start, 1e-3f));
        expect(near(interpolateAboutFixedPoint(start, end, 1.0f), end, 1e-3f));
    };

    "composing with the inverse gives the identity"_test = [] {
        const Affine matrix{.a = 2.0f, .b = 0.5f, .c = -0.3f, .d = 1.5f, .e = 10.0f, .f = -4.0f};
        expect(near(composed(matrix, inverseOf(matrix)), Affine{}));
    };
};

const suite<"PathMorph: measuring and resampling"> measuring = [] {
    "a 100 by 100 square is 400 long"_test = [] { expect(approx(lengthOf(square(0.0f, 0.0f, 100.0f)), 400.0f, 1e-3f)); };

    "a circle of radius 50 drawn with four cubics is 2 pi 50 long and encloses pi 50 squared"_test = [] {
        const CubicPath round = circle(0.0f, 0.0f, 50.0f);
        expect(approx(lengthOf(round), 2.0f * kPi * 50.0f, 0.05f)) << "the cubic approximation is 0.03 % off a circle";
        const Ring fine = resampled(round, 512UZ);
        expect(approx(std::abs(signedAreaOf(fine.points)), kPi * 2500.0f, 0.001f * kPi * 2500.0f));
    };

    "a square resampled to 40 points has them 10 apart on its edges, starting at its first corner"_test = [] {
        const Ring ring = resampled(square(10.0f, 20.0f, 100.0f), 40UZ);
        expect(fatal(eq(ring.points.size(), 40UZ)));
        expect(ring.points.front() == Point{10.0f, 20.0f});
        for (std::size_t at = 0UZ; at < ring.points.size(); ++at) {
            const Point a = ring.points[at];
            const Point b = ring.points[(at + 1UZ) % ring.points.size()];
            expect(approx(std::hypot(b.x - a.x, b.y - a.y), 10.0f, 1e-2f)) << "between points" << at << "and the next";
            expect(lt(distanceToSquareEdge(a, 10.0f, 20.0f, 100.0f), 1e-3f)) << "point" << at;
        }
    };

    "an open path keeps both of its ends exactly"_test = [] {
        const Ring ring = resampled(polygon({{0.0f, 0.0f}, {30.0f, 0.0f}, {30.0f, 7.0f}}, false), 5UZ);
        expect(ring.points.front() == Point{0.0f, 0.0f});
        expect(ring.points.back() == Point{30.0f, 7.0f});
        expect(!ring.closed);
    };

    "the shoelace area of a clockwise square on screen is positive, of the same square reversed negative"_test = [] {
        const std::vector<Point> clockwise{{0.0f, 0.0f}, {2.0f, 0.0f}, {2.0f, 2.0f}, {0.0f, 2.0f}};
        expect(approx(signedAreaOf(clockwise), 4.0f, 1e-6f));
        const std::vector<Point> counter(clockwise.rbegin(), clockwise.rend());
        expect(approx(signedAreaOf(counter), -4.0f, 1e-6f));
    };
};

const suite<"PathMorph: the invariants of a morph"> invariants = [] {
    "at 0 and 1 the morph is exactly its resampled source and target, which lie on the two outlines"_test = [] {
        const std::vector<CubicPath> from{square(0.0f, 0.0f, 100.0f)};
        const std::vector<CubicPath> to{circle(300.0f, 50.0f, 50.0f)};
        const MorphPlan              plan = planned(from, to);
        expect(morphAt(plan, 0.0f)[0].points == plan.from[0].points);
        expect(morphAt(plan, 1.0f)[0].points == plan.to[0].points);
        for (const Point p : plan.from[0].points) {
            expect(lt(distanceToSquareEdge(p, 0.0f, 0.0f, 100.0f), 1e-3f));
        }
        for (const Point p : plan.to[0].points) {
            expect(approx(std::hypot(p.x - 300.0f, p.y - 50.0f), 50.0f, 0.02f));
        }
    };

    "a shape morphs to itself: every point stays where it is"_test = [] {
        const std::vector<CubicPath> shape{circle(0.0f, 0.0f, 40.0f), square(100.0f, 0.0f, 30.0f)};
        const MorphPlan              plan = planned(shape, shape);
        for (std::size_t index = 0UZ; index < plan.from.size(); ++index) {
            expect(eq(leastTravelStart(plan.from[index].points, plan.to[index].points), 0UZ));
            expect(lt(travelOf(plan.from[index].points, plan.to[index].points, 0UZ), 1e-6f)) << "ring" << index;
        }
    };

    "the chosen start makes the travel least among all rotations"_test = [] {
        const std::vector<CubicPath> from{square(0.0f, 0.0f, 100.0f)};
        const std::vector<CubicPath> to{circle(80.0f, 20.0f, 60.0f)};
        const MorphPlan              plan   = planned(from, to);
        const std::span<const Point> source = plan.from[0].points;
        const std::span<const Point> target = plan.to[0].points;
        const float                  chosen = travelOf(source, target, 0UZ);
        for (std::size_t offset = 1UZ; offset < target.size(); ++offset) {
            expect(le(chosen, travelOf(source, target, offset))) << "offset" << offset;
        }
    };

    "start= puts the source's first point on the target's point of that index"_test = [] {
        const std::vector<CubicPath> from{square(0.0f, 0.0f, 100.0f)};
        const std::vector<CubicPath> to{square(0.0f, 0.0f, 100.0f)};
        const MorphPlan              plan = planned(from, to, MorphOptions{.startIndex = 25UZ});
        expect(plan.to[0].points[0] == resampled(to[0], plan.to[0].points.size()).points[25]);
    };

    "a source wound one way and a target wound the other morph without turning inside out"_test = [] {
        const std::vector<CubicPath> from{circle(0.0f, 0.0f, 50.0f, true)};
        const std::vector<CubicPath> to{circle(0.0f, 0.0f, 50.0f, false)};
        const MorphPlan              plan = planned(from, to);
        expect((signedAreaOf(plan.from[0].points) > 0.0f) == (signedAreaOf(plan.to[0].points) > 0.0f));
        const std::vector<Ring> halfway = morphAt(plan, 0.5f);
        expect(approx(std::abs(signedAreaOf(halfway[0].points)), kPi * 2500.0f, 0.01f * kPi * 2500.0f)) << "the same circle stays a circle";
    };

    "a mirrored outline with start= keeps one winding: the hint picks the start after the target is turned round"_test = [] {
        const std::vector<CubicPath> from{circle(0.0f, 0.0f, 50.0f, true)};
        const std::vector<CubicPath> to{circle(0.0f, 0.0f, 50.0f, false)};
        const MorphPlan              plan = planned(from, to, MorphOptions{.startIndex = 7UZ});
        expect((signedAreaOf(plan.from[0].points) > 0.0f) == (signedAreaOf(plan.to[0].points) > 0.0f));
        expect(std::abs(signedAreaOf(morphAt(plan, 0.5f)[0].points)) > 0.5f * kPi * 2500.0f) << "turned, not folded through its centre";
    };

    "morphing is symmetric: from A to B at t is from B to A at 1 - t"_test = [] {
        const std::vector<CubicPath> a{square(0.0f, 0.0f, 100.0f)};
        const std::vector<CubicPath> b{circle(250.0f, 40.0f, 45.0f)};
        const auto                   forwards  = planMorph(a, b);
        const auto                   backwards = planMorph(b, a);
        expect(fatal(forwards.has_value() && backwards.has_value()));
        for (const float t : {0.25f, 0.5f, 0.8f}) {
            const std::vector<Point> there = morphAt(*forwards, t)[0].points;
            const std::vector<Point> back  = morphAt(*backwards, 1.0f - t)[0].points;
            expect(fatal(eq(there.size(), back.size())));
            for (const Point p : there) {
                const float nearest = std::ranges::min(back | std::views::transform([p](Point q) { return std::hypot(q.x - p.x, q.y - p.y); }));
                expect(lt(nearest, 1e-2f)) << "t =" << t;
            }
        }
    };

    "a sub-path without a partner grows from its own centroid"_test = [] {
        const std::vector<CubicPath> from{square(0.0f, 0.0f, 100.0f)};
        const std::vector<CubicPath> to{square(0.0f, 0.0f, 100.0f), square(200.0f, 0.0f, 20.0f)};
        const MorphPlan              plan = planned(from, to);
        expect(fatal(eq(plan.from.size(), 2UZ)));
        for (const Point p : plan.from[1].points) {
            expect(approx(p.x, 210.0f, 1e-3f) and approx(p.y, 10.0f, 1e-3f));
        }
        expect(lt(distanceToSquareEdge(plan.to[1].points[3], 200.0f, 0.0f, 20.0f), 1e-3f)) << "the larger pairs with the larger";
    };

    "rotational: a circle turned half round keeps its radius half-way, where a straight morph passes the centre"_test = [] {
        const std::vector<CubicPath> shape{circle(0.0f, 0.0f, 50.0f)};
        const std::size_t            count      = planMorph(shape, shape)->from[0].points.size();
        const std::size_t            half       = count / 2UZ;
        const auto                   straight   = planMorph(shape, shape, MorphOptions{.startIndex = half});
        const auto                   rotational = planMorph(shape, shape, MorphOptions{.startIndex = half, .mode = MorphMode::rotational});
        expect(fatal(straight.has_value() && rotational.has_value()));
        for (const Point p : morphAt(*rotational, 0.5f)[0].points) {
            expect(approx(std::hypot(p.x, p.y), 50.0f, 0.05f));
        }
        const float turned = kPi * static_cast<float>(half) / static_cast<float>(count); // half the angle between paired points
        for (const Point p : morphAt(*straight, 0.5f)[0].points) {
            expect(approx(std::hypot(p.x, p.y), 50.0f * std::abs(std::cos(turned)), 0.05f)) << "a chord's midpoint";
        }
    };
    "rotational: a ring of an even point count turned half round turns as one, its area kept half-way"_test = [] {
        const std::vector<CubicPath> shape{circle(0.0f, 0.0f, 50.0f)};
        float                        spacing = 3.0f;
        while (planMorph(shape, shape, MorphOptions{.spacing = spacing})->from[0].points.size() % 2UZ != 0UZ) {
            spacing += 0.1f;
        }
        const std::size_t count      = planMorph(shape, shape, MorphOptions{.spacing = spacing})->from[0].points.size();
        const auto        rotational = planMorph(shape, shape, MorphOptions{.startIndex = count / 2UZ, .mode = MorphMode::rotational, .spacing = spacing});
        expect(fatal(rotational.has_value()));
        const float whole = std::abs(signedAreaOf(rotational->from[0].points));
        expect(approx(std::abs(signedAreaOf(morphAt(*rotational, 0.5f)[0].points)), whole, 0.01f * whole)) << count << "points: points half a turn apart all turn the same way";
    };
};

const suite<"PathMorph: input that cannot morph"> degenerate = [] {
    "an outline without a sub-path is refused"_test = [] {
        const std::vector<CubicPath> none;
        const std::vector<CubicPath> some{square(0.0f, 0.0f, 10.0f)};
        expect(planMorph(none, some).error() == PathMorphError::empty);
        expect(planMorph(some, none).error() == PathMorphError::empty);
    };

    "a single point, and a segment of zero length, are refused"_test = [] {
        const std::vector<CubicPath> some{square(0.0f, 0.0f, 10.0f)};
        const std::vector<CubicPath> point{CubicPath{.points = {{3.0f, 4.0f}}, .closed = true}};
        const std::vector<CubicPath> still{CubicPath{.points = {{3.0f, 4.0f}, {3.0f, 4.0f}, {3.0f, 4.0f}, {3.0f, 4.0f}}, .closed = false}};
        expect(planMorph(point, some).error() == PathMorphError::zeroLength);
        expect(planMorph(some, still).error() == PathMorphError::zeroLength);
    };

    "an open outline against a closed one is refused"_test = [] {
        const std::vector<CubicPath> open{polygon({{0.0f, 0.0f}, {10.0f, 0.0f}, {10.0f, 10.0f}}, false)};
        const std::vector<CubicPath> closed{square(0.0f, 0.0f, 10.0f)};
        expect(planMorph(open, closed).error() == PathMorphError::openAgainstClosed);
    };

    "a long open line beside a small square pairs line with line and square with square on both sides"_test = [] {
        const std::vector<CubicPath> from{square(0.0f, 0.0f, 20.0f), polygon({{0.0f, 100.0f}, {300.0f, 100.0f}}, false)};
        const std::vector<CubicPath> to{square(0.0f, 0.0f, 10.0f), polygon({{0.0f, 120.0f}, {300.0f, 120.0f}}, false)};
        const auto                   plan = planMorph(from, to);
        expect(fatal(plan.has_value())) << "a 300-long line outranks a 400-square by length, not by kind";
        expect(fatal(eq(plan->from.size(), 2UZ)));
        expect(plan->from[0].closed and plan->to[0].closed);
        expect(not plan->from[1].closed and not plan->to[1].closed);
    };

    "an open outline morphs into another, its ends paired so they travel least"_test = [] {
        const std::vector<CubicPath> from{polygon({{0.0f, 0.0f}, {100.0f, 0.0f}}, false)};
        const std::vector<CubicPath> to{polygon({{100.0f, 10.0f}, {0.0f, 10.0f}}, false)};
        const MorphPlan              plan = planned(from, to);
        expect(plan.to[0].points.front() == Point{0.0f, 10.0f}) << "reversed, so the left end stays left";
    };
};

const suite<"PathMorph: path data"> pathData = [] {
    "rings are written as SVG path data, closed ones with Z"_test = [] {
        const std::vector<Ring> rings{Ring{.points = {{0.0f, 0.0f}, {10.0f, 0.0f}, {0.0f, 10.5f}}, .closed = true}, Ring{.points = {{1.0f, 2.0f}, {3.0f, 4.0f}}, .closed = false}};
        expect(eq(pathDataOf(rings), std::string{"M0 0 L10 0 L0 10.5 Z M1 2 L3 4"}));
    };

    "cubic sub-paths are written as SVG path data, a curve as C and a straight segment as L"_test = [] {
        const std::vector<CubicPath> outline{CubicPath{.points = {{0.0f, 0.0f}, {1.0f, 0.0f}, {2.0f, 0.0f}, {3.0f, 0.0f}, {3.0f, 1.0f}, {4.0f, 2.0f}, {3.0f, 3.0f}}, .closed = true}, CubicPath{.points = {{5.0f, 5.0f}, {6.0f, 5.0f}, {7.0f, 5.0f}, {8.0f, 5.5f}}, .closed = false}};
        expect(eq(pathDataOf(outline), std::string{"M0 0 L3 0 C3 1 4 2 3 3 Z M5 5 C6 5 7 5 8 5.5"}));
    };
};

int main() { return boost::ut::cfg<>.run({.report_errors = true}) ? 1 : 0; }
