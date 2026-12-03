#ifndef GR4_PRESENT_SVG_ANIMATION_HPP
#define GR4_PRESENT_SVG_ANIMATION_HPP

#include "Layout.hpp"

#include <gr4-present/Affine.hpp>
#include <gr4-present/Timeline.hpp>

#include <lunasvg.h>

#include <array>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace gr::present {

/// drawn run 0, unit 0, run 1, …, the layers give one full render: a unit is promoted to its
/// highest ancestor carrying opacity, a clip path, a mask, a filter or `display`, which `Element::render` would drop
struct SvgLayers {
    std::vector<lunasvg::Element>              units;
    std::vector<std::vector<lunasvg::Element>> runs;       // one more than units
    std::vector<std::string>                   missingIds; // animated, but not in the drawing
};

[[nodiscard]] SvgLayers layersOf(const lunasvg::Document& document, std::span<const std::string> animatedIds);

/// the layers in as few pictures as keep their order, drawn `statics[0]`, `moving[0]`, `statics[1]`, …, with one more
/// static picture than moving ones
struct SvgStack {
    std::vector<std::vector<lunasvg::Element>> statics;
    std::vector<std::vector<lunasvg::Element>> moving;
};

/// `settled`, one per unit where given: a finished unit is drawn with the static run it lies in
[[nodiscard]] SvgStack stackOf(const SvgLayers& layers, const std::vector<bool>& settled = {});

[[nodiscard]] Affine affineOf(const lunasvg::Matrix& matrix) noexcept;

/// maps the drawing's own size onto a `width` by `height` bitmap, as `renderToBitmap` does
[[nodiscard]] lunasvg::Matrix outerFor(const lunasvg::Document& document, std::uint32_t width, std::uint32_t height);

struct PixelBox {
    std::uint32_t x      = 0U;
    std::uint32_t y      = 0U;
    std::uint32_t width  = 0U;
    std::uint32_t height = 0U;
};

/// with a margin for antialiasing, clipped to the bitmap; empty when `elements` draw nothing there
[[nodiscard]] PixelBox pixelBoxOf(std::span<const lunasvg::Element> elements, const lunasvg::Matrix& outer, std::uint32_t width, std::uint32_t height);

/// draws each element with its ancestors' transforms; `outer` maps the drawing's units to the bitmap's pixels
void renderInto(lunasvg::Bitmap& bitmap, std::span<const lunasvg::Element> elements, const lunasvg::Matrix& outer);

/// a `transition: morph` between two drawings of one size; `applyMorph` sets the live `from`
struct SvgMorph {
    enum class Kind { outline, box };

    struct Pair {
        std::string                                                  id;
        Kind                                                         kind = Kind::outline;
        lunasvg::Element                                             element; // in `from`
        lunasvg::Matrix                                              parentInverse;
        Affine                                                       fromGlobal;
        Affine                                                       toGlobal;
        std::optional<MorphPlan>                                     outline;
        std::string                                                  fromData; // the exact `d` at each end, drawn there instead of the resampled outline
        std::string                                                  toData;
        std::vector<std::pair<std::string, std::array<Colour, 2UZ>>> colours;             // `fill`, `stroke`
        std::vector<std::pair<std::string, std::array<float, 2UZ>>>  numbers;             // `opacity`, `stroke-width`, …
        std::string                                                  toId           = {}; // the arriving element, the same id unless a `morph` line paired them
        Point                                                        fromCentre     = {}; // of its box, in the document's units
        Point                                                        toCentre       = {};
        float                                                        staggerSeconds = 0.0f;
        std::optional<Ring>                                          way            = {}; // the outline it moves along, in the document's units
        std::vector<std::size_t>                                     colourOpacity  = {}; // per entry of `colours`: the index in `numbers` of its `-opacity`, or `kNone`
    };
    static constexpr std::size_t kNone = static_cast<std::size_t>(-1);

    std::unique_ptr<lunasvg::Document> from;
    std::unique_ptr<lunasvg::Document> to;
    SvgLayers                          fromLayers; // its units hold the moving elements; its runs fade out
    SvgLayers                          toLayers;   // its runs lie underneath; its units are the arriving elements, not drawn
    std::vector<Pair>                  pairs;
    std::vector<std::string>           notes;                // for the presenter: a `morph` line that pairs nothing, an element that cannot follow its cut
    float                              latestStagger = 0.0f; // the longest `staggerSeconds` of the pairs
};

/// the most pairs one morph moves; the others cross-fade
inline constexpr std::size_t kMostMorphPairs = 256UZ;

/// paired by the arriving slide's `morph` lines, then by equal ids; its `stagger` and `along` lines that name a side of
/// a `morph` line shape the pairs; what cannot pair cross-fades; empty when the drawings differ in size or view box or
/// cannot be read
[[nodiscard]] std::optional<SvgMorph> morphBetween(std::string_view fromText, std::span<const std::string> fromHidden, std::string_view toText, std::span<const std::string> toHidden, const AnimationPlan& plan = {});

/// a `morph` source whose target in the same drawing appears at a later `data-step` is hidden from that step on, so it
/// is not drawn beside its target
[[nodiscard]] std::vector<std::string> morphSourcesHiddenAt(const Layout& layout, const AnimationPlan& plan, int step);

/// `t` from 0 to 1, linear over `seconds`; each pair eases over its own stretch after its stagger, exact at the ends
void applyMorph(SvgMorph& morph, float t, float seconds = 1.0f);

