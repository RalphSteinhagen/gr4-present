#include "SvgAnimation.hpp"

#include "SvgImage.hpp"
#include <gr4-present/Noinline.hpp>

#include <plutovg.h>

#include <algorithm>
#include <array>
#include <bitset>
#include <charconv>
#include <cmath>
#include <expected>
#include <format>
#include <limits>
#include <numbers>
#include <numeric>
#include <ranges>
#include <string_view>

namespace gr::present {

namespace {

/// the note's text is built only where it is told
template<typename... Args>
GR4_PRESENT_NOINLINE void noteTo(std::vector<std::string>& notes, std::format_string<Args...> text, Args&&... args) {
    notes.push_back(std::format(text, std::forward<Args>(args)...));
}

template<typename... Args>
GR4_PRESENT_NOINLINE void noteOnceTo(std::vector<std::string>& notes, std::format_string<Args...> text, Args&&... args) {
    if (std::string note = std::format(text, std::forward<Args>(args)...); !std::ranges::contains(notes, note)) {
        notes.push_back(std::move(note));
    }
}

[[nodiscard]] std::vector<lunasvg::Element> childElementsOf(const lunasvg::Element& parent) {
    std::vector<lunasvg::Element> elements;
    for (const lunasvg::Node& child : parent.children()) {
        if (child.isElement()) {
            elements.push_back(child.toElement());
        }
    }
    return elements;
}

/// what `Element::render` of a descendant would not apply: an ancestor's opacity, clip path, mask or filter, and its
/// `display` (a hidden group or Inkscape layer, which hides what it holds only when it is drawn itself)
[[nodiscard]] bool carriesGroupEffect(const lunasvg::Element& element) {
    constexpr std::array<std::string_view, 5UZ> kGroupEffects{"opacity", "clip-path", "mask", "filter", "display"};
    return std::ranges::any_of(kGroupEffects, [&element](std::string_view name) { return element.hasAttribute(std::string{name}); }) || element.getAttribute("style").contains("display");
}

[[nodiscard]] bool isAncestorOf(const lunasvg::Element& ancestor, lunasvg::Element element) {
    for (element = element.parentElement(); !element.isNull(); element = element.parentElement()) {
        if (element == ancestor) {
            return true;
        }
    }
    return false;
}

} // namespace

SvgLayers layersOf(const lunasvg::Document& document, std::span<const std::string> animatedIds) {
    const lunasvg::Element        root = document.documentElement();
    SvgLayers                     layers;
    std::vector<lunasvg::Element> promoted;
    for (const std::string& id : animatedIds) {
        lunasvg::Element element = document.getElementById(id);
        if (element.isNull()) {
            layers.missingIds.push_back(id);
            continue;
        }
        lunasvg::Element unit = element;
        for (lunasvg::Element above = element.parentElement(); !above.isNull() && above != root; above = above.parentElement()) {
            if (carriesGroupEffect(above)) {
                unit = above;
            }
        }
        promoted.push_back(unit);
    }
    // a unit inside another is drawn by it
    const std::vector<lunasvg::Element> named = promoted;
    std::erase_if(promoted, [&named](const lunasvg::Element& unit) { return std::ranges::any_of(named, [&unit](const lunasvg::Element& other) { return isAncestorOf(other, unit); }); });

    layers.runs.emplace_back();
    const auto isUnit     = [&promoted](const lunasvg::Element& element) { return std::ranges::contains(promoted, element); };
    const auto holdsAUnit = [&promoted](const lunasvg::Element& ancestor) { return std::ranges::any_of(promoted, [&ancestor](const lunasvg::Element& unit) { return isAncestorOf(ancestor, unit); }); };
    const auto visit      = [&](this const auto& self, const lunasvg::Element& element) -> void {
        if (isUnit(element)) {
            if (!std::ranges::contains(layers.units, element)) { // a unit named twice is drawn once
                layers.units.push_back(element);
                layers.runs.emplace_back();
            }
        } else if (holdsAUnit(element)) {
            for (const lunasvg::Element& child : childElementsOf(element)) {
                self(child);
            }
        } else {
            layers.runs.back().push_back(element);
        }
    };
    if (promoted.empty()) {
        layers.runs.back().push_back(root);
        return layers;
    }
    for (const lunasvg::Element& child : childElementsOf(root)) {
        visit(child);
    }
    return layers;
}

SvgStack stackOf(const SvgLayers& layers, const std::vector<bool>& settled) {
    SvgStack stack{.statics = {layers.runs.empty() ? std::vector<lunasvg::Element>{} : layers.runs.front()}, .moving = {}};
    for (std::size_t index = 0UZ; index < layers.units.size(); ++index) {
        const std::vector<lunasvg::Element>& after = layers.runs[index + 1UZ];
        if (index < settled.size() && settled[index]) {
            stack.statics.back().push_back(layers.units[index]);
            stack.statics.back().insert(stack.statics.back().end(), after.begin(), after.end());
        } else if (!stack.moving.empty() && stack.statics.back().empty()) {
            stack.moving.back().push_back(layers.units[index]);
            stack.statics.back() = after;
        } else {
            stack.moving.push_back({layers.units[index]});
            stack.statics.push_back(after);
        }
    }
    return stack;
}

lunasvg::Matrix outerFor(const lunasvg::Document& document, std::uint32_t width, std::uint32_t height) { return lunasvg::Matrix::scaled(static_cast<float>(width) / document.width(), static_cast<float>(height) / document.height()); }

PixelBox pixelBoxOf(std::span<const lunasvg::Element> elements, const lunasvg::Matrix& outer, std::uint32_t width, std::uint32_t height) {
    constexpr float kAntialiasMargin = 2.0f;
    float           left             = std::numeric_limits<float>::max();
    float           top              = std::numeric_limits<float>::max();
    float           right            = std::numeric_limits<float>::lowest();
    float           bottom           = std::numeric_limits<float>::lowest();
    for (const lunasvg::Element& element : elements) {
        const lunasvg::Box box = element.getGlobalBoundingBox();
        if (box.w <= 0.0f && box.h <= 0.0f) {
            continue;
        }
        for (const auto& [x, y] : {std::pair{box.x, box.y}, std::pair{box.x + box.w, box.y}, std::pair{box.x, box.y + box.h}, std::pair{box.x + box.w, box.y + box.h}}) {
            const float px = outer.a * x + outer.c * y + outer.e;
            const float py = outer.b * x + outer.d * y + outer.f;
            left           = std::min(left, px);
            top            = std::min(top, py);
            right          = std::max(right, px);
            bottom         = std::max(bottom, py);
        }
    }
    const float lowX  = std::clamp(std::floor(left - kAntialiasMargin), 0.0f, static_cast<float>(width));
    const float lowY  = std::clamp(std::floor(top - kAntialiasMargin), 0.0f, static_cast<float>(height));
    const float highX = std::clamp(std::ceil(right + kAntialiasMargin), 0.0f, static_cast<float>(width));
    const float highY = std::clamp(std::ceil(bottom + kAntialiasMargin), 0.0f, static_cast<float>(height));
    if (highX <= lowX || highY <= lowY) {
        return {};
    }
    return PixelBox{.x = static_cast<std::uint32_t>(lowX), .y = static_cast<std::uint32_t>(lowY), .width = static_cast<std::uint32_t>(highX - lowX), .height = static_cast<std::uint32_t>(highY - lowY)};
}

void renderInto(lunasvg::Bitmap& bitmap, std::span<const lunasvg::Element> elements, const lunasvg::Matrix& outer) {
    for (const lunasvg::Element& element : elements) {
        const lunasvg::Element parent = element.parentElement();
        element.render(bitmap, parent.isNull() ? outer : outer * parent.getGlobalMatrix()); // lunasvg: `a * b` applies b first
    }
}

Affine affineOf(const lunasvg::Matrix& matrix) noexcept { return Affine{.a = matrix.a, .b = matrix.b, .c = matrix.c, .d = matrix.d, .e = matrix.e, .f = matrix.f}; }

namespace {

constexpr std::array<std::string_view, 7UZ> kOutlineShapes{"path", "rect", "circle", "ellipse", "line", "polyline", "polygon"};
constexpr std::array<std::string_view, 9UZ> kDefinitions{"defs", "clipPath", "mask", "symbol", "marker", "pattern", "linearGradient", "radialGradient", "filter"};
constexpr std::array<std::string_view, 2UZ> kPaints{"fill", "stroke"};
constexpr std::array<std::string_view, 5UZ> kInherited{"fill", "stroke", "fill-opacity", "stroke-opacity", "stroke-width"};

struct NumberProperty {
    std::string_view name;
    float            initial;
};
constexpr std::array<NumberProperty, 4UZ> kNumbers{NumberProperty{"opacity", 1.0f}, NumberProperty{"fill-opacity", 1.0f}, NumberProperty{"stroke-opacity", 1.0f}, NumberProperty{"stroke-width", 1.0f}};
constexpr std::array<NumberProperty, 4UZ> kImageBox{NumberProperty{"x", 0.0f}, NumberProperty{"y", 0.0f}, NumberProperty{"width", 0.0f}, NumberProperty{"height", 0.0f}};

[[nodiscard]] lunasvg::Matrix matrixOf(const Affine& affine) noexcept { return lunasvg::Matrix{affine.a, affine.b, affine.c, affine.d, affine.e, affine.f}; }

[[nodiscard]] bool near(const Affine& x, const Affine& y) noexcept {
    constexpr float kSame = 1e-4f;
    return std::abs(x.a - y.a) < kSame && std::abs(x.b - y.b) < kSame && std::abs(x.c - y.c) < kSame && std::abs(x.d - y.d) < kSame && std::abs(x.e - y.e) < kSame && std::abs(x.f - y.f) < kSame;
}

struct Written {
    std::string_view        text;
    std::vector<SvgElement> elements;

