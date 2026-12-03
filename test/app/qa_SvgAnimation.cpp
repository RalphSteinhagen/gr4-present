#include <boost/ut.hpp>

#include "ScreenshotDiff.hpp"
#include "SvgAnimation.hpp"
#include "SvgImage.hpp"

#include <gr4-present/Markdown.hpp>

#include <lunasvg.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <limits>
#include <memory>
#include <numbers>
#include <print>
#include <span>
#include <string>
#include <vector>

using namespace boost::ut;
using namespace gr::present;

namespace {

using Fields = std::vector<std::pair<std::string, std::string>>;

constexpr int kWide = 240;
constexpr int kTall = 160;

// one fixture per way a split could go wrong; `#a` and `#b` are what animates
constexpr std::string_view kAncestorOpacity = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="120" height="80" viewBox="0 0 120 80">
  <rect x="0" y="0" width="120" height="80" fill="#204060"/>
  <g opacity="0.5"><rect id="a" x="10" y="10" width="60" height="40" fill="#ff0000"/><rect x="40" y="25" width="60" height="40" fill="#00ff00"/></g>
  <rect x="50" y="5" width="20" height="70" fill="#ffffff" fill-opacity="0.6"/>
</svg>)svg";

constexpr std::string_view kAncestorClip = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="120" height="80">
  <defs><clipPath id="round"><circle cx="60" cy="40" r="30"/></clipPath></defs>
  <g clip-path="url(#round)"><g><rect id="a" x="0" y="0" width="120" height="80" fill="#3366cc"/></g><rect x="50" y="0" width="70" height="40" fill="#ffcc00"/></g>
</svg>)svg";

constexpr std::string_view kMask = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="120" height="80">
  <defs><mask id="fade"><rect width="120" height="80" fill="#808080"/></mask></defs>
  <g style="mask:url(#fade)"><path id="a" d="M10 10 L110 10 L60 70 Z" fill="#aa00aa"/></g>
  <circle cx="60" cy="40" r="20" fill="#00aaaa"/>
</svg>)svg";

// no group effect anywhere: `#a` and `#b` split their group, and what lies between them must stay between them
constexpr std::string_view kOverlappingNeighbours = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="120" height="80" viewBox="-10 -10 240 160">
  <g fill="#ff8800" transform="translate(5 5) rotate(3)">
    <rect x="0" y="0" width="100" height="100" fill-opacity="0.7"/>
    <rect id="a" x="50" y="20" width="100" height="60" fill="#0000ff" fill-opacity="0.5"/>
    <circle cx="120" cy="60" r="50" fill-opacity="0.5"/>
    <rect id="b" x="90" y="40" width="100" height="80" fill="#00ff00" fill-opacity="0.5"/>
    <rect x="140" y="0" width="60" height="140" fill-opacity="0.5" style="fill:#ff00ff"/>
  </g>
</svg>)svg";

[[nodiscard]] std::unique_ptr<lunasvg::Document> loaded(std::string_view text) { return lunasvg::Document::loadFromData(text.data(), text.size()); }

[[nodiscard]] lunasvg::Matrix outerOf(const lunasvg::Document& document) { return outerFor(document, static_cast<std::uint32_t>(kWide), static_cast<std::uint32_t>(kTall)); }

[[nodiscard]] lunasvg::Bitmap cleared() {
    lunasvg::Bitmap bitmap(kWide, kTall);
    bitmap.clear(0x00000000);
    return bitmap;
}

[[nodiscard]] std::span<const std::uint8_t> pixelsOf(const lunasvg::Bitmap& bitmap) { return {bitmap.data(), static_cast<std::size_t>(bitmap.stride() * bitmap.height())}; }

/// the layers drawn one after another into one bitmap, as the split promises a full render does
[[nodiscard]] lunasvg::Bitmap drawnInOrder(const lunasvg::Document& document, const SvgLayers& layers) {
    lunasvg::Bitmap bitmap = cleared();
    for (std::size_t index = 0UZ; index < layers.runs.size(); ++index) {
        renderInto(bitmap, layers.runs[index], outerOf(document));
        if (index < layers.units.size()) {
            renderInto(bitmap, std::span{&layers.units[index], 1UZ}, outerOf(document));
        }
    }
    return bitmap;
}

constexpr std::uint8_t kSlideBackground = 0x80;

/// one straight-alpha RGBA picture laid over an opaque 8-bit frame as ImGui's OpenGL backend blends it
/// (`glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, …)`)
void blendOver(std::vector<std::uint8_t>& frame, lunasvg::Bitmap layer) {
    layer.convertToRGBA(); // as `rasteriseSvg` uploads it
    const std::span<const std::uint8_t> source = pixelsOf(layer);
    for (std::size_t at = 0UZ; at < frame.size(); at += 4UZ) {
        const float alpha = static_cast<float>(source[at + 3UZ]) / 255.0f;
        for (std::size_t channel = 0UZ; channel < 3UZ; ++channel) {
            frame[at + channel] = static_cast<std::uint8_t>(std::lround(static_cast<float>(source[at + channel]) * alpha + static_cast<float>(frame[at + channel]) * (1.0f - alpha)));
        }
    }
}

[[nodiscard]] std::vector<std::uint8_t> slideBackground() {
    std::vector<std::uint8_t> frame(static_cast<std::size_t>(kWide * kTall * 4), kSlideBackground);
    return frame;
}

/// each layer in a texture of its own, laid over the slide one after another
[[nodiscard]] std::vector<std::uint8_t> composited(const lunasvg::Document& document, const SvgLayers& layers) {
    std::vector<std::uint8_t> frame = slideBackground();
    for (std::size_t index = 0UZ; index < layers.runs.size(); ++index) {
        lunasvg::Bitmap run = cleared();
        renderInto(run, layers.runs[index], outerOf(document));
        blendOver(frame, std::move(run));
        if (index < layers.units.size()) {
            lunasvg::Bitmap unit = cleared();
            renderInto(unit, std::span{&layers.units[index], 1UZ}, outerOf(document));
            blendOver(frame, std::move(unit));
        }
    }
    return frame;
}

/// the full render as one texture over the slide
[[nodiscard]] std::vector<std::uint8_t> drawnWhole(const lunasvg::Document& document) {
    std::vector<std::uint8_t> frame = slideBackground();
    blendOver(frame, document.renderToBitmap(kWide, kTall));
    return frame;
}

/// how far `layers` blends into an 8-bit frame can drift from one: each rounds by at most half a step, the whole drawing's
/// one blend as well; premultiplied textures drift alike (measured), so this is the frame's precision, not the upload's
[[nodiscard]] constexpr int blendRoundingBound(std::size_t layers) noexcept { return static_cast<int>((layers + 2UZ) / 2UZ); }
static_assert(blendRoundingBound(1UZ) == 1 && blendRoundingBound(2UZ) == 2 && blendRoundingBound(5UZ) == 3, "n 8-bit blends drift at most half a step each, rounded up");

[[nodiscard]] int largestDifference(std::span<const std::uint8_t> a, std::span<const std::uint8_t> b) {
    int largest = 0;
    for (std::size_t at = 0UZ; at < std::min(a.size(), b.size()); ++at) {
        largest = std::max(largest, std::abs(static_cast<int>(a[at]) - static_cast<int>(b[at])));
    }
    return largest;
}

} // namespace

const suite<"SvgAnimation: a drawing split into static runs and animated units"> layering = [] {
    struct SplitCase {
        std::string_view              fixture;
        std::vector<std::string>      animated;
        std::size_t                   units;
        std::size_t                   runs;
        std::vector<std::string_view> promotedBy = {};  // the unit carries one of these attributes: the ancestor it was promoted to
        std::string_view              firstUnit  = {};  // the id the first unit is, in document order and not the order named
        std::size_t                   betweenRun = 0UZ; // the elements of the run between the two units
    };
    const std::vector<SplitCase> splits{
        {.fixture = kAncestorOpacity, .animated = {"a"}, .units = 1UZ, .runs = 2UZ, .promotedBy = {"opacity"}},                      // an ancestor's opacity makes that ancestor the unit
        {.fixture = kAncestorClip, .animated = {"a"}, .units = 1UZ, .runs = 2UZ, .promotedBy = {"clip-path", "mask"}},               // so do its clip path
        {.fixture = kMask, .animated = {"a"}, .units = 1UZ, .runs = 2UZ, .promotedBy = {"clip-path", "mask"}},                       // and its mask
        {.fixture = kOverlappingNeighbours, .animated = {"b", "a"}, .units = 2UZ, .runs = 3UZ, .firstUnit = "a", .betweenRun = 1UZ}, // two animated elements split their group, what lies between them stays between them
    };

    "an animated element splits its drawing into runs and units, and the frame equals a full render"_test = [&] {
        for (const SplitCase& split : splits) {
            const auto      document = loaded(split.fixture);
            const SvgLayers layers   = layersOf(*document, split.animated);
            expect(fatal(eq(layers.units.size(), split.units)));
            expect(eq(layers.runs.size(), split.runs));
            if (not split.promotedBy.empty()) {
                expect(std::ranges::any_of(split.promotedBy, [&](std::string_view attribute) { return layers.units[0].hasAttribute(std::string{attribute}); })) << "promoted to the ancestor";
            }
            if (not split.firstUnit.empty()) {
                expect(layers.units[0] == document->getElementById(std::string{split.firstUnit})) << "in document order, not the order named";
                expect(eq(layers.runs[1].size(), split.betweenRun)) << "the circle between them";
            }
            expect(std::ranges::equal(pixelsOf(drawnInOrder(*document, layers)), pixelsOf(document->renderToBitmap(kWide, kTall))));
        }
    };

    "each layer in a texture of its own, blended over the slide as ImGui does, differs from the whole drawing by the rounding of its blends only"_test = [] {
        for (const std::string_view fixture : {kAncestorOpacity, kAncestorClip, kMask, kOverlappingNeighbours}) {
            const auto        document = loaded(fixture);
            const SvgLayers   layers   = layersOf(*document, std::vector<std::string>{"a", "b"});
            const std::size_t blends   = layers.runs.size() + layers.units.size();
            expect(le(largestDifference(composited(*document, layers), drawnWhole(*document)), blendRoundingBound(blends))) << "over" << blends << "layers";
        }
    };

    "an id the drawing lacks is reported, and a drawing with nothing to animate is one run"_test = [] {
        const auto      document = loaded(kMask);
        const SvgLayers layers   = layersOf(*document, std::vector<std::string>{"nowhere"});
        expect(layers.missingIds == std::vector<std::string>{"nowhere"});
        expect(layers.units.empty());
        expect(fatal(eq(layers.runs.size(), 1UZ)));
        expect(std::ranges::equal(pixelsOf(drawnInOrder(*document, layers)), pixelsOf(document->renderToBitmap(kWide, kTall))));
    };
};

