#ifndef GR4_PRESENT_TIMELINE_HPP
#define GR4_PRESENT_TIMELINE_HPP

#include <gr4-present/Affine.hpp>
#include <gr4-present/Navigation.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gr::present {

/// a colour with straight alpha, sRGB-encoded channels 0 to 1, as SVG writes it
struct Colour {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 1.0f;

    bool operator==(const Colour&) const = default;
};

/// IEC 61966-2-1 (sRGB) transfer: the encoded value to light, and back
[[nodiscard]] float linearOf(float encoded) noexcept;
[[nodiscard]] float encodedOf(float linear) noexcept;

/// mixed in linear light so a blend does not darken in the middle as sRGB sums do
[[nodiscard]] Colour interpolate(const Colour& from, const Colour& to, float t) noexcept;

[[nodiscard]] constexpr float smoothstep(float t) noexcept {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/// `ease=` (doc/user-guide.md); every kind is exactly 0 at 0 and 1 at 1
struct Easing {
    enum class Kind {
        linear,
        smooth,
        in,  // t^p
        out, // 1 - (1 - t)^p
        inOut,
        cubicBezier, // CSS's cubic-bezier(x1, y1, x2, y2)
        spring,      // a damped spring released at 0, settled within a thousandth at 1; only damping / (2 sqrt(stiffness)) shapes it
        steps        // CSS's steps(n): n jumps, the last at 1
    };
    Kind                   kind = Kind::smooth;
    std::array<float, 4UZ> parameters{}; // the power; x1 y1 x2 y2; stiffness damping; the count

    bool operator==(const Easing&) const = default;
};

/// `linear`, `smooth`, `in`, `out`, `in-out` with an optional power (`in-out(3)`, 2 when absent), `cubic-bezier(a,b,c,d)`,
/// `spring(stiffness,damping)` or `steps(n)`
[[nodiscard]] std::expected<Easing, std::string> easingOf(std::string_view text);

/// `t` held to 0..1, eased
[[nodiscard]] float eased(const Easing& easing, float t) noexcept;

/// `*` matches any run of characters, `?` one; anything else matches itself
[[nodiscard]] bool globMatches(std::string_view pattern, std::string_view text) noexcept;

/// after the entry of reveal step `step` (0 the slide's arrival); no `durationSeconds` runs for the slide's own duration
struct Timing {
    int                  step            = 0;
    float                delaySeconds    = 0.0f;
    std::optional<float> durationSeconds = {};
    Easing               ease            = {};

    bool operator==(const Timing&) const = default;
};

/// `seconds` since the step was entered; not `played` is settled: reached by a step back, a jump or a reload
struct StepEntry {
    float seconds = 0.0f;
    bool  played  = false;
};

/// `enteredAt` on the frame clock
struct StepEntered {
    double enteredAt = 0.0;
    bool   played    = false;

    bool operator==(const StepEntered&) const = default;
};

struct StepVisit {
    std::string              viewId;
    std::vector<StepEntered> entries;

    bool operator==(const StepVisit&) const = default;
};

/// a step (`stepped`) within the view plays the step it enters, from `now`, and keeps the steps before it: forward, the
/// ones it left; back, the ones before the target. An arrival played forward plays step 0 from `arrivedAt` (the end of the
/// move in); anything else -- a jump, a reload, a move to another view without `arrivedAt` -- settles every step reached
[[nodiscard]] StepVisit visitAfter(const StepVisit& visit, const Cursor& from, const Cursor& to, bool stepped, std::optional<double> arrivedAt, double now);

/// another view's visit is none; a step never stepped onto (the deck opened, reloaded or linked to there) counts as
/// settled from `now`
[[nodiscard]] StepVisit visitSeen(StepVisit visit, const Cursor& to, double now);

/// one entry per step up to `step`
[[nodiscard]] std::vector<StepEntry> stepClockOf(const StepVisit& visit, std::size_t step, double now);

/// eased: 0 before its step is reached, 1 once its step was settled; `steps[s]` is the entry of step s, one per step
/// reached; `lateBy` seconds add to the delay, as a stagger does
[[nodiscard]] float progressAt(const Timing& timing, float slideSeconds, float lateBy, std::span<const StepEntry> steps) noexcept;

/// whether it still has to change what it moves: its step is reached and played, and its delay and duration not yet over
[[nodiscard]] bool playingAt(const Timing& timing, float slideSeconds, float lateBy, std::span<const StepEntry> steps) noexcept;

/// a `:::animate` block (doc/user-guide.md); ids are globs; a colour stays the text the deck wrote, for
/// the drawing's own parser to read
struct AnimationPlan {
    struct Morph {
        std::string  from; // globs: the n-th element `from` matches becomes the n-th `to` matches, in document order
        std::string  to;
        MorphOptions options;
    };

    enum class Property { move, rotate, scale, opacity, fill, stroke, strokeWidth, r, rx, ry, d };

    /// `tween <ids>: <property> [<from> ->] <to> dur= delay= ease= step=`; `from` empty takes the value at the step's entry;
    /// `move dx dy` and the centre of `rotate deg [cx cy]` are in the drawing's units
    struct Tween {
        std::vector<std::string> ids;
        Property                 property = Property::move;
        std::vector<float>       from;
        std::vector<float>       to;
        std::string              fromColour;
        std::string              toColour;
        Timing                   timing;
    };

    /// `along <ids>: <path id> rotate=auto`: moved by arc length
    struct Along {
        std::vector<std::string> ids;
        std::string              path;
        bool                     turns = false;
        Timing                   timing;
    };

    /// `draw <ids>:`: the stroke drawn from its start to its end
    struct Draw {
        std::vector<std::string> ids;
        Timing                   timing;
        bool                     byX = false; // `by=x`: revealed from its left to its right, its dashes kept
    };

    /// `stagger: <ids> <seconds> [from=x,y]`: each later in document order, or by distance from a point, by `seconds`
    struct Stagger {
        std::vector<std::string> ids;
        float                    seconds = 0.0f;
        std::optional<Point>     from    = {};
    };

    /// `loop <name>: <motion> <numbers> on=<ids> repeat=n|infinite yoyo step=`: a named timeline that keeps running
    /// across steps until a step rule stops it; its ids are the name, as a glob, unless `on=` names others
    struct Loop {
        enum class Motion { rotate, move, scale, opacity, scroll, rock, jitter, pulse, twinkle, rings, wave, along };
        std::string                name;
        std::vector<std::string>   ids;
        Motion                     motion = Motion::rotate;
        std::vector<float>         numbers;                // as written: `rotate degrees period [cx cy]`, …
        std::vector<std::string>   tracked           = {}; // one per number: the named track (`@amplitude`) that drives it, empty when fixed
        bool                       scrollsVertically = false;
        std::optional<std::size_t> repeat            = {};    // cycles; empty runs on
        bool                       yoyo              = false; // every other cycle backwards
        int                        step              = 0;     // unless a `start` rule starts it
        float                      delaySeconds      = 0.0f;  // `delay=`: after its start; at rest until then
        float                      phase             = 0.0f;  // `phase=`: the fraction of a cycle it starts at
        std::string                path              = {};    // `along`'s: the outline it circles
        bool                       waveEnvelope      = true;  // `wave`'s amplitude rising and falling over the outline; `envelope=none` keeps it

        /// seconds per cycle; for `rings` and `wave` the time to travel one spacing or wavelength
        [[nodiscard]] float period() const noexcept;
    };

    /// `step <n>: stop a, b; start c; pause d; resume e; seek f 2.5`: what entering step n does to named loops
    struct StepRule {
        enum class Verb { start, stop, pause, resume, seek };
        int                      step = 0;
        Verb                     verb = Verb::start;
        std::vector<std::string> names;
        float                    seekSeconds = 0.0f;
    };

    std::string           source; // empty is the slide's master
    std::vector<Morph>    morphs;
    std::vector<Tween>    tweens;
    std::vector<Along>    alongs;
    std::vector<Draw>     draws;
    std::vector<Stagger>  staggers;
    std::vector<Loop>     loops;
    std::vector<StepRule> rules;

    /// `track <name>: t v, t v, …` (a value a loop's number reads, `@name`) or `track <ids> <property>: t v, …` (a
    /// property of elements): keys at seconds from its step's entry, with `ease=linear|smooth|hold`, `repeat`, `step=`;
    /// a key's value is numbers (`move dx dy`, `rotate`, `scale`, `opacity`, `stroke-width`) or a colour (`fill`, `stroke`)
    struct Track {
        struct Key {
            float              seconds = 0.0f;
            std::vector<float> numbers = {};
            std::string        colour  = {};
        };
        enum class Between { linear, smooth, hold };
        std::string              name     = {}; // empty for a track that drives elements
        std::vector<std::string> ids      = {};
        Property                 property = Property::opacity;
        std::vector<Key>         keys;
        Between                  between = Between::linear;
        bool                     repeat  = false;
        int                      step    = 0;
    };
    std::vector<Track> tracks;

    /// `parallax <ids>: <factor>`: how far a layer moves with a camera move, 1 with the drawing, 0 fixed on the screen,
    /// between them as if further away
    struct Parallax {
        std::vector<std::string> ids;
        float                    factor = 1.0f;
    };
    std::vector<Parallax>    parallaxes;
    std::string              tracksFile = {}; // `tracks: <file>`: a sidecar read as more lines of this block
    std::vector<std::string> notes;           // a line that cannot be read, quoted with the reason

    /// whether a line's ids are each exactly one side of a `morph` line (`stagger: bar-* 0.08` beside
    /// `morph: dot-* -> bar-*`): such a `stagger` or `along` line shapes the morph into this slide, not the slide itself
    [[nodiscard]] bool shapesMorph(std::span<const std::string> ids) const noexcept;
    /// whether a `tween`, `along`, `draw`, `loop`, element `track` or `parallax` line names `id` through one of its globs
    [[nodiscard]] bool animates(std::string_view id) const noexcept;
    /// whether a `tween`, `draw`, `loop`, `parallax`, element `track` or an `along` of its own changes the slide's drawing
    /// once it is shown
    [[nodiscard]] bool hasTimeline() const noexcept;
};

/// from the loop's start (its `step=`, else the first `start` rule naming it) without the time it stood paused, a `seek`
/// setting it; empty while it rests, not yet started or stopped. A settled step counts from when it was reached; an
/// export's steps all entered at 0 s give 0, the rest pose, or where a `seek` put it
[[nodiscard]] std::optional<float> loopSecondsAt(const AnimationPlan& plan, const AnimationPlan::Loop& loop, std::span<const StepEntry> steps) noexcept;

/// whether it still advances: not before its start nor once paused, stopped or run through its `repeat`
[[nodiscard]] bool playingAt(const AnimationPlan& plan, const AnimationPlan::Loop& loop, std::span<const StepEntry> steps) noexcept;

/// `cycles` run in all (up to `repeat`), and `fraction` of the current one, backwards on every other cycle of a `yoyo`;
/// at the end of a finite loop, its end
struct LoopPhase {
    float cycles   = 0.0f;
    float fraction = 0.0f;
};

[[nodiscard]] LoopPhase loopPhaseAt(const AnimationPlan::Loop& loop, float seconds) noexcept;

/// between key `key` and the next, `fraction` of the way (eased as the track says); before its first key at that key,
/// after its last at the last, unless it repeats
struct TrackSample {
    std::size_t key      = 0UZ;
    float       fraction = 0.0f;
};

[[nodiscard]] TrackSample trackAt(const AnimationPlan::Track& track, float seconds) noexcept;

/// from its step's entry while played; once settled, its end, unless it repeats, which runs on from when its step was
/// reached; 0 before its step
[[nodiscard]] float trackSecondsAt(const AnimationPlan::Track& track, std::span<const StepEntry> steps) noexcept;

/// whether its step is reached and it repeats or has keys left to reach
[[nodiscard]] bool playingAt(const AnimationPlan::Track& track, std::span<const StepEntry> steps) noexcept;

/// the first number of a track's keys, between keys as `trackAt` says; 0 for a track without numbers
[[nodiscard]] float trackValueAt(const AnimationPlan::Track& track, float seconds) noexcept;

/// the most a sidecar (`tracks: <file>`) may hold: a generator's keys, not a recording
inline constexpr std::size_t kSidecarMostBytes = 4UZ * 1024UZ * 1024UZ;

/// the most notes a plan, a sidecar, a timeline or a morph tells; the rest are one note, "... and N more"
inline constexpr std::size_t kMostNotes = 50UZ;

/// the most `:::animate` lines a plan reads; the lines after them are ignored
inline constexpr std::size_t kMostLines = 4096UZ;

/// the most points a `d` track's key holds
inline constexpr std::size_t kMostPathPoints = 4096UZ;

/// keeps the first `kMostNotes` of `notes`, then one note counting the others; to be applied once, where the notes end
void limitNotes(std::vector<std::string>& notes);

/// the lines of a sidecar read as the body of an `:::animate` block -- `%%` comments, the first colon splitting -- so a
/// line can move between the two; a fence (`:::`) or a heading (`#`) is no line of it and is refused, and every note
/// names `path` and the sidecar's own line
struct SidecarLines {
    std::vector<std::pair<std::string, std::string>> fields;
    std::vector<std::string>                         notes;
};

[[nodiscard]] SidecarLines sidecarLinesOf(std::string_view text, std::string_view path);

/// `fields`: a `:::animate` block's `key: value` lines, in the order written
[[nodiscard]] AnimationPlan planOf(std::span<const std::pair<std::string, std::string>> fields);

/// `angle` of the outline's direction at `at`, in radians, y down as SVG turns
struct PathPose {
    Point at;
    float angleRadians = 0.0f;
};

/// `fraction` 0 to 1; `ring` evenly spaced, as `resampled` makes it
[[nodiscard]] PathPose poseAlong(const Ring& ring, float fraction) noexcept;

} // namespace gr::present

#endif // GR4_PRESENT_TIMELINE_HPP