    [[nodiscard]] std::string_view startTagOf(const SvgElement& element) const { return text.substr(element.begin + 1UZ, element.startTagEnd - element.begin - 2UZ); }
    [[nodiscard]] std::string_view markupOf(const SvgElement& element) const { return text.substr(element.begin, element.end - element.begin); }
    [[nodiscard]] std::string_view contentOf(const SvgElement& element) const { return text.substr(element.startTagEnd, element.end > element.startTagEnd ? element.end - element.startTagEnd : 0UZ); }

    [[nodiscard]] const SvgElement* withId(std::string_view id) const {
        const auto found = std::ranges::find(elements, id, &SvgElement::id);
        return found == elements.end() ? nullptr : &*found;
    }

    [[nodiscard]] bool insideDefinitions(const SvgElement& element) const {
        for (std::size_t at = element.parent; at != SvgElement::kNoParent; at = elements[at].parent) {
            if (std::ranges::contains(kDefinitions, elements[at].name)) {
                return true;
            }
        }
        return false;
    }

    /// the clip path or mask a shape outlines, which is not drawn itself: what is drawn through it is what re-renders;
    /// null otherwise, and for a shape inside any other definition
    [[nodiscard]] const SvgElement* cutterOf(const SvgElement& element) const {
        const SvgElement* cutter = nullptr;
        for (std::size_t at = element.parent; at != SvgElement::kNoParent; at = elements[at].parent) {
            const std::string_view name = elements[at].name;
            if (name == "clipPath" || name == "mask") {
                if (cutter == nullptr) {
                    cutter = &elements[at];
                }
            } else if (name != "defs" && std::ranges::contains(kDefinitions, name)) {
                return nullptr;
            }
        }
        return cutter;
    }

    /// lunasvg builds a `<use>`'s copy of `element` or what holds it once, so the copy could not follow
    [[nodiscard]] bool copiedByUse(const SvgElement& element) const {
        for (const SvgElement& use : elements | std::views::filter([](const SvgElement& candidate) { return candidate.name == "use"; })) {
            const std::string target = svgPropertyOf(startTagOf(use), "href").or_else([&] { return svgPropertyOf(startTagOf(use), "xlink:href"); }).value_or("");
            for (const SvgElement* at = &element; !target.empty();) {
                if (!at->id.empty() && target == "#" + at->id) {
                    return true;
                }
                if (at->parent == SvgElement::kNoParent) {
                    break;
                }
                at = &elements[at->parent];
            }
        }
        return false;
    }

    /// the ids of the elements drawn through `cutter` (`clip-path="url(#…)"`, `mask="url(#…)"`)
    [[nodiscard]] std::vector<std::string> cutBy(const SvgElement& cutter) const {
        const std::string        reference = std::format("url(#{})", cutter.id);
        std::vector<std::string> ids;
        for (const SvgElement& element : elements) {
            if (&element != &cutter && startTagOf(element).contains(reference)) {
                ids.push_back(element.id);
            }
        }
        return ids;
    }

    /// as drawn: the element's own value, else for an inherited property the nearest ancestor's
    [[nodiscard]] std::optional<std::string> propertyOf(const SvgElement& element, std::string_view property) const {
        for (const SvgElement* at = &element;;) {
            if (std::optional<std::string> value = svgPropertyOf(startTagOf(*at), property); value.has_value() && *value != "inherit") {
                return value;
            }
            if (at->parent == SvgElement::kNoParent || !std::ranges::contains(kInherited, property)) {
                return std::nullopt;
            }
            at = &elements[at->parent];
        }
    }
};

[[nodiscard]] bool drawable(std::string_view name) { return std::ranges::contains(kOutlineShapes, name) || name == "image" || name == "text"; }

/// a paint as a colour, `none` as transparent; a paint server or `currentColor` is no colour a tween can reach
[[nodiscard]] std::optional<Colour> colourOf(std::string_view paint) {
    if (paint == "none" || paint == "transparent") {
        return Colour{.r = 0.0f, .g = 0.0f, .b = 0.0f, .a = 0.0f};
    }
    plutovg_color_t colour{};
    if (paint.starts_with("url(") || paint == "currentColor" || plutovg_color_parse(&colour, paint.data(), static_cast<int>(paint.size())) <= 0) {
        return std::nullopt;
    }
    return Colour{.r = colour.r, .g = colour.g, .b = colour.b, .a = colour.a};
}

[[nodiscard]] float numberOf(const std::optional<std::string>& text, float initial) {
    float value = initial;
    if (text.has_value()) {
        std::from_chars(text->data(), text->data() + text->size(), value);
    }
    return value;
}

[[nodiscard]] std::unique_ptr<lunasvg::Document> loaded(std::string_view text) { return lunasvg::Document::loadFromData(text.data(), text.size()); }

/// alpha left out: SVG carries it in an opacity property
[[nodiscard]] std::string hexOf(const Colour& colour) {
    const auto channel = [](float value) { return static_cast<int>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f)); };
    return std::format("#{:02x}{:02x}{:02x}", channel(colour.r), channel(colour.g), channel(colour.b));
}

/// the colour's alpha goes into `<paint>-opacity`, times `ownOpacity`
void writePaint(lunasvg::Element element, std::string_view paint, const Colour& colour, float ownOpacity) {
    element.setAttribute(std::string{paint}, hexOf(colour));
    element.setAttribute(std::format("{}-opacity", paint), std::format("{}", colour.a * ownOpacity));
}

/// what `vertices` draw left of `fraction` of their x extent, as path data: each line up to where it crosses that x
[[nodiscard]] std::string revealedPathData(std::span<const Ring> vertices, float fraction) {
    const auto [left, right] = std::ranges::minmax(vertices | std::views::transform(&Ring::points) | std::views::join | std::views::transform(&Point::x));
    const float       cut    = std::lerp(left, right, fraction);
    std::vector<Ring> shown;
    for (const Ring& line : vertices) {
        Ring part{.points = {}, .closed = false};
        for (std::size_t at = 0UZ; at < line.points.size(); ++at) {
            const Point point = line.points[at];
            if (point.x <= cut) {
                part.points.push_back(point);
                continue;
            }
            if (at > 0UZ && line.points[at - 1UZ].x < cut) {
                const Point before = line.points[at - 1UZ];
                part.points.push_back(Point{.x = cut, .y = std::lerp(before.y, point.y, (cut - before.x) / (point.x - before.x))});
            }
            break;
        }
        if (part.points.size() >= 2UZ) {
            shown.push_back(std::move(part));
        }
    }
    return shown.empty() ? std::string{"M0 0"} : pathDataOf(shown);
}

[[nodiscard]] std::string transformOf(const lunasvg::Matrix& matrix) { return std::format("matrix({} {} {} {} {} {})", matrix.a, matrix.b, matrix.c, matrix.d, matrix.e, matrix.f); }

[[nodiscard]] bool namedBy(std::span<const std::string> globs, std::string_view id) {
    return std::ranges::any_of(globs, [id](const std::string& glob) { return globMatches(glob, id); });
}

/// set by the first stagger that `names` an element: its rank in document order among those it names, or by the
/// distance of its centre from the stagger's `from=` point, which `toCentres` maps to the centres' units
[[nodiscard]] std::vector<float> staggerDelays(std::ranges::input_range auto&& staggers, std::span<const Point> centres, const Affine& toCentres, auto&& names) {
    std::vector<float> delays(centres.size(), 0.0f);
    std::vector<bool>  staggered(centres.size(), false);
    for (const AnimationPlan::Stagger& stagger : staggers) {
        std::vector<std::size_t> members = std::views::iota(0UZ, centres.size()) | std::views::filter([&](std::size_t index) { return !staggered[index] && names(stagger.ids, index); }) | std::ranges::to<std::vector>();
        if (stagger.from.has_value()) {
            const Point from = mapped(toCentres, *stagger.from);
            std::ranges::stable_sort(members, {}, [&](std::size_t index) { return distance(from, centres[index]); });
        }
        for (std::size_t rank = 0UZ; rank < members.size(); ++rank) {
            delays[members[rank]]    = static_cast<float>(rank) * stagger.seconds;
            staggered[members[rank]] = true;
        }
    }
    return delays;
}

constexpr std::size_t kWayLeastPoints   = 16UZ;
constexpr std::size_t kWayMostPoints    = 2048UZ;
constexpr float       kWavePointSpacing = 2.0f; // in the drawing's units: a wave bends between its points
constexpr std::size_t kWaveMostPoints   = 1024UZ;

/// a point per `spacing` of `length`, within the limits
[[nodiscard]] std::size_t pointsFor(float length, float spacing, std::size_t most) { return std::clamp(static_cast<std::size_t>(std::ceil(length / spacing)), kWayLeastPoints, most); }

/// the first sub-path of `pathId`, placed as in `document` then mapped by `toUnits`, a point per unit of its placed length,
/// spaced evenly in the path's own units: a circle drawn squashed into a ring in perspective is circled as the ring is
[[nodiscard]] std::optional<Ring> wayAlong(const Written& written, const lunasvg::Document& document, const std::string& pathId, const Affine& toUnits) {
    const SvgElement* path    = written.withId(pathId);
    const auto        outline = path == nullptr ? std::vector<CubicPath>{} : cubicOutlineOf(written.startTagOf(*path));
    if (outline.empty()) {
        return std::nullopt;
    }
    const Affine placed      = composed(toUnits, affineOf(document.getElementById(pathId).getGlobalMatrix()));
    CubicPath    placedFirst = outline.front();
    for (Point& point : placedFirst.points) {
        point = mapped(placed, point);
    }
    Ring way = resampled(outline.front(), pointsFor(lengthOf(placedFirst), 1.0f, kWayMostPoints));
    for (Point& point : way.points) {
        point = mapped(placed, point);
    }
    return way;
}

} // namespace