namespace {

constexpr std::string_view kMorphFrom = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="120" height="80" viewBox="0 0 200 100">
  <defs><marker id="tip"><path id="tip-shape" d="M0 0 L4 2 L0 4 Z"/></marker></defs>
  <rect id="ground" x="0" y="80" width="200" height="20" fill="#556b2f"/>
  <circle id="shape" cx="40" cy="40" r="20" fill="#ff0000"/>
  <rect id="bar" x="170" y="10" width="10" height="40" fill="#222222"/>
  <rect id="content" x="0" y="0" width="30" height="30" fill="#000000"/>
</svg>)svg";

constexpr std::string_view kMorphTo = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="120" height="80" viewBox="0 0 200 100">
  <defs><marker id="tip"><path id="tip-shape" d="M0 0 L6 3 L0 6 Z"/></marker></defs>
  <rect id="ground" x="0" y="80" width="200" height="20" fill="#556b2f"/>
  <rect id="shape" x="120" y="20" width="40" height="40" fill="#0000ff"/>
  <rect id="bar" x="170" y="10" width="10" height="40" fill="#222222" transform="rotate(170 175 30)"/>
  <rect id="content" x="0" y="0" width="30" height="30" fill="#ffffff"/>
</svg>)svg";

const std::vector<std::string> kAreas{"content"};

/// the drawing as `rasteriseSvg` draws it with `hidden` left out
[[nodiscard]] lunasvg::Bitmap drawnAlone(std::string_view text, std::span<const std::string> hidden) {
    const auto document = loaded(text);
    hide(*document, hidden);
    return document->renderToBitmap(kWide, kTall);
}

/// the transition's frame drawn into one bitmap: the arriving drawing's runs, the leaving one's at `leavingRuns`, its
/// moving units on top
[[nodiscard]] lunasvg::Bitmap morphFrame(SvgMorph& morph, float t, bool leavingRuns) {
    applyMorph(morph, t);
    lunasvg::Bitmap bitmap = cleared();
    for (const auto& run : (leavingRuns ? morph.fromLayers : morph.toLayers).runs) {
        renderInto(bitmap, run, outerOf(*morph.from));
    }
    renderInto(bitmap, morph.fromLayers.units, outerOf(*morph.from));
    return bitmap;
}

/// five dots in a row, and three bars with a hidden arc above them whose height is a quarter of its chord
constexpr std::string_view kDots = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="200" height="100">
  <circle id="dot-1" cx="20" cy="20" r="5"/><circle id="dot-2" cx="40" cy="20" r="5"/><circle id="dot-3" cx="60" cy="20" r="5"/><circle id="dot-4" cx="80" cy="20" r="5"/><circle id="dot-5" cx="100" cy="20" r="5"/>
</svg>)svg";
constexpr std::string_view kBars = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="200" height="100">
  <path id="arc" d="M 0 50 Q 50 0 100 50" fill="none" stroke="none"/>
  <rect id="bar-1" x="110" y="60" width="10" height="30"/><rect id="bar-2" x="140" y="50" width="10" height="40"/><rect id="bar-3" x="170" y="40" width="10" height="50"/>
</svg>)svg";

[[nodiscard]] float degreesOf(const lunasvg::Matrix& matrix) { return decompose(affineOf(matrix)).rotationRadians * 180.0f / std::numbers::pi_v<float>; }

} // namespace