/// a drawing a `:::animate` plan changes; the drawing's units are its root's user units,
/// whatever groups and transforms lie between, so `move 100 0` moves by what Inkscape's ruler shows
struct SvgTimeline {
    struct Target {
        std::string                                      id;
        std::string                                      name; // what the plan's globs match: its id, or for a scroll's second copy the id it copies
        lunasvg::Element                                 element;
        lunasvg::Matrix                                  parentInverse; // the root's view box included
        lunasvg::Matrix                                  unOwn = {};    // undoes what lunasvg applies before the `transform` written (a `<use>`'s x and y, a nested `<svg>`'s view box)
        Affine                                           drawn;         // in the drawing's units
        Point                                            centre;        // of its box as drawn, in the drawing's units
        float                                            opacity       = 1.0f;
        float                                            strokeWidth   = 1.0f;
        float                                            fillOpacity   = 1.0f;
        float                                            strokeOpacity = 1.0f;
        std::optional<Colour>                            fill;
        std::optional<Colour>                            stroke;
        float                                            outlineLength = 0.0f; // in its own units
        std::string                                      writtenDashArray;     // back once drawn
        std::string                                      writtenDashOffset;
        float                                            staggerSeconds   = 0.0f;
        float                                            scrollTileOffset = 0.0f; // of a scroll's second copy from the first
        float                                            writtenRadius    = 0.0f;
        float                                            writtenRx        = 0.0f;
        float                                            writtenRy        = 0.0f;
        std::string                                      writtenPathData  = {};
        std::string                                      writtenDisplay   = {}; // back once it shows again
        std::optional<Ring>                              waveOutline      = {}; // resampled
        std::vector<Ring>                                revealVertices   = {}; // its outline's vertices, for `draw … by=x`
        std::vector<std::pair<std::size_t, std::size_t>> loops            = {}; // the `loop` lines naming it, each with its rank among their targets
        std::vector<std::string>                         drawnIds         = {}; // the elements whose picture it changes: its own id, or those a clip path or mask cuts
        // the plan's lines naming it, resolved once when read: indices into the plan, each list in the order it is evaluated
        static constexpr std::size_t          kNoLine        = static_cast<std::size_t>(-1);
        std::vector<std::size_t>              tweenLines     = {};      // in step order
        std::vector<std::size_t>              trackLines     = {};      // the unnamed tracks with keys
        std::vector<std::size_t>              alongLines     = {};      // those with an outline to follow
        std::vector<std::size_t>              drawLines      = {};      // empty when it has no outline to draw
        std::size_t                           parallaxLine   = kNoLine; // the first `parallax` line naming it
        std::vector<std::vector<std::size_t>> loopTrackLines = {};      // per entry of `loops`, per `@name` number: the named track's index, or `kNoLine`
    };

    std::unique_ptr<lunasvg::Document>                  document;
    lunasvg::Matrix                                     drawingToDocument; // the view box
    SvgLayers                                           layers;
    AnimationPlan                                       plan;
    std::vector<Target>                                 targets;
    std::vector<std::optional<Ring>>                    alongPaths;            // one per `along` line, in the drawing's units; empty when it names no outline
    std::vector<std::array<std::optional<Colour>, 2UZ>> tweenColours;          // one per `tween` line: from and to, empty for none
    std::vector<std::vector<std::optional<Colour>>>     trackColours     = {}; // one per `track` line, one per key
    std::vector<std::size_t>                            loopTargetCounts = {}; // one per `loop` line: a scroll's copy counted with its first
    std::vector<std::optional<Ring>>                    loopPaths        = {}; // one per `loop` line: an `along` loop's outline, in the drawing's units
    std::vector<std::size_t>                            tweensByStep     = {}; // the plan's tweens in the order of their steps
    std::vector<std::vector<std::size_t>>               unitTargets      = {}; // per unit of `layers`, the targets inside it
    std::vector<float>                                  lastProgress;          // tells a still frame from a moving one
    std::vector<std::string>                            notes;                 // for the presenter
};

[[nodiscard]] std::expected<SvgTimeline, std::string> timelineOf(std::string_view text, std::span<const std::string> hidden, AnimationPlan plan);

/// per unit of `timeline.layers`, whether nothing in the plan can change it at this clock: every tween, draw, `along`,
/// track and loop naming a target inside it has ended or has yet to start with its step, no parallax names one, and no loop
/// on one runs (a paused or stopped one does not, an infinite one always); such a unit is drawn with the statics
[[nodiscard]] std::vector<bool> finishedUnitsAt(const SvgTimeline& timeline, float slideSeconds, std::span<const StepEntry> steps);

/// `fileText` with what the timeline set written in, for an exported page to outline; a scroll's second copy left out
[[nodiscard]] std::string shownTextOf(const SvgTimeline& timeline, std::string_view fileText);

/// `steps`: one entry per reveal step reached; `slideSeconds`: the duration of a line without `dur=`; `cameraShift`:
/// the camera's centre from the drawing's, in the drawing's units; false, touching nothing, when neither a line nor the
/// camera moved since the last call
[[nodiscard]] bool applyTimeline(SvgTimeline& timeline, float slideSeconds, std::span<const StepEntry> steps, Point cameraShift = {});

} // namespace gr::present

#endif // GR4_PRESENT_SVG_ANIMATION_HPP