std::optional<SvgMorph> morphBetween(std::string_view fromText, std::span<const std::string> fromHidden, std::string_view toText, std::span<const std::string> toHidden, const AnimationPlan& plan) {
    const Written fromWritten{.text = fromText, .elements = svgElementsOf(fromText)};
    const Written toWritten{.text = toText, .elements = svgElementsOf(toText)};
    const auto    fromAsWritten = loaded(fromText);
    SvgMorph      morph{.from = {}, .to = loaded(toText), .fromLayers = {}, .toLayers = {}, .pairs = {}, .notes = {}};
    if (!fromAsWritten || !morph.to) [[unlikely]] {
        return std::nullopt;
    }
    if (fromAsWritten->width() != morph.to->width() || fromAsWritten->height() != morph.to->height() || !near(affineOf(fromAsWritten->documentElement().getLocalMatrix()), affineOf(morph.to->documentElement().getLocalMatrix()))) [[unlikely]] {
        return std::nullopt;
    }

    // an area (`data-present`) never moves
    const auto movable = [](const Written& written, const SvgElement& element, std::span<const std::string> hidden) {
        const bool placed = !written.insideDefinitions(element) || (std::ranges::contains(kOutlineShapes, element.name) && written.cutterOf(element) != nullptr);
        return !element.id.empty() && element.kind.empty() && drawable(element.name) && !std::ranges::contains(hidden, element.id) && placed;
    };
    struct Candidate {
        const SvgElement* from;
        const SvgElement* to;
        SvgMorph::Kind    kind = SvgMorph::Kind::outline;
        MorphOptions      options;
    };
    std::vector<Candidate>   candidates;
    std::vector<std::string> outlineIds;
    const auto               taken        = [&candidates](const SvgElement& element, bool leaving) { return std::ranges::any_of(candidates, [&](const Candidate& candidate) { return (leaving ? candidate.from : candidate.to) == &element; }); };
    std::size_t              refusedPairs = 0UZ;
    const auto               add          = [&](const SvgElement& here, const SvgElement& there, const MorphOptions& options) {
        if (fromWritten.copiedByUse(here) || toWritten.copiedByUse(there)) [[unlikely]] {
            return;
        }
        const bool outlines = std::ranges::contains(kOutlineShapes, here.name) && std::ranges::contains(kOutlineShapes, there.name);
        const bool boxes    = here.name == there.name && (here.name == "image" || (here.name == "text" && fromWritten.contentOf(here) == toWritten.contentOf(there)));
        if (!outlines && !boxes) [[unlikely]] {
            return;
        }
        if (candidates.size() >= kMostMorphPairs) [[unlikely]] {
            ++refusedPairs;
            return;
        }
        candidates.push_back({.from = &here, .to = &there, .kind = outlines ? SvgMorph::Kind::outline : SvgMorph::Kind::box, .options = options});
        if (outlines && here.name != "path") {
            outlineIds.push_back(here.id);
        }
    };
    // a `morph` line pairs the n-th element its first glob matches with the n-th its second matches, in document order
    for (const AnimationPlan::Morph& line : plan.morphs) {
        const auto matching = [&](const Written& written, std::span<const std::string> hidden, const std::string& glob, bool leaving) {
            std::vector<const SvgElement*> found;
            for (const SvgElement& element : written.elements) {
                if (movable(written, element, hidden) && globMatches(glob, element.id) && !taken(element, leaving)) {
                    found.push_back(&element);
                }
            }
            return found;
        };
        const std::vector<const SvgElement*> leaving  = matching(fromWritten, fromHidden, line.from, true);
        const std::vector<const SvgElement*> arriving = matching(toWritten, toHidden, line.to, false);
        if (leaving.empty() || arriving.empty()) [[unlikely]] {
            noteTo(morph.notes, "`morph: {} -> {}` pairs nothing: `{}` matches no element that can move", line.from, line.to, leaving.empty() ? line.from : line.to);
        }
        for (std::size_t index = 0UZ; index < std::min(leaving.size(), arriving.size()); ++index) {
            add(*leaving[index], *arriving[index], line.options);
        }
    }
    for (const SvgElement& here : fromWritten.elements) {
        const SvgElement* there = movable(fromWritten, here, fromHidden) && !taken(here, true) ? toWritten.withId(here.id) : nullptr;
        if (there == nullptr || !movable(toWritten, *there, toHidden) || taken(*there, false)) {
            continue;
        }
        const bool moved = fromWritten.markupOf(here) != toWritten.markupOf(*there) || !near(affineOf(fromAsWritten->getElementById(here.id).getGlobalMatrix()), affineOf(morph.to->getElementById(here.id).getGlobalMatrix()));
        if (moved) {
            add(here, *there, MorphOptions{});
        }
    }

    if (refusedPairs > 0UZ) [[unlikely]] {
        noteTo(morph.notes, "{} pairs more than the {} a morph moves cross-fade", refusedPairs, kMostMorphPairs);
    }
    morph.from = loaded(outlineIds.empty() ? std::string{fromText} : withShapesAsPaths(fromText, outlineIds));
    if (!morph.from) [[unlikely]] {
        return std::nullopt;
    }
    hide(*morph.from, fromHidden);
    hide(*morph.to, toHidden);
    std::vector<std::string> leavingIds;
    std::vector<std::string> arrivingIds;
    const auto               drawnFor = [&morph](const Written& written, const SvgElement& element, std::vector<std::string>& ids) {
        if (const SvgElement* cutter = written.cutterOf(element); cutter != nullptr) {
            for (const std::string& cut : written.cutBy(*cutter)) {
                if (cut.empty()) [[unlikely]] {
                    noteTo(morph.notes, "an element cut by `{}` has no id, so it cannot follow `{}`; give it one", cutter->id, element.id);
                } else if (!std::ranges::contains(ids, cut)) {
                    ids.push_back(cut);
                }
            }
        } else if (!std::ranges::contains(ids, element.id)) {
            ids.push_back(element.id);
        }
    };
    for (const Candidate& candidate : candidates) {
        const std::string&     id      = candidate.from->id;
        lunasvg::Element       element = morph.from->getElementById(id);
        const lunasvg::Element target  = morph.to->getElementById(candidate.to->id);
        SvgMorph::Pair         pair{.id = id, .kind = candidate.kind, .element = element, .parentInverse = element.parentElement().getGlobalMatrix().inverse(), .fromGlobal = affineOf(element.getGlobalMatrix()), .toGlobal = affineOf(target.getGlobalMatrix()), .outline = {}, .fromData = {}, .toData = {}, .colours = {}, .numbers = {}};
        const lunasvg::Box     fromBox = element.getBoundingBox();
        const lunasvg::Box     toBox   = target.getBoundingBox();
        pair.fromCentre                = mapped(pair.fromGlobal, Point{.x = fromBox.x + 0.5f * fromBox.w, .y = fromBox.y + 0.5f * fromBox.h});
        pair.toCentre                  = mapped(pair.toGlobal, Point{.x = toBox.x + 0.5f * toBox.w, .y = toBox.y + 0.5f * toBox.h});
        if (candidate.kind == SvgMorph::Kind::outline) {
            const std::vector<CubicPath> here    = cubicOutlineOf(fromWritten.startTagOf(*candidate.from));
            const std::vector<CubicPath> there   = cubicOutlineOf(toWritten.startTagOf(*candidate.to));
            auto                         planned = planMorph(here, there, candidate.options);
            if (!planned) [[unlikely]] {
                continue;
            }
            pair.outline  = std::move(*planned);
            pair.fromData = pathDataOf(here);
            pair.toData   = pathDataOf(there);
        }
        for (const std::string_view paint : kPaints) {
            const std::optional<Colour> here  = colourOf(fromWritten.propertyOf(*candidate.from, paint).value_or(paint == "fill" ? "black" : "none"));
            const std::optional<Colour> there = colourOf(toWritten.propertyOf(*candidate.to, paint).value_or(paint == "fill" ? "black" : "none"));
            if (here.has_value() && there.has_value() && *here != *there) {
                // `none` takes the other end's hue, so a paint fades in or out instead of passing through black
                const Colour start = here->a == 0.0f ? Colour{.r = there->r, .g = there->g, .b = there->b, .a = 0.0f} : *here;
                const Colour end   = there->a == 0.0f ? Colour{.r = here->r, .g = here->g, .b = here->b, .a = 0.0f} : *there;
                pair.colours.push_back({std::string{paint}, {start, end}});
            }
        }
        const auto addNumbers = [&](std::span<const NumberProperty> properties) {
            for (const NumberProperty& property : properties) {
                const float here  = numberOf(fromWritten.propertyOf(*candidate.from, property.name), property.initial);
                const float there = numberOf(toWritten.propertyOf(*candidate.to, property.name), property.initial);
                // a recoloured paint carries its opacity, the same or not, or the colour's alpha would write over it
                constexpr std::string_view kOpacitySuffix = "-opacity";
                const bool                 recoloured     = property.name.ends_with(kOpacitySuffix) && std::ranges::contains(pair.colours, property.name.substr(0UZ, property.name.size() - kOpacitySuffix.size()), &std::pair<std::string, std::array<Colour, 2UZ>>::first);
                if (here != there || recoloured) {
                    pair.numbers.push_back({std::string{property.name}, {here, there}});
                }
            }
        };
        addNumbers(kNumbers);
        if (candidate.from->name == "image") {
            addNumbers(kImageBox);
        }
        drawnFor(fromWritten, *candidate.from, leavingIds);
        drawnFor(toWritten, *candidate.to, arrivingIds);
        pair.toId = candidate.to->id;
        morph.pairs.push_back(std::move(pair));
    }

    const auto               namesPair = [](std::span<const std::string> globs, const SvgMorph::Pair& pair) { return namedBy(globs, pair.id) || namedBy(globs, pair.toId); };
    const std::vector<Point> centres   = morph.pairs | std::views::transform(&SvgMorph::Pair::fromCentre) | std::ranges::to<std::vector>();
    const std::vector<float> delays    = staggerDelays(plan.staggers | std::views::filter([&plan](const AnimationPlan::Stagger& line) { return plan.shapesMorph(line.ids); }), centres, affineOf(morph.from->documentElement().getGlobalMatrix()), [&](std::span<const std::string> globs, std::size_t index) { return namesPair(globs, morph.pairs[index]); });
    for (auto&& [pair, delay] : std::views::zip(morph.pairs, delays)) {
        pair.staggerSeconds = delay;
    }
    for (const AnimationPlan::Along& along : plan.alongs | std::views::filter([&plan](const AnimationPlan::Along& line) { return plan.shapesMorph(line.ids); })) {
        const bool                arrivingHasIt = toWritten.withId(along.path) != nullptr;
        const std::optional<Ring> arc           = wayAlong(arrivingHasIt ? toWritten : fromWritten, *(arrivingHasIt ? morph.to : morph.from), along.path, Affine{});
        if (!arc.has_value()) [[unlikely]] {
            noteTo(morph.notes, "`{}` is no outline of either drawing to move along", along.path);
            continue;
        }
        for (SvgMorph::Pair& pair : morph.pairs) {
            if (namesPair(along.ids, pair)) {
                pair.way = arc;
            }
        }
    }
    morph.latestStagger = std::ranges::fold_left(morph.pairs | std::views::transform(&SvgMorph::Pair::staggerSeconds), 0.0f, std::ranges::max);
    for (SvgMorph::Pair& pair : morph.pairs) {
        for (const auto& colour : pair.colours) {
            const auto opacity = std::ranges::find(pair.numbers, colour.first + "-opacity", &std::pair<std::string, std::array<float, 2UZ>>::first);
            pair.colourOpacity.push_back(opacity == pair.numbers.end() ? SvgMorph::kNone : static_cast<std::size_t>(opacity - pair.numbers.begin()));
        }
    }
    morph.fromLayers = layersOf(*morph.from, leavingIds);
    morph.toLayers   = layersOf(*morph.to, arrivingIds);
    limitNotes(morph.notes);
    return morph;
}