const suite<"SvgAnimation: a morph between two drawings"> morphs = [] {
    "what both draw with the same id but differently moves; what is drawn alike, hidden or a definition stays"_test = [] {
        const auto morph = morphBetween(kMorphFrom, kAreas, kMorphTo, kAreas);
        expect(fatal(morph.has_value()));
        expect(fatal(eq(morph->pairs.size(), 2UZ)));
        expect(eq(morph->pairs[0].id, std::string{"shape"}) and morph->pairs[0].kind == SvgMorph::Kind::outline);
        expect(eq(morph->pairs[1].id, std::string{"bar"}));
        expect(morph->notes.empty());
    };

    "at the start the frame is the leaving drawing, at the end the arriving one"_test = [] {
        auto morph = morphBetween(kMorphFrom, kAreas, kMorphTo, kAreas);
        expect(fatal(morph.has_value()));
        expect(le(largestDifference(pixelsOf(morphFrame(*morph, 0.0f, true)), pixelsOf(drawnAlone(kMorphFrom, kAreas))), 1)) << "the circle, rewritten as a path, draws as before";
        expect(le(largestDifference(pixelsOf(morphFrame(*morph, 1.0f, false)), pixelsOf(drawnAlone(kMorphTo, kAreas))), 1));
    };

    "half-way the shape sits half-way, in the colour half the light between red and blue"_test = [] {
        auto morph = morphBetween(kMorphFrom, kAreas, kMorphTo, kAreas);
        expect(fatal(morph.has_value()));
        applyMorph(*morph, 0.5f);
        const lunasvg::Element shape = morph->from->getElementById("shape");
        expect(eq(shape.getAttribute("fill"), std::string{"#bc00bc"})) << "sRGB 0.7354 of each, by IEC 61966-2-1";
        const lunasvg::Box    box  = shape.getGlobalBoundingBox(); // through the root's view box: 0.6, and 10 of letterbox in y
        const lunasvg::Matrix root = morph->from->documentElement().getLocalMatrix();
        expect(approx(box.x + box.w / 2.0f, root.a * 90.0f + root.e, 0.6f) and approx(box.y + box.h / 2.0f, root.d * 40.0f + root.f, 0.6f)) << "between (40, 40) and (140, 40)";
    };

    "a turn of 170 degrees stays a rotation: half-way it is turned by 85"_test = [] {
        auto morph = morphBetween(kMorphFrom, kAreas, kMorphTo, kAreas);
        expect(fatal(morph.has_value()));
        applyMorph(*morph, 0.5f);
        expect(approx(degreesOf(morph->from->getElementById("bar").getGlobalMatrix() * morph->from->documentElement().getGlobalMatrix().inverse()), 85.0f, 0.01f));
        const lunasvg::Box box  = morph->from->getElementById("bar").getGlobalBoundingBox();
        const float        root = morph->from->documentElement().getLocalMatrix().a;
        expect(approx(box.w, root * (std::abs(10.0f * std::cos(85.0f * std::numbers::pi_v<float> / 180.0f)) + 40.0f * std::sin(85.0f * std::numbers::pi_v<float> / 180.0f)), 0.3f)) << "the bar's size kept, not shrunk";
    };

    "a shape and an image with the same id cannot morph: they cross-fade, silently"_test = [] {
        const auto morph = morphBetween(R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="10" height="10"><circle id="x" cx="5" cy="5" r="2"/></svg>)svg", {}, R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="10" height="10"><image id="x" width="4" height="4"/></svg>)svg", {});
        expect(fatal(morph.has_value()));
        expect(morph->pairs.empty());
        expect(morph->notes.empty());
    };

    "a clip path's outline morphs, and what it cuts follows it, at both ends exactly"_test = [] {
        constexpr std::string_view kDisc       = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="200" height="100"><defs><clipPath id="frame"><circle id="frame-shape" cx="60" cy="50" r="40"/></clipPath></defs><rect id="photo" x="10" y="0" width="120" height="100" fill="#8e44ad" clip-path="url(#frame)"/></svg>)svg";
        constexpr std::string_view kSilhouette = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="200" height="100"><defs><clipPath id="frame"><path id="frame-shape" d="M120 90 L140 30 L160 10 L180 30 L195 90 Z"/></clipPath></defs><rect id="photo" x="100" y="0" width="100" height="100" fill="#8e44ad" clip-path="url(#frame)"/></svg>)svg";
        auto                       morph       = morphBetween(kDisc, {}, kSilhouette, {});
        expect(fatal(morph.has_value()));
        expect(fatal(eq(morph->pairs.size(), 2UZ)));
        expect(fatal(eq(morph->fromLayers.units.size(), 1UZ))) << "the photo, not the clip path, is drawn";
        expect(morph->fromLayers.units[0] == morph->from->getElementById("photo"));
        expect(le(largestDifference(pixelsOf(morphFrame(*morph, 0.0f, true)), pixelsOf(drawnAlone(kDisc, {}))), 1));
        expect(le(largestDifference(pixelsOf(morphFrame(*morph, 1.0f, false)), pixelsOf(drawnAlone(kSilhouette, {}))), 1));
    };

    "an element a `<use>` copies cannot morph, as the copy could not follow: it cross-fades, silently"_test = [] {
        const auto morph = morphBetween(R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="10" height="10"><g id="cluster"><circle id="dot" cx="2" cy="2" r="1"/></g><use href="#cluster" x="5"/></svg>)svg", {}, R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="10" height="10"><g id="cluster"><circle id="dot" cx="4" cy="2" r="1"/></g><use href="#cluster" x="5"/></svg>)svg", {});
        expect(fatal(morph.has_value()));
        expect(morph->pairs.empty());
        expect(morph->notes.empty());
    };

    "an unpairable pair at half-way: no crash, each drawing whole in its own layers, left to cross-fade"_test = [] {
        constexpr std::string_view kShape = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="20" height="20"><circle id="x" cx="10" cy="10" r="6" fill="#ff0000"/></svg>)svg";
        constexpr std::string_view kImage = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="20" height="20"><g id="x"><rect id="y" x="2" y="2" width="16" height="16" fill="#0000ff"/></g></svg>)svg";
        auto                       morph  = morphBetween(kShape, {}, kImage, {});
        expect(fatal(morph.has_value()));
        expect(morph->pairs.empty() and morph->notes.empty());
        expect(le(largestDifference(pixelsOf(morphFrame(*morph, 0.5f, true)), pixelsOf(drawnAlone(kShape, {}))), 1)) << "the leaving drawing stays as drawn";
        expect(le(largestDifference(pixelsOf(morphFrame(*morph, 0.5f, false)), pixelsOf(drawnAlone(kImage, {}))), 1)) << "so does the arriving one";
    };

    "more pairs than a morph moves: the others cross-fade, told once"_test = [] {
        const auto drawing = [](float shift) {
            std::string text = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100">)svg";
            for (std::size_t index = 0UZ; index < kMostMorphPairs + 5UZ; ++index) {
                text += std::format(R"svg(<circle id="c{}" cx="{}" cy="50" r="1"/>)svg", index, 10.0f + shift);
            }
            return text + "</svg>";
        };
        const auto morph = morphBetween(drawing(0.0f), {}, drawing(30.0f), {});
        expect(fatal(morph.has_value()));
        expect(eq(morph->pairs.size(), kMostMorphPairs));
        expect(fatal(eq(morph->notes.size(), 1UZ)));
        expect(morph->notes[0].contains("5 pairs") and morph->notes[0].contains("256")) << morph->notes[0];
    };

    "a `morph` line pairs the n-th match with the n-th; the unpaired fade with the rest, the arriving ones wait underneath"_test = [] {
        const auto morph = morphBetween(kDots, {}, kBars, {}, planOf(Fields{{"morph", "dot-* -> bar-*"}}));
        expect(fatal(morph.has_value()));
        expect(fatal(eq(morph->pairs.size(), 3UZ)));
        for (std::size_t index = 0UZ; index < 3UZ; ++index) {
            expect(eq(morph->pairs[index].id, std::format("dot-{}", index + 1UZ)) and eq(morph->pairs[index].toId, std::format("bar-{}", index + 1UZ)));
        }
        expect(eq(morph->fromLayers.units.size(), 3UZ) and eq(morph->toLayers.units.size(), 3UZ));
        const auto inRuns = [&](const std::string& id) { return std::ranges::any_of(morph->fromLayers.runs, [&](const auto& run) { return std::ranges::any_of(run, [&](const lunasvg::Element& element) { return element.getAttribute("id") == id; }); }); };
        expect(inRuns("dot-4") and inRuns("dot-5")) << "they fade with the leaving drawing";
        expect(morph->notes.empty());
    };

    "a stagger naming a side of the morph starts each pair later, and the last still arrives"_test = [] {
        auto morph = morphBetween(kDots, {}, kBars, {}, planOf(Fields{{"morph", "dot-* -> bar-*"}, {"stagger", "bar-* 0.2"}}));
        expect(fatal(morph.has_value()));
        expect(morph->pairs[0].staggerSeconds == 0.0f and morph->pairs[1].staggerSeconds == 0.2f and morph->pairs[2].staggerSeconds == 0.4f);
        applyMorph(*morph, 0.3f, 1.0f);
        const auto centreX = [&](std::size_t index) {
            const lunasvg::Box box = morph->from->getElementById(morph->pairs[index].id).getGlobalBoundingBox();
            return box.x + 0.5f * box.w;
        };
        expect(approx(centreX(0UZ), std::lerp(morph->pairs[0].fromCentre.x, morph->pairs[0].toCentre.x, 0.5f), 0.5f)) << "half its own stretch";
        expect(approx(centreX(2UZ), morph->pairs[2].fromCentre.x, 0.01f)) << "not started";
        applyMorph(*morph, 1.0f, 1.0f);
        expect(approx(centreX(2UZ), morph->pairs[2].toCentre.x, 0.01f));
    };

    "an `along` naming a side of the morph bends the way into the outline's shape, from start to end"_test = [] {
        auto morph = morphBetween(kDots, {}, kBars, {}, planOf(Fields{{"morph", "dot-* -> bar-*"}, {"along dot-*", "arc"}}));
        expect(fatal(morph.has_value()) and fatal(morph->pairs[0].way.has_value()));
        const auto centreOfPair = [&](std::size_t index) {
            const lunasvg::Box box = morph->from->getElementById(morph->pairs[index].id).getGlobalBoundingBox();
            return Point{.x = box.x + 0.5f * box.w, .y = box.y + 0.5f * box.h};
        };
        applyMorph(*morph, 0.5f);
        const SvgMorph::Pair& pair = morph->pairs[0];
        const Point           half = centreOfPair(0UZ);
        const float           sag  = 0.25f * std::hypot(pair.toCentre.x - pair.fromCentre.x, pair.toCentre.y - pair.fromCentre.y); // the arc's height is a quarter of its chord
        expect(approx(std::hypot(half.x - 0.5f * (pair.fromCentre.x + pair.toCentre.x), half.y - 0.5f * (pair.fromCentre.y + pair.toCentre.y)), sag, 0.05f * sag + 0.5f)) << half.x << half.y;
        applyMorph(*morph, 1.0f);
        expect(approx(centreOfPair(0UZ).x, pair.toCentre.x, 0.01f) and approx(centreOfPair(0UZ).y, pair.toCentre.y, 0.01f));
    };

    "a `morph` line that matches nothing is told"_test = [] {
        const auto morph = morphBetween(kDots, {}, kBars, {}, planOf(Fields{{"morph", "ghost-* -> bar-*"}}));
        expect(fatal(morph.has_value()) and fatal(eq(morph->notes.size(), 1UZ)));
        expect(morph->notes[0].contains("`ghost-*` matches no element")) << morph->notes[0];
    };

    "within one drawing, a morph's source is hidden from the step its target appears at, not before"_test = [] {
        constexpr std::string_view kSteps = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100"><circle id="dot" cx="20" cy="20" r="5"/><rect id="bar" data-step="2" x="60" y="20" width="10" height="40"/><rect id="other" x="0" y="80" width="5" height="5"/></svg>)svg";
        const auto                 layout = layoutOfSvg(std::span{reinterpret_cast<const std::uint8_t*>(kSteps.data()), kSteps.size()});
        expect(fatal(layout.has_value()));
        const AnimationPlan plan = planOf(Fields{{"morph", "dot -> bar"}, {"morph", "other -> dot"}});
        expect(morphSourcesHiddenAt(*layout, plan, 1).empty());
        expect(morphSourcesHiddenAt(*layout, plan, 2) == std::vector<std::string>{"dot"});
        expect(morphSourcesHiddenAt(*layout, plan, 5) == std::vector<std::string>{"dot"}) << "a target drawn from the start replaces nothing";
    };

    "a recoloured shape keeps the opacity both ends give it"_test = [] {
        auto morph = morphBetween(R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100"><circle id="a" cx="20" cy="50" r="10" style="fill:#ff0000;fill-opacity:0.5"/></svg>)svg", {}, R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100"><circle id="a" cx="80" cy="50" r="10" style="fill:#0000ff;fill-opacity:0.5"/></svg>)svg", {});
        expect(fatal(morph.has_value()) and fatal(eq(morph->pairs.size(), 1UZ)));
        applyMorph(*morph, 0.5f);
        expect(eq(morph->from->getElementById("a").getAttribute("fill-opacity"), std::string{"0.5"}));
    };

    "drawings of different sizes are not morphed"_test = [] {
        const auto morph = morphBetween(R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="10" height="10"/>)svg", {}, R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="20" height="10"/>)svg", {});
        expect(not morph.has_value());
    };
};

namespace {

/// a drawing at half its user units (view box 240 x 160 in 120 x 80), the box under a turned group and scaled itself, the
/// tracks under a shifted one: a timeline that forgot a transform puts things elsewhere
constexpr std::string_view kTimeline = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="120" height="80" viewBox="0 0 240 160">
  <g transform="translate(5 5)"><path id="down" d="M 20 20 L 20 140" fill="none" stroke="none"/></g>
  <g transform="translate(120 60) rotate(30)"><rect id="box" x="-5" y="-5" width="10" height="10" transform="scale(2)" fill="#ff0000"/></g>
  <line id="stroke" x1="20" y1="120" x2="220" y2="120" stroke="black" stroke-width="10"/>
  <circle id="d1" cx="200" cy="20" r="4"/><circle id="d2" cx="100" cy="20" r="4"/><circle id="d3" cx="10" cy="20" r="4"/>
</svg>)svg";

[[nodiscard]] SvgTimeline timelineFor(const Fields& fields, std::string_view drawing = kTimeline) {
    auto timeline = timelineOf(drawing, {}, planOf(fields));
    expect(fatal(timeline.has_value())) << (timeline.has_value() ? std::string{} : timeline.error());
    return std::move(*timeline);
}

/// where an element's box centre lies, in the drawing's units (the document's are half of them)
[[nodiscard]] Point centreOf(const SvgTimeline& timeline, const std::string& id) {
    const lunasvg::Box box = timeline.document->getElementById(id).getGlobalBoundingBox();
    return Point{.x = 2.0f * (box.x + 0.5f * box.w), .y = 2.0f * (box.y + 0.5f * box.h)};
}

[[nodiscard]] std::vector<StepEntry> playedFor(float seconds) { return {StepEntry{.seconds = seconds, .played = true}}; }

[[nodiscard]] std::uint8_t alphaAt(const lunasvg::Bitmap& bitmap, int x, int y) { return bitmap.data()[y * bitmap.stride() + x * 4 + 3]; }

} // namespace

