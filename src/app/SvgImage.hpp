#ifndef GR4_PRESENT_SVG_IMAGE_HPP
#define GR4_PRESENT_SVG_IMAGE_HPP

#include "Layout.hpp"

#include <gr4-present/Affine.hpp>
#include <gr4-present/RegionGeometry.hpp>

#include <cmath>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace lunasvg {
class Bitmap;
class Document;
} // namespace lunasvg

namespace gr::present {

struct VectorDrawing; // PageRecording.hpp, needed by `outlineSvg` only

struct RasterImage {
    std::uint32_t             width  = 0U;
    std::uint32_t             height = 0U;
    std::vector<std::uint8_t> rgba;
};

/// straight-alpha RGBA rows, as a texture takes them; converts the bitmap in place
[[nodiscard]] RasterImage rgbaOf(lunasvg::Bitmap& bitmap);

/// std::nullopt when the source is not a document lunasvg can render
[[nodiscard]] std::optional<RasterImage> rasteriseSvg(std::span<const std::uint8_t> source, std::uint32_t targetWidth);

/// `hiddenIds` are left out, so placeholder boxes do not show through the content put in them
[[nodiscard]] std::optional<RasterImage> rasteriseSvg(std::span<const std::uint8_t> source, std::uint32_t targetWidth, std::span<const std::string> hiddenIds);

/// the named areas, their bounding boxes after transforms
[[nodiscard]] std::optional<Layout> layoutOfSvg(std::span<const std::uint8_t> source);

/// an `<a href>`: `area` is the box of what it wraps, in fractions of the drawing
struct SvgLink {
    std::string target;
    Rectangle   area;
};

/// empty also for a drawing that does not parse
[[nodiscard]] std::vector<SvgLink> linksOfSvg(std::span<const std::uint8_t> source);

/// ids to leave out when drawing the backdrop at `step`: areas that content is drawn into, and `data-step` groups
/// whose step has not arrived; the counter is the section's own, so one press of Next advances prose and drawing
[[nodiscard]] std::vector<std::string> hiddenAt(const Layout& layout, int step);

/// the cache key of a drawing drawn with `hiddenIds` left out
[[nodiscard]] std::string drawingKey(std::string_view reference, std::span<const std::string> hiddenIds);

/// the numbers of an SVG number list (`viewBox`, `points`), up to the first text that is not one
[[nodiscard]] std::vector<float> numbersOf(std::string_view list);

/// whether the parts outlines cannot paint (an embedded bitmap, a gradient's fill) are rasterised into the drawing,
/// as the PDF wants, or left out, as a reader of its words alone wants
enum class SvgPictures : bool { leftOut, rasterised };

/// in the drawing's own width and height; supports rect, circle, ellipse, line, polyline, polygon, path and text with
/// transforms and styles, clip paths (in user units), `use`, `symbol`, markers, and editors' own elements, which draw
/// nothing; an image, a shape a gradient or pattern paints, and a masked or filtered element are pictures over what
/// they cover; anything else is refused with what it used
[[nodiscard]] std::expected<VectorDrawing, std::string> outlineSvg(std::span<const std::uint8_t> source, std::span<const std::string> hiddenIds, SvgPictures pictures = SvgPictures::rasterised);

/// a drawing rasterised for a page has this many pixels per pixel it is drawn with, at most this many across; the PDF's
/// `imageDpi` averages them down
inline constexpr float kSvgOversampling   = 2.0f;
inline constexpr float kSvgMostPixelsWide = 4096.0f;

/// the factor an affine `a b c d e f` (as plutovg and SVG write it) scales lengths by
template<typename TMatrix>
[[nodiscard]] float uniformScaleOf(const TMatrix& matrix) noexcept {
    return std::sqrt(std::abs(matrix.a * matrix.d - matrix.b * matrix.c));
}

/// read from the text: lunasvg has no traversal and drops unknown attributes
struct SvgElementName {
    std::string id;
    std::string kind;
    int         step = 0; // `data-step`, the reveal step it first appears at

    bool operator==(const SvgElementName&) const = default;
};

[[nodiscard]] std::vector<SvgElementName> svgElementNames(std::string_view source);

/// an element as written, for what lunasvg does not tell; comments, CDATA and declarations are skipped
struct SvgElement {
    static constexpr std::size_t kNoParent = static_cast<std::size_t>(-1);

    std::string name;
    std::string id;
    std::string kind;              // `data-present`
    int         step        = 0;   // `data-step`
    std::size_t begin       = 0UZ; // offsets into the text: the `<`, past the start tag's `>`, past the end tag's `>`
    std::size_t startTagEnd = 0UZ;
    std::size_t end         = 0UZ;
    std::size_t parent      = kNoParent; // index into the same list
};

[[nodiscard]] std::vector<SvgElement> svgElementsOf(std::string_view source);

/// as lunasvg draws it: the `style` declaration, else the attribute
[[nodiscard]] std::optional<std::string> svgPropertyOf(std::string_view startTag, std::string_view property);

void hide(lunasvg::Document& document, std::span<const std::string> hiddenIds);

/// whether the embedded fallback faces reached lunasvg; a browser has no system fonts, so `<text>` vanishes silently
[[nodiscard]] bool svgTextHasAFont();

[[nodiscard]] bool isSvgReference(std::string_view reference) noexcept;

/// untransformed, from a start tag (`<circle cx="5" …>`); plutovg turns arcs and quadratics into cubics, and a line
/// becomes a cubic with its controls on it; none for an element other than a basic shape or `path`
[[nodiscard]] std::vector<CubicPath> cubicOutlineOf(std::string_view startTag);

/// so a morph can set a shape's `d`: lunasvg cannot change an element's kind
[[nodiscard]] std::string withShapesAsPaths(std::string_view source, std::span<const std::string> ids);

struct SvgValue {
    std::string id;
    std::string property;
    std::string value;
};

/// each property taken out of its element's attributes and `style`, then set once as an attribute, so lunasvg (where a
/// set attribute beats `style`) and `outlineSvg` (which takes the first it reads) agree
[[nodiscard]] std::string withValues(std::string_view source, std::span<const SvgValue> values);

} // namespace gr::present

#endif // GR4_PRESENT_SVG_IMAGE_HPP