std::vector<std::string> morphSourcesHiddenAt(const Layout& layout, const AnimationPlan& plan, int step) {
    std::vector<std::string> hidden;
    for (const AnimationPlan::Morph& line : plan.morphs) {
        const auto              matching = [&layout](const std::string& glob) { return layout.areas | std::views::filter([&glob](const Area& area) { return area.kind.empty() && globMatches(glob, area.id); }) | std::ranges::to<std::vector<Area>>(); };
        const std::vector<Area> sources  = matching(line.from);
        const std::vector<Area> targets  = matching(line.to);
        for (std::size_t index = 0UZ; index < std::min(sources.size(), targets.size()); ++index) {
            if (targets[index].step > sources[index].step && targets[index].step <= step) {
                hidden.push_back(sources[index].id);
            }
        }
    }
    return hidden;
}

void applyMorph(SvgMorph& morph, float t, float seconds) {
    // a stagger longer than the move is squeezed so the last pair still arrives
    const float latest  = morph.latestStagger;
    const float span    = std::max(seconds - latest, 0.25f * seconds);
    const float squeeze = latest > 0.0f ? (seconds - span) / latest : 0.0f;
    for (SvgMorph::Pair& pair : morph.pairs) {
        const float eased  = smoothstep((std::clamp(t, 0.0f, 1.0f) * seconds - pair.staggerSeconds * squeeze) / std::max(span, 1e-6f));
        Affine      global = interpolateAboutFixedPoint(pair.fromGlobal, pair.toGlobal, eased);
        if (pair.way.has_value() && pair.way->points.size() > 1UZ) {
            // the outline's chord laid onto the element's: from its start to where it was, its end to where it goes
            const Point start  = pair.way->points.front();
            const Point end    = pair.way->points.back();
            const float chord  = distance(start, end);
            const float travel = distance(pair.fromCentre, pair.toCentre);
            if (chord > 1e-3f && travel > 1e-3f) {
                const float turn     = std::atan2(pair.toCentre.y - pair.fromCentre.y, pair.toCentre.x - pair.fromCentre.x) - std::atan2(end.y - start.y, end.x - start.x);
                const Point on       = poseAlong(*pair.way, eased).at;
                const float scale    = travel / chord;
                const float x        = (on.x - start.x) * scale;
                const float y        = (on.y - start.y) * scale;
                const Point bent     = Point{.x = pair.fromCentre.x + x * std::cos(turn) - y * std::sin(turn), .y = pair.fromCentre.y + x * std::sin(turn) + y * std::cos(turn)};
                const Point straight = lerp(pair.fromCentre, pair.toCentre, eased);
                global               = composed(translation(bent.x - straight.x, bent.y - straight.y), global);
            }
        }
        pair.element.setAttribute("transform", transformOf(pair.parentInverse * matrixOf(global)));
        if (pair.outline.has_value()) {
            pair.element.setAttribute("d", eased <= 0.0f ? pair.fromData : eased >= 1.0f ? pair.toData : pathDataOf(morphAt(*pair.outline, eased)));
        }
        for (const auto& [name, ends] : pair.numbers) {
            pair.element.setAttribute(name, std::format("{}", std::lerp(ends[0], ends[1], eased)));
        }
        // a recoloured paint's opacity, written above, is written again with the colour's own alpha on it
        for (std::size_t at = 0UZ; at < pair.colours.size(); ++at) {
            const auto& [name, ends] = pair.colours[at];
            const auto opacity       = pair.colourOpacity[at];
            writePaint(pair.element, name, interpolate(ends[0], ends[1], eased), opacity == SvgMorph::kNone ? 1.0f : std::lerp(pair.numbers[opacity].second[0], pair.numbers[opacity].second[1], eased));
        }
    }
}