const suite<"SvgAnimation: a timeline on a slide"> timelines = [] {
    "a `d` track moves a trace's points between its keys, point by point"_test = [] {
        constexpr std::string_view kTrace   = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="400" height="200" viewBox="0 0 400 200"><path id="trace" d="M0 100 L200 100 L400 100" fill="none" stroke="black"/></svg>)svg";
        auto                       timeline = timelineOf(kTrace, {}, planOf(Fields{{"track trace d", "0 0 100 200 100 400 100, 2 0 20 200 180 400 60 ease=linear"}}));
        expect(fatal(timeline.has_value())) << (timeline ? std::string{} : timeline.error());
        expect(applyTimeline(*timeline, 1.0f, playedFor(1.0f)));
        expect(eq(timeline->document->getElementById("trace").getAttribute("d"), std::string{"M0 60 L200 140 L400 80"}));
    };
    "a trace drawn `by=x` shows what lies left of the reveal, its dash kept, and its own path once drawn"_test = [] {
        constexpr std::string_view kTrace   = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="400" height="200" viewBox="0 0 400 200"><path id="trace" d="M0 100 L100 20 L200 180 L300 100 L400 100" fill="none" stroke="black" stroke-dasharray="6 4"/></svg>)svg";
        auto                       timeline = timelineOf(kTrace, {}, planOf(Fields{{"draw trace", "dur=2 ease=linear by=x"}}));
        expect(fatal(timeline.has_value()));
        expect(applyTimeline(*timeline, 1.0f, playedFor(1.0f)));
        const lunasvg::Element trace = timeline->document->getElementById("trace");
        expect(eq(trace.getAttribute("d"), std::string{"M0 100 L100 20 L200 180"})) << "half its width: up to x = 200";
        expect(eq(trace.getAttribute("stroke-dasharray"), std::string{"6 4"}));
        expect(applyTimeline(*timeline, 1.0f, playedFor(0.25f)));
        expect(eq(trace.getAttribute("d"), std::string{"M0 100 L50 60"})) << "an eighth: the crossing at x = 50";
        expect(applyTimeline(*timeline, 1.0f, playedFor(3.0f)));
        expect(eq(trace.getAttribute("d"), std::string{"M0 100 L100 20 L200 180 L300 100 L400 100"}));
    };
    "a trace drawn `by=x` while a `d` track moves it reveals the tracked points, and keeps them once drawn"_test = [] {
        constexpr std::string_view kTrace   = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="400" height="200" viewBox="0 0 400 200"><path id="trace" d="M0 100 L200 100 L400 100" fill="none" stroke="black"/></svg>)svg";
        auto                       timeline = timelineOf(kTrace, {}, planOf(Fields{{"draw trace", "dur=2 ease=linear by=x"}, {"track trace d", "0 0 100 200 100 400 100, 2 0 20 200 180 400 60 ease=linear"}}));
        expect(fatal(timeline.has_value()));
        expect(applyTimeline(*timeline, 1.0f, playedFor(1.0f)));
        const lunasvg::Element trace = timeline->document->getElementById("trace");
        expect(eq(trace.getAttribute("d"), std::string{"M0 60 L200 140"})) << "half its width, of the points the track moved";
        expect(applyTimeline(*timeline, 1.0f, playedFor(3.0f)));
        expect(eq(trace.getAttribute("d"), std::string{"M0 20 L200 180 L400 60"}));
    };
    "an element faded out is not displayed, and is displayed again as it fades back in"_test = [] {
        constexpr std::string_view kFade    = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="400" height="200" viewBox="0 0 400 200"><circle id="dot" cx="100" cy="100" r="20"/></svg>)svg";
        auto                       timeline = timelineOf(kFade, {}, planOf(Fields{{"track dot opacity", "0 1, 1 0, 2 0, 3 1"}}));
        expect(fatal(timeline.has_value()));
        const lunasvg::Element dot = timeline->document->getElementById("dot");
        expect(applyTimeline(*timeline, 1.0f, playedFor(0.5f)));
        expect(eq(dot.getAttribute("display"), std::string{"inline"}));
        expect(applyTimeline(*timeline, 1.0f, playedFor(1.5f)));
        expect(eq(dot.getAttribute("display"), std::string{"none"})) << "faded out";
        expect(applyTimeline(*timeline, 1.0f, playedFor(2.5f)));
        expect(eq(dot.getAttribute("display"), std::string{"inline"}) and eq(dot.getAttribute("opacity"), std::string{"0.5"}));
    };
    "a tween grows a circle's radius, a track an ellipse's radii; a delayed loop rests until its delay is over"_test = [] {
        constexpr std::string_view kRadii   = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="400" height="200" viewBox="0 0 400 200"><circle id="front" cx="100" cy="100" r="4" fill="none" stroke="black"/><ellipse id="spot" cx="300" cy="100" rx="10" ry="5"/><circle id="ring" cx="200" cy="100" r="3" fill="none" stroke="black"/></svg>)svg";
        auto                       timeline = timelineOf(kRadii, {}, planOf(Fields{{"tween front", "r 4 -> 100 dur=2 ease=linear"}, {"track spot rx", "0 10, 2 30"}, {"tween spot", "ry 5 -> 25 dur=2 ease=linear"}, {"loop ring", "rings 40 20 delay=2"}}));
        expect(fatal(timeline.has_value()));
        expect(applyTimeline(*timeline, 1.0f, playedFor(1.0f)));
        expect(eq(timeline->document->getElementById("front").getAttribute("r"), std::string{"52"}));
        expect(eq(timeline->document->getElementById("spot").getAttribute("rx"), std::string{"20"}) and eq(timeline->document->getElementById("spot").getAttribute("ry"), std::string{"15"}));
        expect(eq(timeline->document->getElementById("ring").getAttribute("r"), std::string{"3"})) << "the rings loop has not started";
        expect(applyTimeline(*timeline, 1.0f, playedFor(2.5f)));
        expect(timeline->document->getElementById("ring").getAttribute("r") != "3") << "now it runs";
        const std::string shown = shownTextOf(*timeline, kRadii);
        expect(shown.contains(R"(rx="30")") and shown.contains(R"(ry="25")")) << "an exported page shows the radii as tweened: " << shown;
    };
    "`move` moves by the drawing's units, through a turned group and the element's own scale"_test = [] {
        SvgTimeline timeline = timelineFor({{"tween box", "move 100 -40 dur=1 ease=linear"}});
        const Point drawn    = centreOf(timeline, "box");
        expect(approx(drawn.x, 120.0f, 0.1f) and approx(drawn.y, 60.0f, 0.1f));
        expect(applyTimeline(timeline, 1.0f, playedFor(0.5f)));
        const Point half = centreOf(timeline, "box");
        expect(approx(half.x, 170.0f, 0.1f) and approx(half.y, 40.0f, 0.1f)) << half.x << half.y;
    };

    "`rotate` turns about the element's centre and `scale` keeps it, adding to the turn it was drawn with"_test = [] {
        SvgTimeline timeline = timelineFor({{"tween box", "rotate 90 dur=1 ease=linear"}, {"tween box", "scale 1.5 dur=1 ease=linear"}});
        expect(applyTimeline(timeline, 1.0f, playedFor(1.0f)));
        const Point centre = centreOf(timeline, "box");
        expect(approx(centre.x, 120.0f, 0.1f) and approx(centre.y, 60.0f, 0.1f));
        const lunasvg::Matrix global = timeline.document->getElementById("box").getGlobalMatrix();
        expect(approx(degreesOf(global), 120.0f, 0.01f)) << degreesOf(global);
        expect(approx(std::hypot(global.a, global.b), 0.5f * 2.0f * 1.5f, 1e-4f)) << "the view box's half, its own 2, the tween's 1.5";
    };

    "`along` puts the centre on a path in another group and turns it with the path"_test = [] {
        SvgTimeline timeline = timelineFor({{"along box", "down rotate=auto dur=2 ease=linear"}});
        expect(applyTimeline(timeline, 1.0f, playedFor(1.0f)));
        const Point centre = centreOf(timeline, "box");
        expect(approx(centre.x, 25.0f, 0.2f) and approx(centre.y, 85.0f, 0.2f)) << centre.x << centre.y;
        expect(approx(degreesOf(timeline.document->getElementById("box").getGlobalMatrix()), 120.0f, 0.01f)) << "drawn at 30, the path heads down";
    };

    "`draw`: half-way the first half of the stroke shows and the second does not; at the end it is as written"_test = [] {
        SvgTimeline timeline = timelineFor({{"draw stroke", "dur=1 ease=linear"}});
        expect(applyTimeline(timeline, 1.0f, playedFor(0.5f)));
        const lunasvg::Bitmap half = timeline.document->renderToBitmap(kWide, kTall);
        expect(eq(alphaAt(half, 60, 120), std::uint8_t{255}) and eq(alphaAt(half, 180, 120), std::uint8_t{0}));
        expect(applyTimeline(timeline, 1.0f, playedFor(1.0f)));
        const lunasvg::Bitmap done = timeline.document->renderToBitmap(kWide, kTall);
        expect(eq(alphaAt(done, 180, 120), std::uint8_t{255}));
        expect(eq(timeline.document->getElementById("stroke").getAttribute("stroke-dasharray"), std::string{"none"}));
    };

    "a tween waits for its step showing its `from`, and a later step's move starts where the earlier one ended"_test = [] {
        SvgTimeline timeline = timelineFor({{"tween box", "opacity 0 -> 1 step=1 dur=1 ease=linear"}, {"tween box", "move 100 0 dur=1 ease=linear"}, {"tween box", "move 300 0 step=1 dur=1 ease=linear"}, {"tween box", "fill #0000ff dur=1 ease=linear"}});
        expect(applyTimeline(timeline, 1.0f, playedFor(0.5f)));
        const lunasvg::Element box = timeline.document->getElementById("box");
        expect(eq(box.getAttribute("opacity"), std::string{"0"})) << "step 1 not reached";
        expect(eq(box.getAttribute("fill"), std::string{"#bc00bc"})) << "half the light between red and blue";
        expect(applyTimeline(timeline, 1.0f, std::vector<StepEntry>{{.seconds = 3.0f, .played = true}, {.seconds = 0.0f, .played = true}}));
        expect(approx(centreOf(timeline, "box").x, 220.0f, 0.1f)) << "from the first move's end";
        expect(applyTimeline(timeline, 1.0f, std::vector<StepEntry>{{.seconds = 3.0f, .played = true}, {.seconds = 0.5f, .played = true}}));
        expect(approx(centreOf(timeline, "box").x, 320.0f, 0.1f) and eq(box.getAttribute("opacity"), std::string{"0.5"}));
        expect(applyTimeline(timeline, 1.0f, std::vector<StepEntry>{{.seconds = 0.0f, .played = false}, {.seconds = 0.0f, .played = false}}));
        expect(approx(centreOf(timeline, "box").x, 420.0f, 0.1f)) << "settled: each at its end";
    };

    "a stagger delays each by its rank in document order, or by its distance from a point"_test = [] {
        const SvgTimeline ordered = timelineFor({{"tween d?", "opacity 0"}, {"stagger", "d? 0.5"}});
        expect(fatal(eq(ordered.targets.size(), 3UZ)));
        expect(ordered.targets[0].staggerSeconds == 0.0f and ordered.targets[1].staggerSeconds == 0.5f and ordered.targets[2].staggerSeconds == 1.0f);
        const SvgTimeline fromLeft = timelineFor({{"tween d?", "opacity 0"}, {"stagger", "d? 0.5 from=0,20"}});
        expect(fromLeft.targets[2].staggerSeconds == 0.0f and fromLeft.targets[1].staggerSeconds == 0.5f and fromLeft.targets[0].staggerSeconds == 1.0f) << "d3 is nearest";
    };

    "a clock that has not moved a line changes nothing, and says so"_test = [] {
        SvgTimeline timeline = timelineFor({{"tween box", "move 100 0 dur=1"}});
        expect(applyTimeline(timeline, 1.0f, playedFor(0.3f)));
        expect(not applyTimeline(timeline, 1.0f, playedFor(0.3f)));
        expect(applyTimeline(timeline, 1.0f, playedFor(2.0f)));
        expect(not applyTimeline(timeline, 1.0f, playedFor(3.0f))) << "ended stays ended";
    };

    "drawn in its layers, a moved frame is the frame a full render gives"_test = [] {
        SvgTimeline timeline = timelineFor({{"tween box", "move 100 0 dur=1"}, {"draw stroke", "dur=1"}});
        expect(applyTimeline(timeline, 1.0f, playedFor(0.4f)));
        expect(eq(timeline.layers.units.size(), 2UZ));
        expect(le(largestDifference(pixelsOf(drawnInOrder(*timeline.document, timeline.layers)), pixelsOf(timeline.document->renderToBitmap(kWide, kTall))), 1));
    };

    "neighbouring moving elements share one picture, one with a static element between them does not"_test = [] {
        const auto                     document = loaded(R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="10" height="10"><rect id="a"/><circle id="b"/><circle id="c"/><rect id="d"/><circle id="e"/></svg>)svg");
        const std::vector<std::string> moving{"b", "c", "e"};
        const SvgStack                 stack = stackOf(layersOf(*document, moving));
        expect(fatal(eq(stack.moving.size(), 2UZ)) and eq(stack.statics.size(), 3UZ));
        expect(eq(stack.moving[0].size(), 2UZ) and eq(stack.moving[1].size(), 1UZ));
        expect(eq(stack.statics[0].size(), 1UZ) and eq(stack.statics[1].size(), 1UZ) and stack.statics[2].empty()) << "a | b c | d | e |";
        expect(eq(stackOf(layersOf(*document, {})).moving.size(), 0UZ) and eq(stackOf(layersOf(*document, {})).statics.size(), 1UZ));
    };

    "a settled unit is drawn with the static run it lies in, joining its neighbours"_test = [] {
        const auto                     document = loaded(R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="10" height="10"><rect id="a"/><circle id="b"/><circle id="c"/><rect id="d"/><circle id="e"/></svg>)svg");
        const std::vector<std::string> moving{"b", "c", "e"};
        const SvgStack                 stack = stackOf(layersOf(*document, moving), {false, true, false});
        expect(fatal(eq(stack.moving.size(), 2UZ)) and eq(stack.statics.size(), 3UZ));
        expect(eq(stack.moving[0].size(), 1UZ) and eq(stack.statics[1].size(), 2UZ)) << "a | b | c d | e |";
    };

    "a unit joins the statics once its tween has ended, and a loop running on one keeps it moving"_test = [] {
        const SvgTimeline timeline = timelineFor({{"tween box", "move 100 0 dur=1"}, {"loop spin", "rotate 360 4 on=stroke"}});
        expect(fatal(eq(timeline.unitTargets.size(), 2UZ)));
        expect(finishedUnitsAt(timeline, 1.0f, playedFor(0.5f)) == std::vector<bool>{false, false}) << "mid-tween";
        expect(finishedUnitsAt(timeline, 1.0f, playedFor(1.0f)) == std::vector<bool>{true, false}) << "at its end";
        expect(finishedUnitsAt(timeline, 1.0f, playedFor(1.0e6f)) == std::vector<bool>{true, false}) << "an infinite loop never ends";
        expect(finishedUnitsAt(timeline, 1.0f, std::vector<StepEntry>{{.seconds = 0.5f, .played = false}}) == std::vector<bool>{true, false}) << "a settled step";
    };

    "a later step's tween moves a joined unit again, and a loop run through lets go of its unit"_test = [] {
        const SvgTimeline tween = timelineFor({{"tween box", "move 100 0 dur=1"}, {"tween box", "move 0 0 dur=1 step=1"}});
        expect(finishedUnitsAt(tween, 1.0f, playedFor(5.0f))[0]) << "step 1 not reached";
        expect(not finishedUnitsAt(tween, 1.0f, std::vector<StepEntry>{{.seconds = 5.0f, .played = true}, {.seconds = 0.5f, .played = true}})[0]) << "step 1 plays";
        expect(finishedUnitsAt(tween, 1.0f, std::vector<StepEntry>{{.seconds = 5.0f, .played = true}, {.seconds = 1.0f, .played = true}})[0]) << "step 1 ended";
        const SvgTimeline loop = timelineFor({{"loop spin", "rotate 360 2 on=box repeat=2"}});
        expect(not finishedUnitsAt(loop, 1.0f, playedFor(3.0f))[0] and finishedUnitsAt(loop, 1.0f, playedFor(4.0f))[0]);
    };

    "a frame composed with joined units equals a full render, before and after they join"_test = [] {
        SvgTimeline timeline = timelineFor({{"tween box", "move 100 0 dur=1"}, {"draw stroke", "dur=1"}});
        for (const float seconds : {0.4f, 2.0f}) {
            expect(applyTimeline(timeline, 1.0f, playedFor(seconds)));
            const std::vector<bool> finished = finishedUnitsAt(timeline, 1.0f, playedFor(seconds));
            expect(finished == std::vector<bool>(2UZ, seconds > 1.0f));
            const SvgStack stack = stackOf(timeline.layers, finished);
            expect(eq(stack.moving.size(), seconds > 1.0f ? 0UZ : 1UZ));
            lunasvg::Bitmap bitmap = cleared();
            for (std::size_t part = 0UZ; part < stack.statics.size(); ++part) {
                renderInto(bitmap, stack.statics[part], outerOf(*timeline.document));
                if (part < stack.moving.size()) {
                    renderInto(bitmap, stack.moving[part], outerOf(*timeline.document));
                }
            }
            expect(le(largestDifference(pixelsOf(bitmap), pixelsOf(timeline.document->renderToBitmap(kWide, kTall))), 1)) << seconds;
        }
    };

    "a unit cut by a moving clip path stays moving while the clip moves"_test = [] {
        constexpr std::string_view kClipped = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100"><clipPath id="window"><rect id="pane" width="50" height="100"/></clipPath><rect id="seen" width="100" height="100" fill="red" clip-path="url(#window)"/></svg>)svg";
        const SvgTimeline          timeline = timelineFor({{"tween pane", "move 50 0 dur=100 ease=linear"}}, kClipped);
        expect(fatal(eq(timeline.unitTargets.size(), 1UZ)) and eq(timeline.unitTargets[0].size(), 1UZ)) << "the pane drives the unit it cuts";
        expect(not finishedUnitsAt(timeline, 1.0f, playedFor(50.0f))[0] and finishedUnitsAt(timeline, 1.0f, playedFor(100.0f))[0]);
    };

    "what cannot be animated is told: a glob matching nothing, a path that is none, a colour that is none; nothing to animate is refused"_test = [] {
        const SvgTimeline timeline = timelineFor({{"tween box, ghost-*", "fill sparkly"}, {"along box", "nowhere"}});
        expect(fatal(eq(timeline.notes.size(), 3UZ)));
        expect(timeline.notes[0].contains("`ghost-*` names no element"));
        expect(timeline.notes[1].contains("`nowhere` is no outline"));
        expect(timeline.notes[2].contains("'sparkly' is no colour"));
        expect(not timelineOf(kTimeline, {}, planOf(Fields{{"tween ghost", "opacity 0"}})).has_value());
    };
};