namespace {

/// in the drawing's units
struct Pose {
    float                 dx          = 0.0f;
    float                 dy          = 0.0f;
    float                 degrees     = 0.0f;
    std::optional<Point>  about       = {};
    float                 sx          = 1.0f;
    float                 sy          = 1.0f;
    float                 opacity     = 1.0f;
    float                 strokeWidth = 1.0f;
    std::optional<Colour> fill;
    std::optional<Colour> stroke;
    float                 r  = 0.0f;
    float                 rx = 0.0f;
    float                 ry = 0.0f;
};

/// what its lines did not write stays as written
struct TargetPose {
    Pose                                                              pose;
    std::optional<PathPose>                                           along         = {};
    bool                                                              turns         = false;
    std::optional<float>                                              drawn         = {};
    bool                                                              drawnByX      = false;
    std::bitset<std::to_underlying(AnimationPlan::Property::d) + 1UZ> propertiesSet = {};
    std::vector<float>                                                pathPoints    = {}; // x y x y … a `d` track set
};

/// each line's progress is appended to `progress`
[[nodiscard]] TargetPose poseOf(const SvgTimeline& timeline, const SvgTimeline::Target& target, float slideSeconds, std::span<const StepEntry> steps, std::vector<float>& progress) {
    using enum AnimationPlan::Property;
    const AnimationPlan& plan = timeline.plan;
    TargetPose           result{.pose = Pose{.opacity = target.opacity, .strokeWidth = target.strokeWidth, .fill = target.fill, .stroke = target.stroke, .r = target.writtenRadius, .rx = target.writtenRx, .ry = target.writtenRy}};
    Pose&                pose            = result.pose;
    Pose                 poseAtStepStart = pose;
    int                  step            = -1;
    for (const std::size_t index : target.tweenLines) {
        const AnimationPlan::Tween& tween = plan.tweens[index];
        if (tween.timing.step != step) {
            poseAtStepStart = pose;
            step            = tween.timing.step;
        }
        const float p = progressAt(tween.timing, slideSeconds, target.staggerSeconds, steps);
        progress.push_back(p);
        const auto from    = [&](std::size_t at, float otherwise) { return at < tween.from.size() ? tween.from[at] : otherwise; };
        const auto tweened = [&](float Pose::*member) { pose.*member = std::lerp(from(0UZ, poseAtStepStart.*member), tween.to[0UZ], p); };
        switch (tween.property) {
        case move:
            pose.dx = std::lerp(from(0UZ, poseAtStepStart.dx), tween.to[0UZ], p);
            pose.dy = std::lerp(from(1UZ, poseAtStepStart.dy), tween.to[1UZ], p);
            break;
        case rotate:
            pose.degrees = std::lerp(from(0UZ, poseAtStepStart.degrees), tween.to[0UZ], p);
            pose.about   = tween.to.size() == 3UZ ? std::optional{Point{.x = tween.to[1UZ], .y = tween.to[2UZ]}} : pose.about;
            break;
        case scale:
            pose.sx = std::lerp(from(0UZ, poseAtStepStart.sx), tween.to[0UZ], p);
            pose.sy = std::lerp(tween.from.empty() ? poseAtStepStart.sy : from(tween.from.size() - 1UZ, poseAtStepStart.sy), tween.to.back(), p);
            break;
        case opacity: tweened(&Pose::opacity); break;
        case strokeWidth: tweened(&Pose::strokeWidth); break;
        case r: tweened(&Pose::r); break;
        case rx: tweened(&Pose::rx); break;
        case ry: tweened(&Pose::ry); break;
        case d: continue; // refused when read: path data moves by a track
        case fill:
        case stroke: {
            const auto& [own, wanted]         = timeline.tweenColours[index];
            std::optional<Colour>&      paint = tween.property == fill ? pose.fill : pose.stroke;
            const std::optional<Colour> start = own.has_value() ? own : (tween.property == fill ? poseAtStepStart.fill : poseAtStepStart.stroke);
            if (!start.has_value() || !wanted.has_value()) {
                continue; // a paint that is no colour stays as written
            }
            paint = interpolate(*start, *wanted, p);
            break;
        }
        }
        result.propertiesSet.set(static_cast<std::size_t>(tween.property));
    }
    // a track sets its property outright, over what the tweens made of it
    for (const std::size_t index : target.trackLines) {
        const AnimationPlan::Track& track   = plan.tracks[index];
        const float                 seconds = trackSecondsAt(track, steps);
        progress.push_back(track.repeat ? seconds : std::min(seconds, track.keys.back().seconds)); // a track played out stands still
        const TrackSample                at      = trackAt(track, seconds);
        const std::size_t                next    = std::min(at.key + 1UZ, track.keys.size() - 1UZ);
        const AnimationPlan::Track::Key& here    = track.keys[at.key];
        const AnimationPlan::Track::Key& there   = track.keys[next];
        const auto                       number  = [&](std::size_t component, float otherwise) { return component < here.numbers.size() && component < there.numbers.size() ? std::lerp(here.numbers[component], there.numbers[component], at.fraction) : otherwise; };
        const auto                       tracked = [&](float Pose::*member) { pose.*member = number(0UZ, pose.*member); };
        switch (track.property) {
        case move:
            pose.dx = number(0UZ, pose.dx);
            pose.dy = number(1UZ, pose.dy);
            break;
        case rotate: pose.degrees = number(0UZ, pose.degrees); break;
        case scale:
            pose.sx = number(0UZ, pose.sx);
            pose.sy = number(1UZ, pose.sx);
            break;
        case opacity: tracked(&Pose::opacity); break;
        case strokeWidth: tracked(&Pose::strokeWidth); break;
        case r: tracked(&Pose::r); break;
        case rx: tracked(&Pose::rx); break;
        case ry: tracked(&Pose::ry); break;
        case d: result.pathPoints = std::views::iota(0UZ, here.numbers.size()) | std::views::transform([&number](std::size_t component) { return number(component, 0.0f); }) | std::ranges::to<std::vector>(); break;
        case fill:
        case stroke: {
            const std::optional<Colour>& start = timeline.trackColours[index][at.key];
            const std::optional<Colour>& end   = timeline.trackColours[index][next];
            if (!start.has_value() || !end.has_value()) {
                continue;
            }
            (track.property == fill ? pose.fill : pose.stroke) = interpolate(*start, *end, at.fraction);
            break;
        }
        }
        result.propertiesSet.set(static_cast<std::size_t>(track.property));
    }
    for (const std::size_t index : target.alongLines) {
        const float p = progressAt(plan.alongs[index].timing, slideSeconds, target.staggerSeconds, steps);
        progress.push_back(p);
        result.along = poseAlong(*timeline.alongPaths[index], p);
        result.turns = plan.alongs[index].turns;
    }
    for (const std::size_t index : target.drawLines) {
        const AnimationPlan::Draw& draw = plan.draws[index];
        result.drawn                    = progressAt(draw.timing, slideSeconds, target.staggerSeconds, steps);
        result.drawnByX                 = draw.byX;
        progress.push_back(*result.drawn);
    }
    return result;
}

} // namespace

namespace {

constexpr std::string_view kTileSuffix = "__tile";

/// a second copy of each element a `scroll` loop moves, written right after it with its ids suffixed: the layer tiles,
/// so the scroll never shows its edge
[[nodiscard]] std::string withTiles(const Written& written, const AnimationPlan& plan) {
    const auto                     scrolled = [&plan](const SvgElement& element) { return !element.id.empty() && std::ranges::any_of(plan.loops, [&element](const AnimationPlan::Loop& loop) { return loop.motion == AnimationPlan::Loop::Motion::scroll && namedBy(loop.ids, element.id); }); };
    std::vector<const SvgElement*> copied;
    for (const SvgElement& element : written.elements) {
        bool insideCopied = false;
        for (std::size_t at = element.parent; at != SvgElement::kNoParent && !insideCopied; at = written.elements[at].parent) {
            insideCopied = scrolled(written.elements[at]);
        }
        if (scrolled(element) && !insideCopied && !written.insideDefinitions(element)) {
            copied.push_back(&element);
        }
    }
    std::string text{written.text};
    for (const SvgElement* element : copied | std::views::reverse) {
        std::string copy{written.markupOf(*element)};
        for (std::size_t at = copy.find("id="); at != std::string::npos; at = copy.find("id=", at + 1UZ)) {
            const bool attribute = at > 0UZ && (copy[at - 1UZ] == ' ' || copy[at - 1UZ] == '\t' || copy[at - 1UZ] == '\n' || copy[at - 1UZ] == '\r');
            if (!attribute || at + 3UZ >= copy.size() || (copy[at + 3UZ] != '"' && copy[at + 3UZ] != '\'')) {
                continue;
            }
            const std::size_t close = copy.find(copy[at + 3UZ], at + 4UZ);
            if (close == std::string::npos) {
                break;
            }
            copy.insert(close, kTileSuffix);
        }
        text.insert(element->end, copy);
    }
    return text;
}

/// from -1 to 1, a hash of its arguments
[[nodiscard]] float noiseAt(long cell, std::size_t rank, std::uint32_t salt) noexcept {
    std::uint32_t hash = static_cast<std::uint32_t>(cell) * 0x9E3779B1U ^ static_cast<std::uint32_t>(rank) * 0x85EBCA77U ^ salt * 0xC2B2AE3DU;
    hash ^= hash >> 15U;
    hash *= 0x2C1B3C6DU;
    hash ^= hash >> 12U;
    hash *= 0x297A2D39U;
    hash ^= hash >> 15U;
    return static_cast<float>(hash) / 2147483648.0f - 1.0f;
}

} // namespace

std::expected<SvgTimeline, std::string> timelineOf(std::string_view text, std::span<const std::string> hidden, AnimationPlan plan) {
    const Written written{.text = text, .elements = svgElementsOf(text)};
    SvgTimeline   timeline{.document = loaded(withTiles(written, plan)), .drawingToDocument = {}, .layers = {}, .plan = std::move(plan), .targets = {}, .alongPaths = {}, .tweenColours = {}, .lastProgress = {}, .notes = {}};
    if (!timeline.document) [[unlikely]] {
        return std::unexpected(std::string{"a drawing lunasvg cannot read"});
    }
    hide(*timeline.document, hidden);
    timeline.drawingToDocument     = timeline.document->documentElement().getGlobalMatrix();
    const Affine         toDrawing = inverseOf(affineOf(timeline.drawingToDocument));
    const AnimationPlan& in        = timeline.plan;

    const auto noteUnmatched = [&](std::span<const std::string> globs) {
        for (const std::string& glob : globs) {
            if (std::ranges::none_of(written.elements, [&glob](const SvgElement& element) { return !element.id.empty() && globMatches(glob, element.id); })) [[unlikely]] {
                noteOnceTo(timeline.notes, "`{}` names no element of the drawing", glob);
            }
        }
    };
    const auto noteUnmatchedIn = [&noteUnmatched](auto&& lines) {
        for (const auto& line : lines) {
            noteUnmatched(line.ids);
        }
    };
    const auto notShapesMorph = [&in](const auto& line) { return !in.shapesMorph(line.ids); };
    noteUnmatchedIn(in.tweens);
    noteUnmatchedIn(in.alongs | std::views::filter(notShapesMorph));
    noteUnmatchedIn(in.draws);
    noteUnmatchedIn(in.staggers | std::views::filter(notShapesMorph));
    for (const AnimationPlan::Loop& loop : in.loops) {
        noteUnmatched(loop.ids);
        for (const std::string& name : loop.tracked | std::views::filter([](const std::string& named) { return !named.empty(); })) {
            if (std::ranges::none_of(in.tracks, [&name](const AnimationPlan::Track& track) { return track.name == name; })) [[unlikely]] {
                noteTo(timeline.notes, "`@{}` names no `track {}:` line", name, name);
            }
        }
    }
    noteUnmatchedIn(in.tracks | std::views::filter([](const AnimationPlan::Track& line) { return line.name.empty(); }));

    std::vector<std::string> unitIds;
    for (const SvgElement& element : written.elements) {
        if (element.id.empty() || !in.animates(element.id) || std::ranges::contains(hidden, element.id)) {
            continue;
        }
        const lunasvg::Element live = timeline.document->getElementById(element.id);
        if (live.isNull() || live.parentElement().isNull()) {
            continue;
        }
        if (written.copiedByUse(element)) [[unlikely]] {
            noteTo(timeline.notes, "`{}` is copied by a `<use>`, which cannot follow it: it stays as drawn", element.id);
            continue;
        }
        const std::string_view tag = written.startTagOf(element);
        SvgTimeline::Target    target{.id = element.id, .name = element.id, .element = live, .parentInverse = live.parentElement().getGlobalMatrix().inverse(), .drawn = composed(toDrawing, affineOf(live.getGlobalMatrix())), .centre = {}, .fill = {}, .stroke = {}, .writtenDashArray = {}, .writtenDashOffset = {}};
        // lunasvg's local matrix is the written `transform` after the element's own (`<use x y>`, a nested view box)
        plutovg_matrix_t ownTransform{};
        plutovg_matrix_init_identity(&ownTransform);
        if (const std::optional<std::string> transform = svgPropertyOf(tag, "transform"); transform.has_value()) {
            plutovg_matrix_parse(&ownTransform, transform->data(), static_cast<int>(transform->size()));
        }
        target.unOwn                         = (matrixOf(Affine{.a = ownTransform.a, .b = ownTransform.b, .c = ownTransform.c, .d = ownTransform.d, .e = ownTransform.e, .f = ownTransform.f}).inverse() * live.getLocalMatrix()).inverse();
        const lunasvg::Box box               = live.getBoundingBox();
        target.centre                        = mapped(target.drawn, Point{.x = box.x + 0.5f * box.w, .y = box.y + 0.5f * box.h});
        target.opacity                       = numberOf(written.propertyOf(element, "opacity"), 1.0f);
        target.strokeWidth                   = numberOf(written.propertyOf(element, "stroke-width"), 1.0f);
        target.fillOpacity                   = numberOf(written.propertyOf(element, "fill-opacity"), 1.0f);
        target.strokeOpacity                 = numberOf(written.propertyOf(element, "stroke-opacity"), 1.0f);
        target.fill                          = colourOf(written.propertyOf(element, "fill").value_or("black"));
        target.stroke                        = colourOf(written.propertyOf(element, "stroke").value_or("none"));
        target.writtenDashArray              = svgPropertyOf(tag, "stroke-dasharray").value_or("none");
        target.writtenDashOffset             = svgPropertyOf(tag, "stroke-dashoffset").value_or("0");
        const std::vector<CubicPath> outline = cubicOutlineOf(tag);
        for (const CubicPath& path : outline) {
            target.outlineLength += lengthOf(path);
        }
        target.writtenRadius  = numberOf(svgPropertyOf(tag, "r"), 0.0f);
        target.writtenRx      = numberOf(svgPropertyOf(tag, "rx"), 0.0f);
        target.writtenRy      = numberOf(svgPropertyOf(tag, "ry"), 0.0f);
        target.writtenDisplay = svgPropertyOf(tag, "display").value_or("inline");
        if (element.name == "path" && !outline.empty() && std::ranges::any_of(in.loops, [&](const AnimationPlan::Loop& loop) { return loop.motion == AnimationPlan::Loop::Motion::wave && namedBy(loop.ids, element.id); })) {
            target.writtenPathData = svgPropertyOf(tag, "d").value_or("");
            target.waveOutline     = resampled(outline.front(), pointsFor(lengthOf(outline.front()), kWavePointSpacing, kWaveMostPoints));
        }
        if (std::ranges::any_of(in.draws, [&](const AnimationPlan::Draw& draw) { return draw.byX && namedBy(draw.ids, element.id); })) {
            if (element.name != "path") [[unlikely]] {
                noteTo(timeline.notes, "`{}` is drawn `by=x` only as a path", element.id);
            } else {
                target.writtenPathData = svgPropertyOf(tag, "d").value_or("");
                for (const CubicPath& path : outline) {
                    target.revealVertices.push_back(Ring{.points = std::views::iota(0UZ, (path.points.size() + 2UZ) / 3UZ) | std::views::transform([&path](std::size_t at) { return path.points[3UZ * at]; }) | std::ranges::to<std::vector>(), .closed = false});
                }
            }
        }
        if (target.outlineLength <= 0.0f && std::ranges::any_of(in.draws, [&](const AnimationPlan::Draw& draw) { return namedBy(draw.ids, element.id); })) [[unlikely]] {
            noteTo(timeline.notes, "`{}` has no outline to draw", element.id);
        }
        if (const SvgElement* cutter = written.cutterOf(element); cutter != nullptr) {
            std::ranges::copy(written.cutBy(*cutter) | std::views::filter([](const std::string& id) { return !id.empty(); }), std::back_inserter(target.drawnIds));
        } else if (!written.insideDefinitions(element)) {
            target.drawnIds.push_back(element.id);
        }
        std::ranges::copy(target.drawnIds | std::views::filter([&](const std::string& id) { return !std::ranges::contains(unitIds, id); }), std::back_inserter(unitIds));
        const auto scroll = std::ranges::find_if(in.loops, [&](const AnimationPlan::Loop& loop) { return loop.motion == AnimationPlan::Loop::Motion::scroll && namedBy(loop.ids, element.id); });
        if (const lunasvg::Element copy = timeline.document->getElementById(element.id + std::string{kTileSuffix}); scroll != in.loops.end() && !copy.isNull()) {
            SvgTimeline::Target twin = target;
            twin.id                  = element.id + std::string{kTileSuffix};
            twin.element             = copy;
            twin.parentInverse       = copy.parentElement().getGlobalMatrix().inverse();
            twin.scrollTileOffset    = scroll->numbers.front();
            twin.drawnIds            = {twin.id};
            unitIds.push_back(twin.id);
            timeline.targets.push_back(std::move(target));
            timeline.targets.push_back(std::move(twin));
            continue;
        }
        timeline.targets.push_back(std::move(target));
    }
    if (timeline.targets.empty()) {
        return std::unexpected(std::string{"no element of the drawing is named by a `tween`, `along`, `draw` or `loop` line"});
    }

    // in document order, a scroll's copy sharing the rank of what it copies
    for (std::size_t line = 0UZ; line < in.loops.size(); ++line) {
        std::vector<std::string_view> names;
        for (const SvgTimeline::Target& target : timeline.targets) {
            if (namedBy(in.loops[line].ids, target.name) && !std::ranges::contains(names, target.name)) {
                names.push_back(target.name);
            }
        }
        for (SvgTimeline::Target& target : timeline.targets) {
            if (const auto rank = std::ranges::find(names, target.name); rank != names.end()) {
                target.loops.emplace_back(line, static_cast<std::size_t>(rank - names.begin()));
            }
        }
        timeline.loopTargetCounts.push_back(names.size());
    }

    const std::vector<Point> centres = timeline.targets | std::views::transform(&SvgTimeline::Target::centre) | std::ranges::to<std::vector>();
    const auto               names   = [&timeline](std::span<const std::string> globs, std::size_t index) { return timeline.targets[index].id == timeline.targets[index].name && namedBy(globs, timeline.targets[index].name); };
    for (auto&& [target, delay] : std::views::zip(timeline.targets, staggerDelays(in.staggers | std::views::filter([&in](const AnimationPlan::Stagger& line) { return !in.shapesMorph(line.ids); }), centres, Affine{}, names))) {
        target.staggerSeconds = delay;
    }
    // a scroll's second copy keeps time with the element it copies
    for (SvgTimeline::Target& twin : timeline.targets | std::views::filter([](const SvgTimeline::Target& target) { return target.id != target.name; })) {
        const auto original = std::ranges::find(timeline.targets, twin.name, &SvgTimeline::Target::id);
        if (original != timeline.targets.end()) {
            twin.staggerSeconds = original->staggerSeconds;
        }
    }

    for (const AnimationPlan::Along& along : in.alongs) {
        if (in.shapesMorph(along.ids)) {
            timeline.alongPaths.emplace_back(); // the morph's, not the slide's
            continue;
        }
        timeline.alongPaths.push_back(wayAlong(written, *timeline.document, along.path, toDrawing));
        if (!timeline.alongPaths.back().has_value()) [[unlikely]] {
            noteTo(timeline.notes, "`{}` is no outline of the drawing to move along", along.path);
        }
    }
    for (const AnimationPlan::Loop& loop : in.loops) {
        if (loop.motion != AnimationPlan::Loop::Motion::along) {
            timeline.loopPaths.emplace_back();
            continue;
        }
        timeline.loopPaths.push_back(wayAlong(written, *timeline.document, loop.path, toDrawing));
        if (!timeline.loopPaths.back().has_value()) [[unlikely]] {
            noteTo(timeline.notes, "`{}` is no outline of the drawing to circle along", loop.path);
        }
    }
    for (const AnimationPlan::Tween& tween : in.tweens) {
        const bool paint = tween.property == AnimationPlan::Property::fill || tween.property == AnimationPlan::Property::stroke;
        const auto read  = [&](const std::string& paintText) -> std::optional<Colour> {
            if (!paint || paintText.empty()) {
                return std::nullopt;
            }
            std::optional<Colour> colour = colourOf(paintText);
            if (!colour.has_value()) [[unlikely]] {
                noteTo(timeline.notes, "'{}' is no colour a tween can reach", paintText);
            }
            return colour;
        };
        timeline.tweenColours.push_back({read(tween.fromColour), read(tween.toColour)});
    }
    for (const AnimationPlan::Track& track : in.tracks) {
        const bool paint = track.name.empty() && (track.property == AnimationPlan::Property::fill || track.property == AnimationPlan::Property::stroke);
        auto&      read  = timeline.trackColours.emplace_back();
        for (const AnimationPlan::Track::Key& key : track.keys) {
            read.push_back(paint ? colourOf(key.colour) : std::nullopt);
            if (paint && !read.back().has_value()) [[unlikely]] {
                noteTo(timeline.notes, "'{}' is no colour a track can reach", key.colour);
            }
        }
    }
    timeline.layers = layersOf(*timeline.document, unitIds);
    timeline.unitTargets.resize(timeline.layers.units.size());
    for (std::size_t target = 0UZ; target < timeline.targets.size(); ++target) {
        for (const std::string& drawn : timeline.targets[target].drawnIds) {
            for (lunasvg::Element element = timeline.document->getElementById(drawn); element; element = element.parentElement()) {
                const auto unit = std::ranges::find(timeline.layers.units, element);
                if (unit == timeline.layers.units.end()) {
                    continue;
                }
                std::vector<std::size_t>& held = timeline.unitTargets[static_cast<std::size_t>(unit - timeline.layers.units.begin())];
                if (!std::ranges::contains(held, target)) {
                    held.push_back(target);
                }
                break;
            }
        }
    }
    timeline.tweensByStep.resize(timeline.plan.tweens.size());
    std::ranges::iota(timeline.tweensByStep, 0UZ);
    std::ranges::stable_sort(timeline.tweensByStep, {}, [&timeline](std::size_t index) { return timeline.plan.tweens[index].timing.step; });
    // each line's targets, once: the frames then walk these lists instead of matching globs
    for (SvgTimeline::Target& target : timeline.targets) {
        for (const std::size_t index : timeline.tweensByStep) {
            if (namedBy(in.tweens[index].ids, target.name)) {
                target.tweenLines.push_back(index);
            }
        }
        for (std::size_t index = 0UZ; index < in.tracks.size(); ++index) {
            const AnimationPlan::Track& track = in.tracks[index];
            if (track.name.empty() && !track.keys.empty() && namedBy(track.ids, target.name)) {
                target.trackLines.push_back(index);
            }
        }
        for (std::size_t index = 0UZ; index < in.alongs.size(); ++index) {
            if (namedBy(in.alongs[index].ids, target.name) && timeline.alongPaths[index].has_value()) {
                target.alongLines.push_back(index);
            }
        }
        for (std::size_t index = 0UZ; index < in.draws.size(); ++index) {
            if (namedBy(in.draws[index].ids, target.name) && target.outlineLength > 0.0f) {
                target.drawLines.push_back(index);
            }
        }
        if (const auto parallax = std::ranges::find_if(in.parallaxes, [&target](const AnimationPlan::Parallax& line) { return namedBy(line.ids, target.name); }); parallax != in.parallaxes.end()) {
            target.parallaxLine = static_cast<std::size_t>(parallax - in.parallaxes.begin());
        }
        for (const std::size_t line : target.loops | std::views::keys) {
            const AnimationPlan::Loop& loop  = in.loops[line];
            auto&                      lines = target.loopTrackLines.emplace_back();
            for (std::size_t at = 0UZ; at < std::min({loop.numbers.size(), 4UZ, loop.tracked.size()}); ++at) {
                const auto track = loop.tracked[at].empty() ? in.tracks.end() : std::ranges::find(in.tracks, loop.tracked[at], &AnimationPlan::Track::name);
                lines.push_back(track == in.tracks.end() ? SvgTimeline::Target::kNoLine : static_cast<std::size_t>(track - in.tracks.begin()));
            }
        }
    }
    limitNotes(timeline.notes);
    return timeline;
}