namespace {

/// a car whose wheel turns while the car moves, trees that scroll, three rings and a wave, at half its user units
constexpr std::string_view kLoops = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="200" height="100" viewBox="0 0 400 200">
  <g id="trees"><rect id="tree" x="10" y="10" width="20" height="40" fill="green"/></g>
  <g id="car" transform="translate(100 100)"><rect id="body" x="-40" y="-20" width="80" height="30" fill="red"/><circle id="wheel" cx="-20" cy="10" r="10" fill="black"/></g>
  <circle id="ring-1" cx="300" cy="60" r="5" fill="none" stroke="blue"/><circle id="ring-2" cx="300" cy="60" r="5" fill="none" stroke="blue"/><circle id="ring-3" cx="300" cy="60" r="5" fill="none" stroke="blue"/>
  <path id="wave" d="M 20 170 L 380 170" fill="none" stroke="black"/>
</svg>)svg";

} // namespace

const suite<"SvgAnimation: loops on a slide"> loopsOnASlide = [] {
    "an `along` loop circles an ion around its orbit once a period, starting at its phase"_test = [] {
        constexpr std::string_view kOrbit   = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="400" height="400" viewBox="0 0 400 400"><path id="orbit" d="M100 100 L300 100 L300 300 L100 300 Z" fill="none" stroke="grey"/><circle id="ion" cx="10" cy="10" r="4"/></svg>)svg";
        auto                       timeline = timelineOf(kOrbit, {}, planOf(Fields{{"loop circle", "along orbit 4 on=ion"}}));
        expect(fatal(timeline.has_value())) << (timeline ? std::string{} : timeline.error());
        expect(applyTimeline(*timeline, 1.0f, playedFor(1.0f)));
        const lunasvg::Box quarter = timeline->document->getElementById("ion").getGlobalBoundingBox();
        expect(approx(quarter.x + 0.5f * quarter.w, 300.0f, 1.0f) and approx(quarter.y + 0.5f * quarter.h, 100.0f, 1.0f)) << "a quarter of the way round: the second corner";
        expect(applyTimeline(*timeline, 1.0f, playedFor(2.0f)));
        const lunasvg::Box half = timeline->document->getElementById("ion").getGlobalBoundingBox();
        expect(approx(half.x + 0.5f * half.w, 300.0f, 1.0f) and approx(half.y + 0.5f * half.h, 300.0f, 1.0f)) << "half: the third";
    };
    "an `along` loop on a circle drawn squashed into an ellipse keeps the circle's pace, as a ring seen in perspective"_test = [] {
        constexpr std::string_view kRing    = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="400" height="400" viewBox="0 0 400 400"><path id="ring" d="M1 0 L0.7071 0.7071 L0 1 L-0.7071 0.7071 L-1 0 L-0.7071 -0.7071 L0 -1 L0.7071 -0.7071 Z" transform="matrix(160 0 0 40 200 200)" fill="none" stroke="grey"/><circle id="ion" cx="10" cy="10" r="4"/></svg>)svg";
        auto                       timeline = timelineOf(kRing, {}, planOf(Fields{{"loop circle", "along ring 8 on=ion"}}));
        expect(fatal(timeline.has_value())) << (timeline ? std::string{} : timeline.error());
        expect(applyTimeline(*timeline, 1.0f, playedFor(1.0f)));
        const lunasvg::Box eighth = timeline->document->getElementById("ion").getGlobalBoundingBox();
        expect(approx(eighth.x + 0.5f * eighth.w, 200.0f + 160.0f * 0.7071f, 1.0f) and approx(eighth.y + 0.5f * eighth.h, 200.0f + 40.0f * 0.7071f, 1.0f)) << "an eighth of the period: the second corner, not an eighth of the squashed length";
    };
    "a wheel turning inside a car that moves turns about its own centre, which moves with the car"_test = [] {
        SvgTimeline timeline = timelineFor({{"tween car", "move 100 0 dur=1 ease=linear"}, {"loop spin", "rotate 360 4 on=wheel"}}, kLoops);
        expect(applyTimeline(timeline, 1.0f, playedFor(1.0f)));
        const Point wheel = centreOf(timeline, "wheel");
        expect(approx(wheel.x, 180.0f, 0.1f) and approx(wheel.y, 110.0f, 0.1f)) << "drawn at (80, 110), the car moved by 100";
        expect(approx(degreesOf(timeline.document->getElementById("wheel").getGlobalMatrix()), 90.0f, 0.01f)) << "a quarter of its 4 s turn";
    };

    "a scroll moves its layer and a second copy one distance along, so the layer tiles"_test = [] {
        SvgTimeline timeline = timelineFor({{"loop trees", "scroll 100 4"}}, kLoops);
        expect(fatal(not timeline.document->getElementById("trees__tile").isNull()));
        expect(applyTimeline(timeline, 1.0f, playedFor(1.0f)));
        expect(approx(centreOf(timeline, "tree").x, -5.0f, 0.1f)) << "20 less a quarter of 100";
        expect(approx(centreOf(timeline, "tree__tile").x, 95.0f, 0.1f));
        expect(le(largestDifference(pixelsOf(drawnInOrder(*timeline.document, timeline.layers)), pixelsOf(timeline.document->renderToBitmap(kWide, kTall))), 1)) << "the copy is drawn in its layer";
    };

    "a moving picture drawn only in its box, at that box, is the full-size picture there"_test = [] {
        SvgTimeline timeline = timelineFor({{"tween car", "move 100 0 dur=1 ease=linear"}, {"loop spin", "rotate 360 4 on=wheel"}}, kLoops);
        expect(applyTimeline(timeline, 1.0f, playedFor(0.5f)));
        const SvgStack        stack = stackOf(timeline.layers);
        const lunasvg::Matrix outer = outerOf(*timeline.document);
        const PixelBox        box   = pixelBoxOf(stack.moving.front(), outer, kWide, kTall);
        expect(box.width > 0U and box.width < static_cast<std::uint32_t>(kWide / 2) and box.height < static_cast<std::uint32_t>(kTall / 2)) << box.x << box.y << box.width << box.height;
        lunasvg::Bitmap whole = cleared();
        renderInto(whole, stack.moving.front(), outer);
        lunasvg::Bitmap part(static_cast<int>(box.width), static_cast<int>(box.height));
        part.clear(0x00000000);
        renderInto(part, stack.moving.front(), lunasvg::Matrix::translated(-static_cast<float>(box.x), -static_cast<float>(box.y)) * outer);
        int           largest = 0;
        std::uint64_t outside = 0U;
        for (int y = 0; y < kTall; ++y) {
            for (int x = 0; x < kWide; ++x) {
                const bool inside = x >= static_cast<int>(box.x) && x < static_cast<int>(box.x + box.width) && y >= static_cast<int>(box.y) && y < static_cast<int>(box.y + box.height);
                for (int channel = 0; channel < 4; ++channel) {
                    const int full = whole.data()[y * whole.stride() + x * 4 + channel];
                    if (inside) {
                        largest = std::max(largest, std::abs(full - static_cast<int>(part.data()[(y - static_cast<int>(box.y)) * part.stride() + (x - static_cast<int>(box.x)) * 4 + channel])));
                    } else {
                        outside += static_cast<std::uint64_t>(full);
                    }
                }
            }
        }
        expect(eq(largest, 0)) << "the same pixels";
        expect(eq(outside, std::uint64_t{0})) << "nothing drawn outside the box";
    };

    "a thick stroke and a round cap at four times the size stay inside the box"_test = [] {
        constexpr std::string_view kStrokes = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="60" height="40"><circle id="ring" cx="30" cy="20" r="8" fill="none" stroke="blue" stroke-width="6"/><line id="bar" x1="5" y1="35" x2="20" y2="35" stroke="red" stroke-width="4" stroke-linecap="round"/></svg>)svg";
        const auto                 document = loaded(kStrokes);
        for (const char* id : {"ring", "bar"}) {
            const std::vector<lunasvg::Element> elements{document->getElementById(id)};
            const lunasvg::Matrix               outer = lunasvg::Matrix::scaled(4.0f, 4.0f);
            const PixelBox                      box   = pixelBoxOf(elements, outer, 240U, 160U);
            lunasvg::Bitmap                     whole(240, 160);
            whole.clear(0x00000000);
            renderInto(whole, elements, outer);
            std::uint64_t outside = 0U;
            for (int y = 0; y < 160; ++y) {
                for (int x = 0; x < 240; ++x) {
                    const bool inside = x >= static_cast<int>(box.x) && x < static_cast<int>(box.x + box.width) && y >= static_cast<int>(box.y) && y < static_cast<int>(box.y + box.height);
                    outside += inside ? 0U : static_cast<std::uint64_t>(whole.data()[y * whole.stride() + x * 4 + 3]);
                }
            }
            expect(eq(outside, std::uint64_t{0})) << id << box.x << box.y << box.width << box.height;
        }
    };

    "a track sets its element's property between its keys; a loop's number written `@name` follows that track"_test = [] {
        SvgTimeline timeline = timelineFor({{"track ring-1 opacity", "0 1, 2 0"}, {"track ring-2 fill", "0 #ff0000, 2 #0000ff"}, {"track calm", "0 0, 1 0"}, {"loop wave", "wave 90 30 @calm"}}, kLoops);
        expect(timeline.notes.empty()) << (timeline.notes.empty() ? std::string{} : timeline.notes.front());
        expect(applyTimeline(timeline, 1.0f, playedFor(1.0f)));
        expect(eq(timeline.document->getElementById("ring-1").getAttribute("opacity"), std::string{"0.5"}));
        expect(eq(timeline.document->getElementById("ring-2").getAttribute("fill"), std::string{"#bc00bc"}));
        const std::vector<CubicPath> calm = cubicOutlineOf(std::format("path d=\"{}\"", timeline.document->getElementById("wave").getAttribute("d")));
        expect(fatal(not calm.empty()));
        expect(std::ranges::all_of(calm.front().points, [](const Point& point) { return std::abs(point.y - 170.0f) < 1e-3f; })) << "an amplitude of 0 leaves the path straight";
        expect(applyTimeline(timeline, 1.0f, playedFor(5.0f)));
        expect(eq(timeline.document->getElementById("ring-1").getAttribute("opacity"), std::string{"0"})) << "held at its last key";
        const SvgTimeline unknown = timelineFor({{"loop wave", "wave 90 30 @missing"}, {"track ring-1 fill", "0 sparkly, 1 #000"}}, kLoops);
        expect(fatal(eq(unknown.notes.size(), 2UZ)) and unknown.notes[0].contains("`@missing`") and unknown.notes[1].contains("'sparkly'"));
    };

    "with the camera moved right, a layer at parallax 0.25 keeps back three quarters of the move, one at 1 none"_test = [] {
        SvgTimeline timeline = timelineFor({{"parallax trees", "0.25"}, {"parallax car", "1"}}, kLoops);
        expect(applyTimeline(timeline, 1.0f, playedFor(1.0f), Point{.x = 100.0f, .y = 0.0f}));
        expect(approx(centreOf(timeline, "tree").x, 95.0f, 0.1f)) << "drawn at 20, carried 75 along with the camera";
        expect(approx(centreOf(timeline, "body").x, 100.0f, 0.1f)) << "moves with the drawing";
        expect(not applyTimeline(timeline, 1.0f, playedFor(2.0f), Point{.x = 100.0f, .y = 0.0f})) << "a still camera moves nothing";
        expect(applyTimeline(timeline, 1.0f, playedFor(2.0f), Point{}));
        expect(approx(centreOf(timeline, "tree").x, 20.0f, 0.1f)) << "the whole drawing in view: as drawn";
    };

    "the text a drawing is shown as: the file with what the timeline set, which loads as the timeline draws it"_test = [] {
        SvgTimeline timeline = timelineFor({{"tween car", "move 100 0 dur=1"}, {"track ring-1 opacity", "0 1, 1 0.25"}, {"loop trees", "scroll 100 4"}}, kLoops);
        expect(applyTimeline(timeline, 1.0f, std::vector<StepEntry>{{.seconds = 5.0f, .played = false}}));
        const std::string shown  = shownTextOf(timeline, kLoops);
        const auto        loaded = lunasvg::Document::loadFromData(shown.data(), shown.size());
        expect(fatal(loaded != nullptr));
        expect(not shown.contains("__tile")) << "the scroll's copy is the viewer's, not the file's";
        expect(eq(loaded->getElementById("ring-1").getAttribute("opacity"), std::string{"0.25"}));
        const lunasvg::Box moved = loaded->getElementById("body").getGlobalBoundingBox();
        const lunasvg::Box drawn = timeline.document->getElementById("body").getGlobalBoundingBox();
        expect(approx(moved.x, drawn.x, 0.01f) and approx(moved.y, drawn.y, 0.01f)) << "the car where the timeline put it";
    };

    "a hidden group stays hidden with a moving element inside it, whether `display` is an attribute or a style"_test = [] {
        for (const std::string_view hiding : {std::string_view{R"(display="none")"}, std::string_view{R"(style="display:none")"}}) {
            const std::string text     = std::format(R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100"><rect id="ground" y="80" width="100" height="20"/><g id="car" {}><circle id="wheel" cx="30" cy="70" r="8"/><rect id="body" x="20" y="50" width="40" height="15"/></g></svg>)svg", hiding);
            auto              timeline = timelineOf(text, {}, planOf(Fields{{"loop spin", "rotate 360 2 on=wheel"}}));
            expect(fatal(timeline.has_value()));
            expect(applyTimeline(*timeline, 1.0f, playedFor(0.5f)));
            expect(le(largestDifference(pixelsOf(drawnInOrder(*timeline->document, timeline->layers)), pixelsOf(timeline->document->renderToBitmap(kWide, kTall))), 1)) << hiding;
        }
    };

    "a `<use>` placed by its x and y stays where it is drawn when a timeline moves it"_test = [] {
        const std::string_view kUsed    = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="200" height="100"><defs><rect id="tree" width="10" height="30"/></defs><use id="tree-2" href="#tree" x="100" y="20"/></svg>)svg";
        auto                   timeline = timelineOf(kUsed, {}, planOf(Fields{{"tween tree-2", "move 0 0 -> 50 0 dur=1 ease=linear"}}));
        expect(fatal(timeline.has_value()));
        expect(applyTimeline(*timeline, 1.0f, playedFor(0.0f)));
        const lunasvg::Box atStart = timeline->document->getElementById("tree-2").getGlobalBoundingBox();
        expect(approx(atStart.x, 100.0f, 0.01f) and approx(atStart.y, 20.0f, 0.01f)) << atStart.x << atStart.y;
        expect(applyTimeline(*timeline, 1.0f, playedFor(1.0f)));
        expect(approx(timeline->document->getElementById("tree-2").getGlobalBoundingBox().x, 150.0f, 0.01f));
    };

    "a finite loop played out, and a track played out, move nothing more"_test = [] {
        SvgTimeline timeline = timelineFor({{"loop spin", "rotate 90 1 repeat=2 on=wheel"}, {"track ring-1 opacity", "0 1, 1 0"}}, kLoops);
        expect(applyTimeline(timeline, 1.0f, playedFor(5.0f)));
        expect(not applyTimeline(timeline, 1.0f, playedFor(9.0f))) << "both ended long ago";
    };

    "a stopped loop leaves its element as drawn; an export's clock shows each at rest and then stands still"_test = [] {
        SvgTimeline timeline = timelineFor({{"loop spin", "rotate 360 4 on=wheel"}, {"step 1", "stop spin"}}, kLoops);
        expect(applyTimeline(timeline, 1.0f, playedFor(1.0f)));
        expect(applyTimeline(timeline, 1.0f, std::vector<StepEntry>{{.seconds = 3.0f, .played = true}, {.seconds = 1.0f, .played = true}}));
        expect(approx(degreesOf(timeline.document->getElementById("wheel").getGlobalMatrix()), 0.0f, 0.01f)) << "at rest again";
        SvgTimeline exported = timelineFor({{"loop spin", "rotate 360 4 on=wheel"}, {"loop wave", "wave 60 30 8"}}, kLoops);
        expect(applyTimeline(exported, 1.0f, std::vector<StepEntry>(1UZ)));
        expect(approx(degreesOf(exported.document->getElementById("wheel").getGlobalMatrix()), 0.0f, 0.01f));
        expect(not applyTimeline(exported, 1.0f, std::vector<StepEntry>(1UZ))) << "nothing moves on an exported page";
    };

    "rings grow from their point one spacing apart and fade as they grow"_test = [] {
        SvgTimeline timeline = timelineFor({{"loop ring-*", "rings 10 20"}}, kLoops);
        expect(applyTimeline(timeline, 1.0f, playedFor(1.0f)));
        expect(eq(timeline.document->getElementById("ring-1").getAttribute("r"), std::string{"10"}));
        expect(eq(timeline.document->getElementById("ring-2").getAttribute("r"), std::string{"30"}));
        expect(eq(timeline.document->getElementById("ring-3").getAttribute("r"), std::string{"50"}));
        expect(approx(std::stof(timeline.document->getElementById("ring-3").getAttribute("opacity")), 1.0f / 6.0f, 1e-4f)) << "50 of 60";
    };

    "a wave bends its path by its amplitude, nothing at its ends; jitter is the same at the same time"_test = [] {
        SvgTimeline timeline = timelineFor({{"loop wave", "wave 90 30 8"}, {"loop shake", "jitter 3 0.5 on=body"}}, kLoops);
        expect(applyTimeline(timeline, 1.0f, playedFor(0.7f)));
        const std::vector<CubicPath> bent = cubicOutlineOf(std::format("path d=\"{}\"", timeline.document->getElementById("wave").getAttribute("d")));
        expect(fatal(not bent.empty()));
        float furthest = 0.0f;
        for (const Point& point : bent.front().points) {
            furthest = std::max(furthest, std::abs(point.y - 170.0f));
        }
        expect(furthest > 4.0f and furthest <= 8.01f) << furthest;
        expect(approx(bent.front().points.front().y, 170.0f, 1e-3f) and approx(bent.front().points.back().y, 170.0f, 1e-3f)) << "still at its ends";
        const std::string shaken = timeline.document->getElementById("body").getAttribute("transform");
        SvgTimeline       again  = timelineFor({{"loop wave", "wave 90 30 8"}, {"loop shake", "jitter 3 0.5 on=body"}}, kLoops);
        expect(applyTimeline(again, 1.0f, playedFor(0.7f)));
        expect(eq(again.document->getElementById("body").getAttribute("transform"), shaken));
    };
};