constexpr std::array<std::string_view, 14UZ> kTimelineWrites{"transform", "opacity", "display", "d", "r", "rx", "ry", "stroke-width", "stroke-dashoffset", "stroke-dasharray", "fill", "stroke", "fill-opacity", "stroke-opacity"};

std::vector<bool> finishedUnitsAt(const SvgTimeline& timeline, float slideSeconds, std::span<const StepEntry> steps) {
    const AnimationPlan&    plan         = timeline.plan;
    const std::vector<bool> loopPlaying  = plan.loops | std::views::transform([&](const AnimationPlan::Loop& loop) { return playingAt(plan, loop, steps); }) | std::ranges::to<std::vector<bool>>();
    const auto              targetIsDone = [&](const SvgTimeline::Target& target) {
        const auto named   = [&target](const auto& line) { return namedBy(line.ids, target.name); };
        const auto playing = [&](const auto& line) { return named(line) && playingAt(line.timing, slideSeconds, target.staggerSeconds, steps); };
        const auto alongs  = std::views::iota(0UZ, plan.alongs.size());
        return std::ranges::none_of(plan.parallaxes, named) && std::ranges::none_of(plan.tweens, playing) && std::ranges::none_of(plan.draws, [&](const AnimationPlan::Draw& draw) { return target.outlineLength > 0.0f && playing(draw); }) && std::ranges::none_of(alongs, [&](std::size_t index) { return timeline.alongPaths[index].has_value() && playing(plan.alongs[index]); }) && std::ranges::none_of(plan.tracks, [&](const AnimationPlan::Track& track) { return track.name.empty() && named(track) && playingAt(track, steps); }) && std::ranges::none_of(target.loops | std::views::keys, [&loopPlaying](std::size_t loop) { return loopPlaying[loop]; });
    };
    return timeline.unitTargets | std::views::transform([&](const std::vector<std::size_t>& held) { return std::ranges::all_of(held, [&](std::size_t target) { return targetIsDone(timeline.targets[target]); }); }) | std::ranges::to<std::vector<bool>>();
}

std::string shownTextOf(const SvgTimeline& timeline, std::string_view fileText) {
    std::vector<SvgValue> values;
    for (const SvgTimeline::Target& target : timeline.targets | std::views::filter([](const SvgTimeline::Target& each) { return each.id == each.name; })) {
        for (const std::string_view property : kTimelineWrites) {
            if (const std::string value = target.element.getAttribute(std::string{property}); !value.empty()) {
                values.push_back(SvgValue{.id = target.id, .property = std::string{property}, .value = value});
            }
        }
    }
    return withValues(fileText, values);
}

bool applyTimeline(SvgTimeline& timeline, float slideSeconds, std::span<const StepEntry> steps, Point cameraShift) {
    // each loop's time once, not once per target it names
    std::vector<std::optional<float>> loopSeconds;
    for (const AnimationPlan::Loop& loop : timeline.plan.loops) {
        loopSeconds.push_back(loopSecondsAt(timeline.plan, loop, steps));
    }
    // a finite loop played out stands still
    const auto stillAt = [](const AnimationPlan::Loop& loop, float seconds) { return loop.repeat.has_value() ? std::min(seconds, static_cast<float>(*loop.repeat) * loop.period()) : seconds; };
    using enum AnimationPlan::Property;
    const AnimationPlan& plan = timeline.plan;

    std::vector<float>      progress;
    std::vector<TargetPose> results;
    for (const SvgTimeline::Target& target : timeline.targets) {
        results.push_back(poseOf(timeline, target, slideSeconds, steps, progress));
        for (const std::size_t index : target.loops | std::views::keys) {
            progress.push_back(loopSeconds[index].has_value() ? stillAt(plan.loops[index], *loopSeconds[index]) : -1.0f);
        }
    }
    if (!plan.parallaxes.empty()) {
        progress.push_back(cameraShift.x);
        progress.push_back(cameraShift.y);
    }
    if (!timeline.lastProgress.empty() && progress == timeline.lastProgress) {
        return false;
    }
    timeline.lastProgress = std::move(progress);

    using Motion       = AnimationPlan::Loop::Motion;
    const auto radians = [](float degrees) { return degrees * std::numbers::pi_v<float> / 180.0f; };
    for (std::size_t index = 0UZ; index < timeline.targets.size(); ++index) {
        SvgTimeline::Target& target     = timeline.targets[index];
        const TargetPose&    result     = results[index];
        const bool           shifts     = target.parallaxLine != SvgTimeline::Target::kNoLine;
        const Pose&          pose       = result.pose;
        const Point          centre     = target.centre;
        const auto           wrote      = [&result](AnimationPlan::Property property) { return result.propertiesSet.test(static_cast<std::size_t>(property)); };
        const auto           aLoopNamed = [&](std::initializer_list<Motion> motions) { return std::ranges::any_of(target.loops | std::views::keys, [&](std::size_t loop) { return std::ranges::contains(motions, plan.loops[loop].motion); }); };
        const bool           running    = std::ranges::any_of(target.loops | std::views::keys, [&loopSeconds](std::size_t loop) { return loopSeconds[loop].has_value(); });
        Affine               placed     = target.drawn;
        if (wrote(move) || wrote(rotate) || wrote(scale) || result.along.has_value()) {
            placed = composed(scalingAbout(pose.sx, pose.sy, centre), placed);
            placed = composed(turnAbout(radians(pose.degrees), pose.about.value_or(centre)), placed);
            if (result.along.has_value()) {
                placed = composed(result.turns ? turnAbout(result.along->angleRadians, centre) : Affine{}, placed);
                placed = composed(translation(result.along->at.x - centre.x, result.along->at.y - centre.y), placed);
            }
            placed = composed(translation(pose.dx, pose.dy), placed);
        }

        // a loop moves the element from where its tweens put it, about its centre there; one at rest leaves it be
        const Point now     = mapped(composed(placed, inverseOf(target.drawn)), centre);
        Affine      looped  = {};
        float       opacity = pose.opacity;
        for (std::size_t entry = 0UZ; entry < target.loops.size(); ++entry) {
            const auto& [line, rank] = target.loops[entry];
            const auto& tracked      = target.loopTrackLines[entry];
            if (!loopSeconds[line].has_value()) {
                continue;
            }
            const AnimationPlan::Loop& loop    = plan.loops[line];
            const float                seconds = stillAt(loop, *loopSeconds[line]);
            const std::size_t          count   = std::min(loop.numbers.size(), 4UZ);
            std::array<float, 4UZ>     n{};
            std::ranges::copy(loop.numbers | std::views::take(count), n.begin());
            for (std::size_t at = 0UZ; at < std::min(count, loop.tracked.size()); ++at) { // a number written `@name` is that track's value
                const std::size_t track = tracked[at];
                n[at]                   = track == SvgTimeline::Target::kNoLine ? n[at] : trackValueAt(plan.tracks[track], seconds);
            }
            const LoopPhase phase        = loopPhaseAt(loop, seconds);
            const float     spreadCycles = phase.cycles + static_cast<float>(rank) * (count > 2UZ ? n[2UZ] : 0.0f);
            const auto      about        = [&] { return count == 4UZ ? Point{.x = n[2UZ], .y = n[3UZ]} : now; };
            switch (loop.motion) {
            case Motion::rotate: looped = composed(turnAbout(radians(n[0UZ] * (loop.yoyo ? phase.fraction : phase.cycles)), about()), looped); break;
            case Motion::move: looped = composed(translation(n[0UZ] * phase.fraction, n[1UZ] * phase.fraction), looped); break;
            case Motion::scale: {
                const float grown = std::lerp(1.0f, n[0UZ], phase.fraction);
                looped            = composed(scalingAbout(grown, grown, now), looped);
                break;
            }
            case Motion::opacity: opacity = std::lerp(opacity, n[0UZ], phase.fraction); break;
            case Motion::scroll: {
                const float along = target.scrollTileOffset - n[0UZ] * (phase.cycles - std::floor(phase.cycles));
                looped            = composed(loop.scrollsVertically ? translation(0.0f, along) : translation(along, 0.0f), looped);
                break;
            }
            case Motion::rock: looped = composed(turnAbout(radians(n[0UZ] * std::sin(kTurnRadians * phase.cycles)), about()), looped); break;
            case Motion::jitter: {
                const auto  cell  = static_cast<long>(std::floor(phase.cycles));
                const float blend = smoothstep(phase.cycles - std::floor(phase.cycles));
                const float dx    = std::lerp(noiseAt(cell, rank, 0U), noiseAt(cell + 1L, rank, 0U), blend);
                const float dy    = std::lerp(noiseAt(cell, rank, 1U), noiseAt(cell + 1L, rank, 1U), blend);
                looped            = composed(translation(n[0UZ] * dx, n[0UZ] * dy), looped);
                break;
            }
            case Motion::pulse: {
                const float grown = 1.0f + n[0UZ] * std::sin(kTurnRadians * spreadCycles);
                looped            = composed(scalingAbout(grown, grown, now), looped);
                break;
            }
            case Motion::twinkle: opacity *= 1.0f - n[0UZ] * 0.5f * (1.0f - std::cos(kTurnRadians * spreadCycles)); break;
            case Motion::rings: {
                const float span   = static_cast<float>(timeline.loopTargetCounts[line]) * n[1UZ];
                const float radius = std::fmod(seconds * n[0UZ] + static_cast<float>(rank) * n[1UZ], span);
                target.element.setAttribute("r", std::format("{}", radius));
                opacity *= std::pow(std::max(1.0f - radius / span, 0.0f), count > 2UZ ? n[2UZ] : 1.0f);
                break;
            }
            case Motion::along: {
                if (const std::optional<Ring>& way = timeline.loopPaths[line]; way.has_value()) {
                    const Point at = poseAlong(*way, phase.cycles - std::floor(phase.cycles)).at;
                    looped         = composed(translation(at.x - now.x, at.y - now.y), looped);
                }
                break;
            }
            case Motion::wave: {
                if (!target.waveOutline.has_value() || target.waveOutline->points.size() < 2UZ) {
                    break;
                }
                // each point pushed along the outline's normal: a sine travelling at `speed`, its amplitude rising and
                // falling over the outline's length
                const std::vector<Point>& base = target.waveOutline->points;
                const float               step = distance(base[0UZ], base[1UZ]);
                const float               full = step * static_cast<float>(base.size() - 1UZ);
                Ring                      moved{.points = base, .closed = target.waveOutline->closed};
                for (std::size_t at = 0UZ; at < base.size(); ++at) {
                    const Point before   = base[at == 0UZ ? 0UZ : at - 1UZ];
                    const Point after    = base[std::min(at + 1UZ, base.size() - 1UZ)];
                    const float length   = std::max(distance(before, after), 1e-6f);
                    const float s        = step * static_cast<float>(at);
                    const float envelope = loop.waveEnvelope ? std::sin(std::numbers::pi_v<float> * s / full) : 1.0f;
                    const float push     = n[2UZ] * envelope * std::sin(kTurnRadians * (s - n[1UZ] * seconds) / n[0UZ]);
                    moved.points[at]     = Point{.x = base[at].x - (after.y - before.y) / length * push, .y = base[at].y + (after.x - before.x) / length * push};
                }
                target.element.setAttribute("d", pathDataOf(std::span{&moved, 1UZ}));
                break;
            }
            }
        }
        // a layer further away moves less with the camera: it keeps back `1 - factor` of the camera's shift
        if (shifts) {
            const float factor = plan.parallaxes[target.parallaxLine].factor;
            looped             = composed(translation((1.0f - factor) * cameraShift.x, (1.0f - factor) * cameraShift.y), looped);
        }
        // a property a loop may touch is written each frame, so a loop that stopped leaves it as drawn
        if (wrote(move) || wrote(rotate) || wrote(scale) || result.along.has_value() || shifts || aLoopNamed({Motion::rotate, Motion::move, Motion::scale, Motion::scroll, Motion::rock, Motion::jitter, Motion::pulse, Motion::along})) {
            target.element.setAttribute("transform", transformOf(target.parentInverse * timeline.drawingToDocument * matrixOf(composed(looped, placed)) * target.unOwn));
        }
        if (wrote(AnimationPlan::Property::opacity) || aLoopNamed({Motion::opacity, Motion::twinkle, Motion::rings})) {
            target.element.setAttribute("opacity", std::format("{}", opacity));
            // lunasvg draws an element of no opacity into a layer of its own and drops it; one not displayed costs nothing
            target.element.setAttribute("display", opacity > 0.0f ? target.writtenDisplay : std::string{"none"});
        }
        if (aLoopNamed({Motion::rings}) && !running) {
            target.element.setAttribute("r", std::format("{}", target.writtenRadius));
        }
        if (aLoopNamed({Motion::wave}) && !running && !target.writtenPathData.empty()) {
            target.element.setAttribute("d", target.writtenPathData);
        }
        if (wrote(strokeWidth)) {
            target.element.setAttribute("stroke-width", std::format("{}", pose.strokeWidth));
        }
        if (wrote(d) && result.pathPoints.size() >= 4UZ) {
            std::string data;
            for (std::size_t at = 0UZ; at + 1UZ < result.pathPoints.size(); at += 2UZ) {
                std::format_to(std::back_inserter(data), "{}{} {}", at == 0UZ ? "M" : " L", result.pathPoints[at], result.pathPoints[at + 1UZ]);
            }
            target.element.setAttribute("d", data);
        }
        for (const auto& [property, name, value] : {std::tuple{r, "r", pose.r}, std::tuple{rx, "rx", pose.rx}, std::tuple{ry, "ry", pose.ry}}) {
            if (wrote(property)) {
                target.element.setAttribute(name, std::format("{}", value));
            }
        }
        if (wrote(fill) && pose.fill.has_value()) {
            writePaint(target.element, "fill", *pose.fill, target.fillOpacity);
        }
        if (wrote(stroke) && pose.stroke.has_value()) {
            writePaint(target.element, "stroke", *pose.stroke, target.strokeOpacity);
        }
        if (result.drawn.has_value() && result.drawnByX && !target.revealVertices.empty()) {
            const bool tracked = wrote(d) && result.pathPoints.size() >= 4UZ;
            if (*result.drawn < 1.0f) {
                const auto        trackedPoint = [&result](std::size_t at) { return Point{.x = result.pathPoints[2UZ * at], .y = result.pathPoints[2UZ * at + 1UZ]}; };
                std::vector<Ring> trackedLine;
                if (tracked) {
                    trackedLine.push_back(Ring{.points = std::views::iota(0UZ, result.pathPoints.size() / 2UZ) | std::views::transform(trackedPoint) | std::ranges::to<std::vector>(), .closed = false});
                }
                const std::vector<Ring>& revealed = tracked ? trackedLine : target.revealVertices;
                target.element.setAttribute("d", revealedPathData(revealed, *result.drawn));
            } else if (!tracked) {
                target.element.setAttribute("d", target.writtenPathData);
            }
        } else if (result.drawn.has_value()) {
            // one dash as long as the outline, slid along it; a hair longer so a closed outline shows no seam
            const float dash = target.outlineLength * 1.001f + 1.0f;
            const bool  done = *result.drawn >= 1.0f;
            target.element.setAttribute("stroke-dasharray", done ? target.writtenDashArray : std::format("{} {}", dash, dash));
            target.element.setAttribute("stroke-dashoffset", done ? target.writtenDashOffset : std::format("{}", dash * (1.0f - *result.drawn)));
        }
    }
    return true;
}

} // namespace gr::present