namespace {

/// the shipped deck, as the examples' ground truth: their lines are read from it, so the references follow the deck
[[nodiscard]] std::string deckFile(std::string_view reference) {
    std::ifstream file(std::filesystem::path{GR4_PRESENT_DEFAULT_PRESENTATION} / reference, std::ios::binary);
    return std::string{std::istreambuf_iterator<char>{file}, {}};
}

struct Example {
    std::string                                      source; // the drawing its master shows
    std::vector<std::pair<std::string, std::string>> lines;  // its `:::animate` lines for that drawing
};

/// a slide of the shipped deck: its master and the `:::animate` lines that animate it
[[nodiscard]] Example exampleOf(std::string_view id) {
    const Document deck = parseMarkdown(deckFile("talk.md"));
    Example        example;
    bool           inside = false;
    for (const Block& block : deck.blocks) {
        if (block.kind == BlockKind::heading && block.level == 1) {
            inside = block.id == id;
        } else if (inside && block.kind == BlockKind::directive && block.info == "layout") {
            example.source = std::string{block.field("source")};
        } else if (inside && block.kind == BlockKind::directive && block.info == "animate" && block.field("source").empty()) {
            example.lines.insert(example.lines.end(), block.fields.begin(), block.fields.end());
        }
    }
    return example;
}

constexpr int kReferenceWide = 320;

/// a frame of an example, over white, compared with its reference (recorded with GR4_PRESENT_UPDATE_REFERENCES=1)
void expectMatchesReference(lunasvg::Bitmap& frame, const std::string& name) {
    const RasterImage           pixels    = rgbaOf(frame);
    const std::filesystem::path captured  = std::filesystem::path{GR4_PRESENT_BUILD_DIRECTORY} / "captures" / (name + ".png");
    const std::filesystem::path reference = std::filesystem::path{GR4_PRESENT_REFERENCE_DIRECTORY} / (name + ".png");
    std::filesystem::create_directories(captured.parent_path());
    expect(fatal(test::writePng(captured, pixels.rgba, static_cast<int>(pixels.width), static_cast<int>(pixels.height))));
    if (test::updatingReferences()) {
        std::filesystem::copy_file(captured, reference, std::filesystem::copy_options::overwrite_existing);
        return;
    }
    const test::ComparisonResult result = test::compareScreenshot(captured, reference);
    expect(result.matches) << name << result.message;
}

[[nodiscard]] lunasvg::Bitmap whiteFrame(const lunasvg::Document& document) {
    const int       tall = std::max(1, static_cast<int>(std::lround(kReferenceWide * document.height() / document.width())));
    lunasvg::Bitmap frame(kReferenceWide, tall);
    frame.clear(0xFFFFFFFF);
    return frame;
}

/// a timeline example played to `seconds` after its slide arrived, step 0, over white
[[nodiscard]] lunasvg::Bitmap timelineFrameOf(std::string_view id, float seconds) {
    const Example     example  = exampleOf(id);
    const std::string text     = deckFile(example.source);
    auto              timeline = timelineOf(text, {}, planOf(example.lines));
    expect(fatal(timeline.has_value())) << id;
    std::ignore           = applyTimeline(*timeline, 1.0f, playedFor(seconds));
    lunasvg::Bitmap frame = whiteFrame(*timeline->document);
    renderInto(frame, std::vector<lunasvg::Element>{timeline->document->documentElement()}, outerFor(*timeline->document, static_cast<std::uint32_t>(frame.width()), static_cast<std::uint32_t>(frame.height())));
    return frame;
}

/// a slide's drawing morphing into `step` from the step before, hidden as the viewer hides it at each, `t` of a move of
/// `seconds`: the leaving drawing's runs before half-way, the arriving one's after, the moving elements on top
[[nodiscard]] lunasvg::Bitmap stepMorphFrameOf(std::string_view slide, int step, float t, float seconds) {
    const Example       example = exampleOf(slide);
    const std::string   text    = deckFile(example.source);
    const auto          layout  = layoutOfSvg(std::span{reinterpret_cast<const std::uint8_t*>(text.data()), text.size()});
    const AnimationPlan plan    = planOf(example.lines);
    expect(fatal(layout.has_value()));
    const auto hiddenWhen = [&](int at) {
        std::vector<std::string> hidden = hiddenAt(*layout, at);
        std::ranges::move(morphSourcesHiddenAt(*layout, plan, at), std::back_inserter(hidden));
        return hidden;
    };
    auto morph = morphBetween(text, hiddenWhen(step - 1), text, hiddenWhen(step), plan);
    expect(fatal(morph.has_value())) << slide;
    applyMorph(*morph, t, seconds);
    lunasvg::Bitmap       frame = whiteFrame(*morph->from);
    const lunasvg::Matrix outer = outerFor(*morph->from, static_cast<std::uint32_t>(frame.width()), static_cast<std::uint32_t>(frame.height()));
    for (const auto& run : (t < 0.5f ? morph->fromLayers : morph->toLayers).runs) {
        renderInto(frame, run, outer);
    }
    renderInto(frame, morph->fromLayers.units, outer);
    return frame;
}

using Rgb = std::array<int, 3>;

constexpr int kColourTolerance = 12; // per channel: anti-aliasing at a shape's edge, and the rounding of the linear-light mix

/// lunasvg draws premultiplied BGRA; over white every pixel is opaque
[[nodiscard]] Rgb colourAt(const lunasvg::Bitmap& frame, int x, int y) {
    const std::uint8_t* pixel = frame.data() + y * frame.stride() + x * 4;
    return {pixel[2], pixel[1], pixel[0]};
}

[[nodiscard]] int largestChannelGap(const Rgb& a, const Rgb& b) { return std::max({std::abs(a[0] - b[0]), std::abs(a[1] - b[1]), std::abs(a[2] - b[2])}); }

/// the box, in pixels, of what is not white; `right` and `bottom` are the last pixel drawn on
struct InkBox {
    int               left = std::numeric_limits<int>::max(), top = std::numeric_limits<int>::max(), right = -1, bottom = -1;
    [[nodiscard]] int width() const noexcept { return right - left + 1; }
    [[nodiscard]] int height() const noexcept { return bottom - top + 1; }
};

constexpr int kInkTolerance = 8; // a channel this far from white is ink; anti-aliased edges that faint are not

template<typename Matches>
[[nodiscard]] InkBox boxOf(const lunasvg::Bitmap& frame, Matches&& matches) {
    InkBox box;
    for (int y = 0; y < frame.height(); ++y) {
        for (int x = 0; x < frame.width(); ++x) {
            if (matches(colourAt(frame, x, y))) {
                box = {std::min(box.left, x), std::min(box.top, y), std::max(box.right, x), std::max(box.bottom, y)};
            }
        }
    }
    return box;
}

[[nodiscard]] InkBox inkBoxOf(const lunasvg::Bitmap& frame) {
    return boxOf(frame, [](const Rgb& pixel) { return largestChannelGap(pixel, {255, 255, 255}) > kInkTolerance; });
}

/// the box of the pixels within `kColourTolerance` of one fill
[[nodiscard]] InkBox boxOfColour(const lunasvg::Bitmap& frame, const Rgb& fill) {
    return boxOf(frame, [&](const Rgb& pixel) { return largestChannelGap(pixel, fill) <= kColourTolerance; });
}

/// the mean colour of the `size` x `size` pixels around (x, y)
[[nodiscard]] Rgb meanColourAround(const lunasvg::Bitmap& frame, int x, int y, int size) {
    std::array<int, 3> sum{};
    for (int row = y - size / 2; row <= y + size / 2; ++row) {
        for (int column = x - size / 2; column <= x + size / 2; ++column) {
            const Rgb pixel = colourAt(frame, column, row);
            for (std::size_t channel = 0UZ; channel < 3UZ; ++channel) {
                sum[channel] += pixel[channel];
            }
        }
    }
    return {sum[0] / (size * size), sum[1] / (size * size), sum[2] / (size * size)};
}

/// two sRGB fills mixed half and half in linear light, as a morph mixes colour
[[nodiscard]] Rgb halfMixOf(const Rgb& a, const Rgb& b) {
    const auto linear = [](int channel) {
        const double c = channel / 255.0;
        return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
    };
    const auto srgb = [](double value) { return static_cast<int>(std::lround(255.0 * (value <= 0.0031308 ? value * 12.92 : 1.055 * std::pow(value, 1.0 / 2.4) - 0.055))); };
    return {srgb(0.5 * (linear(a[0]) + linear(b[0]))), srgb(0.5 * (linear(a[1]) + linear(b[1]))), srgb(0.5 * (linear(a[2]) + linear(b[2])))};
}

/// where a point of the chain's drawing (user units) falls in a frame of `kReferenceWide` pixels
struct ChainView {
    static constexpr double     kViewLeft = -386.6, kViewTop = -193.8, kViewWide = 1163.6;
    [[nodiscard]] static int    column(double x) { return static_cast<int>(std::lround((x - kViewLeft) * kReferenceWide / kViewWide)); }
    [[nodiscard]] static int    row(double y) { return static_cast<int>(std::lround((y - kViewTop) * kReferenceWide / kViewWide)); }
    [[nodiscard]] static double pixelsOf(double units) { return units * kReferenceWide / kViewWide; }
};

// the car's drawing is 1600 wide, shown 320 wide; its body spans x 600..1010 on arrival
constexpr double kCarPixelsPerUnit  = 0.2;
constexpr double kCarBodyLeft       = 600.0;
constexpr double kCarStartOffset    = 900.0; // `move 900 0 -> 0 0 dur=3 ease=out(3)`
constexpr double kCarMoveSeconds    = 3.0;
constexpr int    kPositionTolerance = 4; // pixels: the body rocks about 1 degree and anti-aliasing blurs its edge
constexpr Rgb    kCarBody{0xd0, 0x40, 0x2a};
constexpr Rgb    kNearTrunk{0x6b, 0x4f, 0x3a};

} // namespace

const suite<"SvgAnimation: the deck's examples at fixed times"> examples = [] {
    "E3: the car on its way in, as a picture (the one smoke image)"_test = [] {
        lunasvg::Bitmap frame = timelineFrameOf("svg-car", 1.0f);
        expectMatchesReference(frame, std::format("anim-{}-{:.1f}s", "svg-car", 1.0f));
    };

    "E3: the car rides in from the right, easing out, and has arrived by the end of its move"_test = [] {
        const auto   leftOfBodyAt = [&](float seconds) { return boxOfColour(timelineFrameOf("svg-car", seconds), kCarBody).left; };
        const double eased        = 1.0 - std::pow(1.0 - 1.0 / kCarMoveSeconds, 3.0); // ease=out(3) a third of the way
        expect(approx(leftOfBodyAt(1.0f), kCarPixelsPerUnit * (kCarBodyLeft + kCarStartOffset * (1.0 - eased)), kPositionTolerance)) << "a third of the way, still to the right";
        expect(approx(leftOfBodyAt(4.0f), kCarPixelsPerUnit * kCarBodyLeft, kPositionTolerance)) << "arrived, at its place in the drawing";
    };

    "E3: the near trees scroll by their distance a period and are, at 4 s, where the loop has taken them"_test = [] {
        constexpr double      kScrollUnits   = -1600.0; // `loop trees-near: scroll -1600 6`
        constexpr double      kScrollSeconds = 6.0;
        constexpr double      kTreeSpacing   = 320.0;
        constexpr double      kFirstTree     = 160.0;
        constexpr double      kTrunkRowUnits = 630.0; // below the crowns, above the road
        constexpr double      kSeconds       = 4.0;
        const double          shifted        = std::fmod(kFirstTree - kScrollUnits * kSeconds / kScrollSeconds, kTreeSpacing);
        const double          firstTreeUnits = shifted < 0.0 ? shifted + kTreeSpacing : shifted;
        const lunasvg::Bitmap frame          = timelineFrameOf("svg-car", static_cast<float>(kSeconds));
        const int             row            = static_cast<int>(std::lround(kCarPixelsPerUnit * kTrunkRowUnits));
        int                   first          = frame.width();
        int                   last           = -1;
        for (int x = 0; x < frame.width(); ++x) {
            if (largestChannelGap(colourAt(frame, x, row), kNearTrunk) <= kColourTolerance) {
                first = std::min(first, x);
                last  = first == x or last + 1 == x ? x : last; // the leftmost run only
            }
        }
        expect(fatal(lt(first, frame.width()))) << "no trunk on the row";
        expect(approx(0.5 * (first + last + 1), kCarPixelsPerUnit * firstTreeUnits, 2.0)) << "the leftmost trunk's centre";
        expect(gt(std::abs(0.5 * (first + last + 1) - kCarPixelsPerUnit * kFirstTree), 5.0)) << "and not where it rests";
    };

    "the FAIR chain, circle to square half-way: the outline between the two, the fill mixed in linear light"_test = [] {
        const lunasvg::Bitmap frame = stepMorphFrameOf("svg-chain", 1, 0.5f, 1.0f);
        const InkBox          box   = inkBoxOf(frame);
        expect(approx(box.width(), ChainView::pixelsOf(0.5 * (192.0 + 164.0)), kPositionTolerance)) << "between the circle's 192 and the square's 164 wide";
        expect(approx(box.height(), ChainView::pixelsOf(0.5 * (192.0 + 164.0)), kPositionTolerance));
        expect(le(largestChannelGap(meanColourAround(frame, ChainView::column(230.0), ChainView::row(140.0), 5), halfMixOf({0x26, 0x8b, 0xd2}, {0x85, 0x99, 0x00})), kColourTolerance));
    };

    "the FAIR chain, square to heart half-way: the outline between the two, the fill mixed in linear light"_test = [] {
        const lunasvg::Bitmap frame = stepMorphFrameOf("svg-chain", 2, 0.5f, 1.0f);
        const InkBox          box   = inkBoxOf(frame);
        expect(approx(box.width(), ChainView::pixelsOf(0.5 * (164.0 + 204.0)), kPositionTolerance)) << "between the square's 164 and the heart's 204 wide";
        expect(approx(box.height(), ChainView::pixelsOf(0.5 * (164.0 + 178.0)), kPositionTolerance)) << "between the square's 164 and the heart's 178 high";
        expect(le(largestChannelGap(meanColourAround(frame, ChainView::column(230.0), ChainView::row(140.0), 5), halfMixOf({0x85, 0x99, 0x00}, {0xd0, 0x40, 0x2a})), kColourTolerance));
    };

    "the FAIR chain, heart to the logo's arc half-way: the fill mixed toward the arc's, and the letters, which have no partner, only once the arriving drawing takes over"_test = [] {
        constexpr double      kStemX = 75.0; // the F's stem, which only the logo has
        constexpr double      kStemY = 180.0;
        constexpr Rgb         kLetterGrey{0xaa, 0xb4, 0xbf};
        const lunasvg::Bitmap before = stepMorphFrameOf("svg-chain", 3, 0.25f, 1.0f);
        const lunasvg::Bitmap half   = stepMorphFrameOf("svg-chain", 3, 0.5f, 1.0f);
        expect(le(largestChannelGap(meanColourAround(half, ChainView::column(230.0), ChainView::row(140.0), 1), halfMixOf({0xd0, 0x40, 0x2a}, {0xfd, 0xb3, 0x42})), kColourTolerance));
        expect(eq(largestChannelGap(colourAt(before, ChainView::column(kStemX), ChainView::row(kStemY)), {255, 255, 255}), 0)) << "no letter before half-way";
        expect(le(largestChannelGap(colourAt(half, ChainView::column(kStemX), ChainView::row(kStemY)), kLetterGrey), kColourTolerance)) << "the letters are there from half-way";
    };
};

int main() { return boost::ut::cfg<>.run({.report_errors = true}) ? 1 : 0; }
