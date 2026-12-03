#include <gr4-present/Timeline.hpp>

#include <gr4-present/Markdown.hpp>
#include <gr4-present/Noinline.hpp>
#include <gr4-present/Number.hpp>
#include <gr4-present/Slice.hpp>

#include <cmath>
#include <format>
#include <ranges>
#include <utility>

namespace gr::present {

namespace {

template<typename... Args>
[[nodiscard]] GR4_PRESENT_NOINLINE std::unexpected<std::string> rejected(std::format_string<Args...> message, Args&&... arguments) {
    return std::unexpected(std::format(message, std::forward<Args>(arguments)...));
}

/// a finite number, so no `nan` or `inf` reaches a key, a period or an index
[[nodiscard]] std::optional<float> finiteNumber(std::string_view text) noexcept {
    const std::optional<float> number = parseNumber<float>(text);
    return number && std::isfinite(*number) ? number : std::nullopt;
}

/// split at blanks outside parentheses, so `ease=cubic-bezier(0.2, 0, 0.4, 1)` stays one; `->` is a word of its own
/// even unspaced
[[nodiscard]] std::vector<std::string_view> wordsOf(std::string_view text) {
    std::vector<std::string_view> words;
    std::size_t                   from  = std::string_view::npos;
    int                           depth = 0;
    for (std::size_t at = 0UZ; at <= text.size(); ++at) {
        const char c = at < text.size() ? text[at] : ' ';
        if (depth == 0 && c == '-' && at + 1UZ < text.size() && text[at + 1UZ] == '>') {
            if (from != std::string_view::npos) {
                words.push_back(text.substr(from, at - from));
            }
            words.push_back(text.substr(at, 2UZ));
            from = std::string_view::npos;
            ++at;
            continue;
        }
        depth += c == '(' ? 1 : (c == ')' && depth > 0 ? -1 : 0);
        const bool blank = depth == 0 && (c == ' ' || c == '\t');
        if (blank && from != std::string_view::npos) {
            words.push_back(text.substr(from, at - from));
            from = std::string_view::npos;
        } else if (!blank && from == std::string_view::npos) {
            from = at;
        }
    }
    return words;
}

/// split at the commas outside parentheses, so `0 rgb(10, 20, 30), 5 #fff` is two parts
[[nodiscard]] std::vector<std::string_view> partsOf(std::string_view text) {
    std::vector<std::string_view> parts;
    std::size_t                   from  = 0UZ;
    int                           depth = 0;
    for (std::size_t at = 0UZ; at <= text.size(); ++at) {
        const char c = at < text.size() ? text[at] : ',';
        depth += c == '(' ? 1 : (c == ')' && depth > 0 ? -1 : 0);
        if (c == ',' && depth == 0) {
            parts.push_back(text.substr(from, at - from));
            from = at + 1UZ;
        }
    }
    return parts;
}

/// `a, #b dot-*`, a leading `#` dropped
[[nodiscard]] std::vector<std::string> idsOf(std::string_view list) {
    std::vector<std::string> ids;
    for (const auto part : list | std::views::split(',')) {
        for (const std::string_view word : wordsOf(std::string_view{part})) {
            ids.emplace_back(word.starts_with('#') ? word.substr(1UZ) : word);
        }
    }
    return ids;
}

/// separated by commas or blanks; nothing when one is no number
[[nodiscard]] std::optional<std::vector<float>> numbersIn(std::string_view text) {
    std::vector<float> numbers;
    for (const auto part : text | std::views::split(',')) {
        for (const std::string_view word : wordsOf(std::string_view{part})) {
            const std::optional<float> number = finiteNumber(word);
            if (!number) {
                return std::nullopt;
            }
            numbers.push_back(*number);
        }
    }
    return numbers;
}

/// the numbers inside `name(…)`; nothing when the text is not `name(` … `)`
[[nodiscard]] std::optional<std::vector<float>> argumentsOf(std::string_view text, std::string_view name) {
    if (!text.starts_with(name)) {
        return std::nullopt;
    }
    text = trim(text.substr(name.size()));
    if (!text.starts_with('(') || !text.ends_with(')')) {
        return std::nullopt;
    }
    return numbersIn(text.substr(1UZ, text.size() - 2UZ));
}

[[nodiscard]] std::string listOf(std::ranges::input_range auto&& names) { return names | std::views::join_with(std::string_view{", "}) | std::ranges::to<std::string>(); }

struct PropertyShape {
    std::string_view name;
    std::size_t      numberCount;
    std::size_t      otherNumberCount;
    std::string_view written;
};
constexpr std::array<PropertyShape, 11UZ> kPropertyShapes{PropertyShape{"move", 2UZ, 2UZ, "move dx dy"}, PropertyShape{"rotate", 1UZ, 3UZ, "rotate degrees [cx cy]"}, PropertyShape{"scale", 1UZ, 2UZ, "scale s [sy]"}, PropertyShape{"opacity", 1UZ, 1UZ, "opacity a"}, PropertyShape{"fill", 0UZ, 0UZ, "fill colour"}, PropertyShape{"stroke", 0UZ, 0UZ, "stroke colour"}, PropertyShape{"stroke-width", 1UZ, 1UZ, "stroke-width w"}, PropertyShape{"r", 1UZ, 1UZ, "r radius"}, PropertyShape{"rx", 1UZ, 1UZ, "rx radius"}, PropertyShape{"ry", 1UZ, 1UZ, "ry radius"}, PropertyShape{"d", 0UZ, 0UZ, "track <ids> d: t x y x y …, t x y x y …"}};
static_assert(kPropertyShapes.size() == std::to_underlying(AnimationPlan::Property::d) + 1UZ, "one shape per property, in its order");
constexpr std::array<std::string_view, 11UZ> kLineNames{"source", "morph", "tween", "along", "draw", "stagger", "loop", "step", "track", "tracks", "parallax"};

[[nodiscard]] std::expected<AnimationPlan::Property, std::string> propertyOf(std::string_view word) {
    const auto shape = std::ranges::find(kPropertyShapes, word, &PropertyShape::name);
    if (shape == kPropertyShapes.end()) [[unlikely]] {
        return rejected("'{}' is no property ({})", word, listOf(kPropertyShapes | std::views::transform(&PropertyShape::name)));
    }
    return static_cast<AnimationPlan::Property>(shape - kPropertyShapes.begin());
}

[[nodiscard]] std::expected<int, std::string> stepOf(std::string_view text) {
    const std::optional<int> step = parseNumber<int>(text);
    if (!step || *step < 0) [[unlikely]] {
        return rejected("'{}' is no reveal step (0, 1, 2, …)", text);
    }
    return *step;
}

/// `dur=`, `delay=`, `ease=` and `step=` into `timing`; false for any other word, the caller's
[[nodiscard]] std::expected<bool, std::string> readTiming(std::string_view word, Timing& timing) {
    const auto equals = word.find('=');
    if (equals == std::string_view::npos) {
        return false;
    }
    const std::string_view name  = word.substr(0UZ, equals);
    const std::string_view value = word.substr(equals + 1UZ);
    if (name == "dur" || name == "delay") {
        const bool                 isDuration = name == "dur";
        const std::optional<float> seconds    = parseSeconds(value);
        if (!seconds) [[unlikely]] {
            return rejected("'{}' is no {} in seconds", value, isDuration ? "duration" : "delay");
        }
        if (isDuration) {
            timing.durationSeconds = seconds;
        } else {
            timing.delaySeconds = *seconds;
        }
        return true;
    }
    if (name == "ease") {
        auto easing = easingOf(value);
        if (!easing) [[unlikely]] {
            return std::unexpected(std::move(easing.error()));
        }
        timing.ease = *easing;
        return true;
    }
    if (name == "step") {
        const std::expected<int, std::string> step = stepOf(value);
        if (!step) [[unlikely]] {
            return std::unexpected(step.error());
        }
        timing.step = *step;
        return true;
    }
    return false;
}

[[nodiscard]] std::expected<AnimationPlan::Tween, std::string> tweenOf(std::vector<std::string> ids, std::string_view value) {
    const std::vector<std::string_view> words = wordsOf(value);
    if (words.empty()) [[unlikely]] {
        return rejected("names no property ({})", listOf(kPropertyShapes | std::views::transform(&PropertyShape::name)));
    }
    const std::expected<AnimationPlan::Property, std::string> property = propertyOf(words.front());
    if (!property) [[unlikely]] {
        return std::unexpected(property.error());
    }
    if (*property == AnimationPlan::Property::d) [[unlikely]] {
        return rejected("path data moves by a track: `track <ids> d: t x y x y …, t x y x y …`");
    }
    AnimationPlan::Tween tween{.ids = std::move(ids), .property = *property, .from = {}, .to = {}, .fromColour = {}, .toColour = {}, .timing = {}};
    const bool           colour = tween.property == AnimationPlan::Property::fill || tween.property == AnimationPlan::Property::stroke;

    std::vector<std::string_view> before;
    std::vector<std::string_view> after;
    bool                          arrowSeen = false;
    for (const std::string_view word : words | std::views::drop(1UZ)) {
        if (word == "->") {
            if (arrowSeen) [[unlikely]] {
                return rejected("has two `->`");
            }
            arrowSeen = true;
            continue;
        }
        const auto timed = readTiming(word, tween.timing);
        if (!timed) [[unlikely]] {
            return std::unexpected(timed.error());
        }
        if (*timed) {
            continue;
        }
        if (word.contains('=')) [[unlikely]] {
            return rejected("'{}' is no option (dur=, delay=, ease=, step=)", word);
        }
        (arrowSeen ? after : before).push_back(word);
    }
    std::vector<std::string_view>& to   = arrowSeen ? after : before;
    std::vector<std::string_view>  from = arrowSeen ? before : std::vector<std::string_view>{};

    if (colour) {
        if (to.size() != 1UZ || from.size() > 1UZ) [[unlikely]] {
            return rejected("{} takes one colour, or two with `->`", words.front());
        }
        tween.toColour   = std::string{to.front()};
        tween.fromColour = from.empty() ? std::string{} : std::string{from.front()};
        return tween;
    }
    const auto numbersOf = [](std::span<const std::string_view> texts) -> std::optional<std::vector<float>> {
        std::vector<float> numbers;
        for (const std::string_view text : texts) {
            const std::optional<float> number = finiteNumber(text);
            if (!number) {
                return std::nullopt;
            }
            numbers.push_back(*number);
        }
        return numbers;
    };
    const std::optional<std::vector<float>> toNumbers   = numbersOf(to);
    const std::optional<std::vector<float>> fromNumbers = numbersOf(from);
    if (!toNumbers || !fromNumbers) [[unlikely]] {
        return rejected("{} takes numbers", words.front());
    }
    const PropertyShape& shape  = kPropertyShapes[static_cast<std::size_t>(tween.property)];
    const auto           counts = [&shape](std::size_t count) { return count == shape.numberCount || count == shape.otherNumberCount; };
    if (!counts(toNumbers->size()) || (!fromNumbers->empty() && !counts(fromNumbers->size()))) [[unlikely]] {
        return rejected("is written `{}`, a `from ->` before it if wanted", shape.written);
    }
    tween.to   = *toNumbers;
    tween.from = *fromNumbers;
    return tween;
}

[[nodiscard]] std::expected<std::vector<AnimationPlan::Morph>, std::string> morphsOf(std::string_view value) {
    std::vector<AnimationPlan::Morph> morphs;
    for (const std::string_view part : partsOf(value)) {
        const std::vector<std::string_view> words = wordsOf(part);
        if (words.empty()) {
            continue;
        }
        if (words.size() < 3UZ || words[1UZ] != "->") [[unlikely]] {
            return rejected("'{}' is not written `from -> to`", trim(part));
        }
        AnimationPlan::Morph morph{.from = std::string{words[0UZ]}, .to = std::string{words[2UZ]}, .options = {}};
        for (const std::string_view word : words | std::views::drop(3UZ)) {
            if (word.starts_with("start=")) {
                const std::optional<std::size_t> start = parseNumber<std::size_t>(word.substr(6UZ));
                if (!start) [[unlikely]] {
                    return rejected("'{}' is no point index", word.substr(6UZ));
                }
                morph.options.startIndex = start;
            } else if (const bool rotational = word == "mode=rotational"; rotational || word == "mode=linear") {
                morph.options.mode = rotational ? MorphMode::rotational : MorphMode::linear;
            } else [[unlikely]] {
                return rejected("'{}' is no morph option (start=, mode=linear, mode=rotational)", word);
            }
        }
        morphs.push_back(std::move(morph));
    }
    return morphs;
}

[[nodiscard]] std::expected<AnimationPlan::Stagger, std::string> staggerOf(std::string_view value) {
    AnimationPlan::Stagger        stagger;
    std::vector<std::string_view> named;
    for (const std::string_view word : wordsOf(value)) {
        if (word.starts_with("from=")) {
            const std::optional<std::vector<float>> point = numbersIn(word.substr(5UZ));
            if (!point || point->size() != 2UZ) [[unlikely]] {
                return rejected("'{}' is no point `from=x,y`", word.substr(5UZ));
            }
            stagger.from = Point{.x = (*point)[0UZ], .y = (*point)[1UZ]};
        } else {
            named.push_back(word);
        }
    }
    const std::optional<float> seconds = named.empty() ? std::nullopt : parseSeconds(named.back());
    if (!seconds || named.size() < 2UZ) [[unlikely]] {
        return rejected("is written `stagger: <ids> <seconds> [from=x,y]`");
    }
    for (const std::string_view id : named | std::views::take(named.size() - 1UZ)) {
        std::ranges::move(idsOf(id), std::back_inserter(stagger.ids));
    }
    stagger.seconds = *seconds;
    return stagger;
}

struct LoopShape {
    std::string_view name;
    std::size_t      fewest;
    std::size_t      most;
    std::string_view written;
};
constexpr std::array<LoopShape, 12UZ> kLoopShapes{LoopShape{"rotate", 2UZ, 4UZ, "rotate degrees period [cx cy]"}, LoopShape{"move", 3UZ, 3UZ, "move dx dy period"}, LoopShape{"scale", 2UZ, 2UZ, "scale s period"}, LoopShape{"opacity", 2UZ, 2UZ, "opacity a period"}, LoopShape{"scroll", 2UZ, 2UZ, "scroll distance period [y]"}, LoopShape{"rock", 2UZ, 4UZ, "rock degrees period [cx cy]"}, LoopShape{"jitter", 2UZ, 2UZ, "jitter amplitude period"}, LoopShape{"pulse", 2UZ, 3UZ, "pulse depth period [spread]"}, LoopShape{"twinkle", 2UZ, 3UZ, "twinkle depth period [spread]"}, LoopShape{"rings", 2UZ, 3UZ, "rings speed spacing [fade]"}, LoopShape{"wave", 3UZ, 3UZ, "wave wavelength speed amplitude"}, LoopShape{"along", 1UZ, 1UZ, "along <path> period"}};
static_assert(kLoopShapes.size() == std::to_underlying(AnimationPlan::Loop::Motion::along) + 1UZ, "one shape per loop motion, in its order");

[[nodiscard]] std::expected<AnimationPlan::Loop, std::string> loopOf(std::string_view name, std::string_view value) {
    const std::vector<std::string_view> words = wordsOf(value);
    const auto                          shape = words.empty() ? kLoopShapes.end() : std::ranges::find(kLoopShapes, words.front(), &LoopShape::name);
    if (shape == kLoopShapes.end()) [[unlikely]] {
        return rejected("{} no motion ({})", words.empty() ? "names" : std::format("'{}' is", words.front()), listOf(kLoopShapes | std::views::transform(&LoopShape::name)));
    }
    AnimationPlan::Loop loop{.name = std::string{name}, .ids = {std::string{name}}, .motion = static_cast<AnimationPlan::Loop::Motion>(shape - kLoopShapes.begin()), .numbers = {}};
    for (const std::string_view word : words | std::views::drop(1UZ)) {
        if (const std::optional<float> number = finiteNumber(word)) {
            loop.numbers.push_back(*number);
            loop.tracked.emplace_back();
        } else if (word.starts_with('@') && word.size() > 1UZ) {
            loop.numbers.push_back(0.0f); // the track's value replaces it as the loop runs
            loop.tracked.emplace_back(word.substr(1UZ));
        } else if (word == "infinite" || word == "repeat=infinite") {
            loop.repeat.reset();
        } else if (word == "yoyo") {
            loop.yoyo = true;
        } else if (word == "y" && shape->name == "scroll") {
            loop.scrollsVertically = true;
        } else if (word.starts_with("on=")) {
            loop.ids = idsOf(word.substr(3UZ));
        } else if (word.starts_with("repeat=")) {
            const std::optional<std::size_t> cycles = parseNumber<std::size_t>(word.substr(7UZ));
            if (!cycles || *cycles == 0UZ) [[unlikely]] {
                return rejected("'{}' is no number of cycles (1, 2, …, or infinite)", word.substr(7UZ));
            }
            loop.repeat = cycles;
        } else if (word.starts_with("step=")) {
            const std::expected<int, std::string> step = stepOf(word.substr(5UZ));
            if (!step) [[unlikely]] {
                return std::unexpected(step.error());
            }
            loop.step = *step;
        } else if (word == "envelope=none" && shape->name == "wave") {
            loop.waveEnvelope = false;
        } else if (shape->name == "along" && loop.path.empty() && !word.contains('=')) {
            loop.path = std::string{word.starts_with('#') ? word.substr(1UZ) : word};
        } else if (word.starts_with("delay=")) {
            const std::optional<float> seconds = parseSeconds(word.substr(6UZ));
            if (!seconds) [[unlikely]] {
                return rejected("'{}' is no delay in seconds", word.substr(6UZ));
            }
            loop.delaySeconds = *seconds;
        } else if (word.starts_with("phase=")) {
            const std::optional<float> fraction = finiteNumber(word.substr(6UZ));
            if (!fraction) [[unlikely]] {
                return rejected("'{}' is no fraction of a cycle", word.substr(6UZ));
            }
            loop.phase = *fraction;
        } else [[unlikely]] {
            return rejected("'{}' is no option of a loop (on=, repeat=, yoyo, step=, delay=, phase=)", word);
        }
    }
    if (loop.numbers.size() < shape->fewest || loop.numbers.size() > shape->most || (shape->most == 4UZ && loop.numbers.size() == 3UZ)) [[unlikely]] {
        return rejected("is written `{}`", shape->written);
    }
    if (shape->name == "along" && loop.path.empty()) [[unlikely]] {
        return rejected("names no outline to circle along: `along <path> period`");
    }
    const std::vector<std::size_t> periodNumbers = loop.motion == AnimationPlan::Loop::Motion::move ? std::vector{2UZ} : loop.motion == AnimationPlan::Loop::Motion::rings || loop.motion == AnimationPlan::Loop::Motion::wave ? std::vector{0UZ, 1UZ} : loop.motion == AnimationPlan::Loop::Motion::along ? std::vector{0UZ} : std::vector{1UZ};
    const bool                     periodTracked = std::ranges::any_of(periodNumbers, [&loop](std::size_t at) { return at < loop.tracked.size() && !loop.tracked[at].empty(); });
    if (!periodTracked && !(loop.period() > 0.0f)) [[unlikely]] {
        return rejected("needs a period longer than nothing");
    }
    return loop;
}

[[nodiscard]] std::expected<std::vector<AnimationPlan::StepRule>, std::string> rulesOf(std::string_view stepText, std::string_view value) {
    const std::expected<int, std::string> step = stepOf(stepText);
    if (!step) [[unlikely]] {
        return std::unexpected(step.error());
    }
    constexpr std::array<std::string_view, 5UZ> kVerbs{"start", "stop", "pause", "resume", "seek"};
    std::vector<AnimationPlan::StepRule>        rules;
    for (const auto part : value | std::views::split(';')) {
        std::vector<std::string_view> words = wordsOf(std::string_view{part});
        if (words.empty()) {
            continue;
        }
        const auto verb = std::ranges::find(kVerbs, words.front());
        if (verb == kVerbs.end()) [[unlikely]] {
            return rejected("'{}' is no rule ({})", words.front(), listOf(kVerbs));
        }
        AnimationPlan::StepRule rule{.step = *step, .verb = static_cast<AnimationPlan::StepRule::Verb>(verb - kVerbs.begin()), .names = {}};
        words.erase(words.begin());
        if (rule.verb == AnimationPlan::StepRule::Verb::seek) {
            const std::optional<float> seconds = words.empty() ? std::nullopt : parseSeconds(words.back());
            if (!seconds) [[unlikely]] {
                return rejected("`seek` is written `seek <loop> <seconds>`");
            }
            rule.seekSeconds = *seconds;
            words.pop_back();
        }
        for (const std::string_view word : words) {
            std::ranges::move(idsOf(word), std::back_inserter(rule.names));
        }
        if (rule.names.empty()) [[unlikely]] {
            return rejected("`{}` names no loop", *verb);
        }
        rules.push_back(std::move(rule));
    }
    return rules;
}

[[nodiscard]] std::expected<AnimationPlan::Track, std::string> trackOf(std::string_view named, std::string_view value) {
    AnimationPlan::Track track;
    // `track amplitude:` names a value; `track ring-* opacity:` drives elements, its last word the property
    const std::vector<std::string_view> head = wordsOf(named);
    if (head.size() == 1UZ) {
        track.name = std::string{head.front()};
    } else {
        const std::expected<AnimationPlan::Property, std::string> property = propertyOf(head.back());
        if (!property) [[unlikely]] {
            return std::unexpected(property.error());
        }
        track.property = *property;
        for (const std::string_view id : head | std::views::take(head.size() - 1UZ)) {
            std::ranges::move(idsOf(id), std::back_inserter(track.ids));
        }
    }
    const bool colour = track.name.empty() && (track.property == AnimationPlan::Property::fill || track.property == AnimationPlan::Property::stroke);
    for (const std::string_view part : partsOf(value)) {
        std::vector<std::string_view> words = wordsOf(part);
        while (!words.empty() && (words.back().contains('=') || words.back() == "repeat")) {
            const std::string_view word = words.back();
            words.pop_back();
            if (word == "repeat") {
                track.repeat = true;
            } else if (word == "ease=linear" || word == "ease=smooth" || word == "ease=hold") {
                track.between = word == "ease=linear" ? AnimationPlan::Track::Between::linear : word == "ease=smooth" ? AnimationPlan::Track::Between::smooth : AnimationPlan::Track::Between::hold;
            } else if (word.starts_with("step=")) {
                const auto step = stepOf(word.substr(5UZ));
                if (!step) [[unlikely]] {
                    return std::unexpected(step.error());
                }
                track.step = *step;
            } else [[unlikely]] {
                return rejected("'{}' is no option of a track (ease=linear|smooth|hold, repeat, step=)", word);
            }
        }
        if (words.empty()) {
            continue;
        }
        const std::optional<float> seconds = parseSeconds(words.front());
        if (!seconds || words.size() < 2UZ) [[unlikely]] {
            return rejected("'{}' is no key `<seconds> <value>`", trim(part));
        }
        AnimationPlan::Track::Key key{.seconds = *seconds};
        for (const std::string_view word : words | std::views::drop(1UZ)) {
            if (colour) {
                key.colour = std::string{word};
            } else if (const std::optional<float> number = finiteNumber(word)) {
                key.numbers.push_back(*number);
            } else [[unlikely]] {
                return rejected("'{}' is no number", word);
            }
        }
        if (colour && words.size() != 2UZ) [[unlikely]] {
            return rejected("{} s: a colour track's key is one colour", key.seconds);
        }
        if (const PropertyShape& shape = kPropertyShapes[static_cast<std::size_t>(std::to_underlying(track.property))]; track.name.empty() && !colour && track.property != AnimationPlan::Property::d && key.numbers.size() != shape.numberCount && key.numbers.size() != shape.otherNumberCount) [[unlikely]] {
            return rejected("{} s: a key of `{}` is written `{}`", key.seconds, shape.name, shape.written);
        }
        if (track.name.empty() && track.property == AnimationPlan::Property::d) {
            if (key.numbers.size() < 4UZ || key.numbers.size() % 2UZ != 0UZ) [[unlikely]] {
                return rejected("{} s: path data is pairs of numbers, x y, two points at least", key.seconds);
            }
            if (key.numbers.size() / 2UZ > kMostPathPoints) [[unlikely]] {
                return rejected("{} s: {} points, more than the {} a key may hold", key.seconds, key.numbers.size() / 2UZ, kMostPathPoints);
            }
            if (!track.keys.empty() && key.numbers.size() != track.keys.front().numbers.size()) [[unlikely]] {
                return rejected("{} s: {} points, where its first key has {}; every key moves the same points", key.seconds, key.numbers.size() / 2UZ, track.keys.front().numbers.size() / 2UZ);
            }
        }
        if (!track.keys.empty() && key.seconds <= track.keys.back().seconds) [[unlikely]] {
            return rejected("its keys go forward in time; {} s comes after {} s", key.seconds, track.keys.back().seconds);
        }
        track.keys.push_back(std::move(key));
    }
    if (track.keys.empty()) [[unlikely]] {
        return rejected("has no key `<seconds> <value>`");
    }
    return track;
}

} // namespace

TrackSample trackAt(const AnimationPlan::Track& track, float seconds) noexcept {
    if (track.keys.size() < 2UZ || !std::isfinite(seconds)) [[unlikely]] {
        return {};
    }
    const float first = track.keys.front().seconds;
    const float last  = track.keys.back().seconds;
    if (track.repeat && last > first) {
        seconds = first + std::fmod(std::max(seconds - first, 0.0f), last - first);
    }
    if (seconds <= first) {
        return {};
    }
    if (seconds >= last) {
        return TrackSample{.key = track.keys.size() - 2UZ, .fraction = 1.0f};
    }
    const std::size_t key    = std::min(static_cast<std::size_t>(std::ranges::upper_bound(track.keys, seconds, {}, &AnimationPlan::Track::Key::seconds) - track.keys.begin()) - 1UZ, track.keys.size() - 2UZ);
    const float       linear = (seconds - track.keys[key].seconds) / (track.keys[key + 1UZ].seconds - track.keys[key].seconds);
    switch (track.between) {
    case AnimationPlan::Track::Between::linear: return TrackSample{.key = key, .fraction = linear};
    case AnimationPlan::Track::Between::smooth: return TrackSample{.key = key, .fraction = smoothstep(linear)};
    case AnimationPlan::Track::Between::hold: return TrackSample{.key = key, .fraction = 0.0f};
    }
    return TrackSample{.key = key, .fraction = linear};
}

float trackSecondsAt(const AnimationPlan::Track& track, std::span<const StepEntry> steps) noexcept {
    if (track.step < 0 || static_cast<std::size_t>(track.step) >= steps.size()) {
        return 0.0f;
    }
    const StepEntry& entry = steps[static_cast<std::size_t>(track.step)];
    if (!entry.played && !track.repeat) {
        return track.keys.empty() ? 0.0f : track.keys.back().seconds;
    }
    return entry.seconds;
}

bool playingAt(const AnimationPlan::Track& track, std::span<const StepEntry> steps) noexcept { return !track.keys.empty() && track.step >= 0 && static_cast<std::size_t>(track.step) < steps.size() && (track.repeat || (steps[static_cast<std::size_t>(track.step)].played && trackSecondsAt(track, steps) < track.keys.back().seconds)); }

float trackValueAt(const AnimationPlan::Track& track, float seconds) noexcept {
    if (track.keys.empty() || track.keys.front().numbers.empty()) {
        return 0.0f;
    }
    if (track.keys.size() == 1UZ) {
        return track.keys.front().numbers.front();
    }
    const TrackSample sample = trackAt(track, seconds);
    const auto        at     = [&track](std::size_t key) { return track.keys[key].numbers.empty() ? 0.0f : track.keys[key].numbers.front(); };
    return std::lerp(at(sample.key), at(sample.key + 1UZ), sample.fraction);
}

float AnimationPlan::Loop::period() const noexcept {
    const auto at = [this](std::size_t index) { return index < numbers.size() ? numbers[index] : 0.0f; };
    switch (motion) {
    case Motion::move: return at(2UZ);
    case Motion::rings: return at(0UZ) > 0.0f ? at(1UZ) / at(0UZ) : 0.0f;
    case Motion::wave: return at(1UZ) > 0.0f ? at(0UZ) / at(1UZ) : 0.0f;
    case Motion::along: return at(0UZ);
    default: return at(1UZ);
    }
}

namespace {

struct LoopClock {
    std::optional<float> seconds;
    bool                 running = false;
};

[[nodiscard]] LoopClock loopClockAt(const AnimationPlan& plan, const AnimationPlan::Loop& loop, std::span<const StepEntry> steps) noexcept {
    const auto           names         = [&loop](const AnimationPlan::StepRule& rule) { return std::ranges::contains(rule.names, loop.name); };
    const bool           startedByRule = std::ranges::any_of(plan.rules, [&](const AnimationPlan::StepRule& rule) { return rule.verb == AnimationPlan::StepRule::Verb::start && names(rule); });
    std::optional<float> seconds;
    bool                 running = false;
    for (std::size_t step = 0UZ; step < steps.size(); ++step) {
        if (!startedByRule && static_cast<int>(step) == loop.step) {
            running = true;
            seconds = 0.0f;
        }
        for (const AnimationPlan::StepRule& rule : plan.rules) {
            if (rule.step != static_cast<int>(step) || !names(rule)) {
                continue;
            }
            switch (rule.verb) {
            case AnimationPlan::StepRule::Verb::start:
                running = true;
                seconds = 0.0f;
                break;
            case AnimationPlan::StepRule::Verb::stop:
                running = false;
                seconds.reset();
                break;
            case AnimationPlan::StepRule::Verb::pause: running = false; break;
            case AnimationPlan::StepRule::Verb::resume: running = seconds.has_value(); break;
            case AnimationPlan::StepRule::Verb::seek: seconds = rule.seekSeconds; break;
            }
        }
        const float secondsInStep = step + 1UZ < steps.size() ? steps[step].seconds - steps[step + 1UZ].seconds : steps[step].seconds;
        if (running && seconds.has_value()) {
            *seconds += std::max(secondsInStep, 0.0f);
        }
    }
    return {.seconds = seconds, .running = running};
}

} // namespace

std::optional<float> loopSecondsAt(const AnimationPlan& plan, const AnimationPlan::Loop& loop, std::span<const StepEntry> steps) noexcept {
    const LoopClock clock = loopClockAt(plan, loop, steps);
    if (!clock.seconds.has_value() || *clock.seconds < loop.delaySeconds) {
        return std::nullopt;
    }
    return *clock.seconds - loop.delaySeconds + loop.phase * loop.period();
}

bool playingAt(const AnimationPlan& plan, const AnimationPlan::Loop& loop, std::span<const StepEntry> steps) noexcept {
    const LoopClock clock = loopClockAt(plan, loop, steps);
    if (!clock.running) {
        return false;
    }
    const std::optional<float> seconds = loopSecondsAt(plan, loop, steps);
    return !loop.repeat.has_value() || !seconds.has_value() || *seconds < static_cast<float>(*loop.repeat) * loop.period();
}

LoopPhase loopPhaseAt(const AnimationPlan::Loop& loop, float seconds) noexcept {
    const float cycles = std::max(seconds, 0.0f) / std::max(loop.period(), 1e-6f);
    if (loop.repeat.has_value() && cycles >= static_cast<float>(*loop.repeat)) {
        const bool forwards = !loop.yoyo || *loop.repeat % 2UZ == 1UZ;
        return LoopPhase{.cycles = static_cast<float>(*loop.repeat), .fraction = forwards ? 1.0f : 0.0f};
    }
    const float whole    = std::floor(cycles);
    const float fraction = cycles - whole;
    const bool  back     = loop.yoyo && std::isfinite(whole) && std::fmod(whole, 2.0f) == 1.0f;
    return LoopPhase{.cycles = cycles, .fraction = back ? 1.0f - fraction : fraction};
}

std::expected<Easing, std::string> easingOf(std::string_view text) {
    text = trim(text);
    using enum Easing::Kind;
    if (text == "linear") {
        return Easing{.kind = linear};
    }
    if (text == "smooth") {
        return Easing{.kind = smooth};
    }
    for (const auto& [name, kind] : {std::pair{std::string_view{"in-out"}, inOut}, std::pair{std::string_view{"in"}, in}, std::pair{std::string_view{"out"}, out}}) {
        if (text == name) {
            return Easing{.kind = kind, .parameters = {2.0f, 0.0f, 0.0f, 0.0f}};
        }
        if (const auto power = argumentsOf(text, name); power) {
            if (power->size() != 1UZ || (*power)[0UZ] <= 0.0f) [[unlikely]] {
                return rejected("'{}' takes one positive power", text);
            }
            return Easing{.kind = kind, .parameters = {(*power)[0UZ], 0.0f, 0.0f, 0.0f}};
        }
    }
    if (const auto points = argumentsOf(text, "cubic-bezier")) {
        if (points->size() != 4UZ || (*points)[0UZ] < 0.0f || (*points)[0UZ] > 1.0f || (*points)[2UZ] < 0.0f || (*points)[2UZ] > 1.0f) [[unlikely]] {
            return rejected("'{}' takes four numbers, the first and third from 0 to 1", text);
        }
        return Easing{.kind = cubicBezier, .parameters = {(*points)[0UZ], (*points)[1UZ], (*points)[2UZ], (*points)[3UZ]}};
    }
    if (const auto spring = argumentsOf(text, "spring")) {
        if (spring->size() != 2UZ || (*spring)[0UZ] <= 0.0f || (*spring)[1UZ] <= 0.0f) [[unlikely]] {
            return rejected("'{}' takes a positive stiffness and a positive damping", text);
        }
        return Easing{.kind = Easing::Kind::spring, .parameters = {(*spring)[0UZ], (*spring)[1UZ], 0.0f, 0.0f}};
    }
    if (const auto count = argumentsOf(text, "steps")) {
        if (count->size() != 1UZ || (*count)[0UZ] < 1.0f || (*count)[0UZ] != std::floor((*count)[0UZ])) [[unlikely]] {
            return rejected("'{}' takes a whole number of steps, at least 1", text);
        }
        return Easing{.kind = steps, .parameters = {(*count)[0UZ], 0.0f, 0.0f, 0.0f}};
    }
    return rejected("'{}' is no easing (linear, smooth, in, out, in-out, cubic-bezier(a,b,c,d), spring(stiffness,damping), steps(n))", text);
}

namespace {

/// a damped spring of unit mass let go one unit from rest at 0, over the time it takes to settle within a thousandth
[[nodiscard]] float springAt(float stiffness, float damping, float t) noexcept {
    const float omega = std::sqrt(stiffness);
    const float zeta  = damping / (2.0f * omega);
    const float decay = std::log(1000.0f);
    if (zeta < 1.0f) {
        const float tau     = t * decay / (zeta * omega);
        const float damped  = omega * std::sqrt(1.0f - zeta * zeta);
        const float falling = std::exp(-zeta * omega * tau);
        return 1.0f - falling * (std::cos(damped * tau) + zeta * omega / damped * std::sin(damped * tau));
    }
    if (zeta == 1.0f) {
        constexpr float kCriticalSettle = 9.233f; // (1 + x) e^-x = 1e-3
        const float     tau             = t * kCriticalSettle / omega;
        return 1.0f - (1.0f + omega * tau) * std::exp(-omega * tau);
    }
    const float root = std::sqrt(zeta * zeta - 1.0f);
    const float slow = omega * (zeta - root);
    const float fast = omega * (zeta + root);
    const float tau  = t * decay / slow;
    return 1.0f - (fast * std::exp(-slow * tau) - slow * std::exp(-fast * tau)) / (fast - slow);
}

/// CSS's cubic-bezier: y where x is `t`, by bisection as x rises from 0 to 1
[[nodiscard]] float bezierAt(const std::array<float, 4UZ>& p, float t) noexcept {
    const auto along = [](float a, float b, float s) { return 3.0f * a * s * (1.0f - s) * (1.0f - s) + 3.0f * b * s * s * (1.0f - s) + s * s * s; };
    float      low   = 0.0f;
    float      high  = 1.0f;
    for (int i = 0; i < 32; ++i) {
        const float middle                               = 0.5f * (low + high);
        (along(p[0UZ], p[2UZ], middle) < t ? low : high) = middle;
    }
    return along(p[1UZ], p[3UZ], 0.5f * (low + high));
}

} // namespace

float eased(const Easing& easing, float t) noexcept {
    if (!(t > 0.0f)) {
        return 0.0f;
    }
    if (t >= 1.0f) {
        return 1.0f;
    }
    const float p = easing.parameters[0UZ];
    switch (easing.kind) {
    case Easing::Kind::linear: return t;
    case Easing::Kind::smooth: return smoothstep(t);
    case Easing::Kind::in: return std::pow(t, p);
    case Easing::Kind::out: return 1.0f - std::pow(1.0f - t, p);
    case Easing::Kind::inOut: return t < 0.5f ? 0.5f * std::pow(2.0f * t, p) : 1.0f - 0.5f * std::pow(2.0f * (1.0f - t), p);
    case Easing::Kind::cubicBezier: return bezierAt(easing.parameters, t);
    case Easing::Kind::spring: return springAt(p, easing.parameters[1UZ], t);
    case Easing::Kind::steps: return std::floor(t * p) / p;
    }
    return t;
}

bool globMatches(std::string_view pattern, std::string_view text) noexcept {
    std::size_t p      = 0UZ;
    std::size_t s      = 0UZ;
    std::size_t star   = std::string_view::npos;
    std::size_t resume = 0UZ;
    while (s < text.size()) {
        if (p < pattern.size() && (pattern[p] == '?' || pattern[p] == text[s])) {
            ++p;
            ++s;
        } else if (p < pattern.size() && pattern[p] == '*') {
            star   = p++;
            resume = s;
        } else if (star != std::string_view::npos) {
            p = star + 1UZ;
            s = ++resume;
        } else {
            return false;
        }
    }
    while (p < pattern.size() && pattern[p] == '*') {
        ++p;
    }
    return p == pattern.size();
}

StepVisit visitAfter(const StepVisit& visit, const Cursor& from, const Cursor& to, bool stepped, std::optional<double> arrivedAt, double now) {
    const bool sameView = visit.viewId == to.viewId && from.viewId == to.viewId;
    StepVisit  after{.viewId = to.viewId, .entries = {}};
    if (stepped && sameView && to.step != from.step) {
        const std::size_t kept = std::min(from.step + 1UZ, to.step);
        after.entries.assign(visit.entries.begin(), visit.entries.begin() + static_cast<std::ptrdiff_t>(std::min(visit.entries.size(), kept)));
        after.entries.resize(kept, {now, false});
        after.entries.resize(to.step + 1UZ, {now, true});
        return after;
    }
    after.entries.assign(to.step + 1UZ, {now, false});
    if (arrivedAt.has_value() && from.viewId != to.viewId) {
        after.entries.front() = {*arrivedAt, true};
    }
    return after;
}

StepVisit visitSeen(StepVisit visit, const Cursor& to, double now) {
    if (visit.viewId != to.viewId) {
        visit = StepVisit{.viewId = to.viewId, .entries = {}};
    }
    visit.entries.resize(std::max(visit.entries.size(), to.step + 1UZ), {now, false});
    return visit;
}

std::vector<StepEntry> stepClockOf(const StepVisit& visit, std::size_t step, double now) {
    std::vector<StepEntry> steps(step + 1UZ);
    for (std::size_t index = 0UZ; index < std::min(steps.size(), visit.entries.size()); ++index) {
        steps[index] = StepEntry{.seconds = static_cast<float>(now - visit.entries[index].enteredAt), .played = visit.entries[index].played};
    }
    return steps;
}

float progressAt(const Timing& timing, float slideSeconds, float lateBy, std::span<const StepEntry> steps) noexcept {
    if (timing.step < 0 || static_cast<std::size_t>(timing.step) >= steps.size()) {
        return 0.0f;
    }
    const StepEntry& entry = steps[static_cast<std::size_t>(timing.step)];
    if (!entry.played) {
        return 1.0f;
    }
    const float seconds = timing.durationSeconds.value_or(slideSeconds);
    const float into    = entry.seconds - timing.delaySeconds - lateBy;
    if (seconds <= 0.0f) {
        return into >= 0.0f ? 1.0f : 0.0f;
    }
    return eased(timing.ease, into / seconds);
}

bool playingAt(const Timing& timing, float slideSeconds, float lateBy, std::span<const StepEntry> steps) noexcept {
    if (timing.step < 0 || static_cast<std::size_t>(timing.step) >= steps.size()) {
        return false;
    }
    const StepEntry& entry = steps[static_cast<std::size_t>(timing.step)];
    return entry.played && entry.seconds - timing.delaySeconds - lateBy < timing.durationSeconds.value_or(slideSeconds);
}

bool AnimationPlan::shapesMorph(std::span<const std::string> ids) const noexcept {
    const auto aSide = [this](const std::string& id) { return std::ranges::any_of(morphs, [&id](const Morph& morph) { return morph.from == id || morph.to == id; }); };
    return !ids.empty() && std::ranges::all_of(ids, aSide);
}

bool AnimationPlan::animates(std::string_view id) const noexcept {
    const auto named = [id](std::span<const std::string> globs) { return std::ranges::any_of(globs, [id](const std::string& glob) { return globMatches(glob, id); }); };
    return std::ranges::any_of(tweens, [&](const Tween& tween) { return named(tween.ids); }) || std::ranges::any_of(alongs, [&](const Along& along) { return !shapesMorph(along.ids) && named(along.ids); }) || std::ranges::any_of(draws, [&](const Draw& draw) { return named(draw.ids); }) || std::ranges::any_of(loops, [&](const Loop& loop) { return named(loop.ids); }) || std::ranges::any_of(tracks, [&](const Track& track) { return track.name.empty() && named(track.ids); }) || std::ranges::any_of(parallaxes, [&](const Parallax& parallax) { return named(parallax.ids); });
}

bool AnimationPlan::hasTimeline() const noexcept {
    return !tweens.empty() || !draws.empty() || !loops.empty() || !parallaxes.empty() || std::ranges::any_of(tracks, [](const Track& track) { return track.name.empty(); }) || std::ranges::any_of(alongs, [this](const Along& along) { return !shapesMorph(along.ids); });
}

void limitNotes(std::vector<std::string>& notes) {
    if (notes.size() > kMostNotes) [[unlikely]] {
        const std::size_t more = notes.size() - kMostNotes;
        notes.resize(kMostNotes);
        notes.push_back(std::format("... and {} more", more));
    }
}

AnimationPlan planOf(std::span<const std::pair<std::string, std::string>> fields) {
    AnimationPlan plan;
    if (fields.size() > kMostLines) [[unlikely]] {
        plan.notes.push_back(std::format("{} lines, more than the {} a plan reads; the rest are ignored", fields.size(), kMostLines));
        fields = fields.first(kMostLines);
    }
    for (const auto& [key, value] : fields) {
        const std::string_view verb  = slice(key, 0UZ, key.find(' '));
        const std::string_view named = trim(slice(key, verb.size()));
        const auto             note  = [&](std::string_view why) { plan.notes.push_back(std::format("`{}: {}` {}", key, value, why)); };
        const auto             keep  = [&](auto parsed, auto& into) {
            if (!parsed) {
                note(parsed.error());
            } else if constexpr (std::same_as<std::remove_cvref_t<decltype(*parsed)>, std::remove_cvref_t<decltype(into)>>) {
                std::ranges::move(*parsed, std::back_inserter(into));
            } else {
                into.push_back(std::move(*parsed));
            }
        };

        if (verb == "source" && named.empty()) {
            plan.source = value;
        } else if (verb == "morph" && named.empty()) {
            keep(morphsOf(value), plan.morphs);
        } else if (verb == "tween" && !named.empty()) {
            keep(tweenOf(idsOf(named), value), plan.tweens);
        } else if ((verb == "along" || verb == "draw") && !named.empty()) {
            Timing                     timing;
            std::string                path;
            bool                       turns = false;
            bool                       byX   = false;
            std::optional<std::string> problem;
            for (const std::string_view word : wordsOf(value)) {
                const auto timed = readTiming(word, timing);
                if (!timed) {
                    problem = timed.error();
                } else if (*timed) {
                    continue;
                } else if (verb == "along" && word == "rotate=auto") {
                    turns = true;
                } else if (verb == "draw" && word == "by=x") {
                    byX = true;
                } else if (verb == "along" && path.empty() && !word.contains('=')) {
                    path = std::string{word.starts_with('#') ? word.substr(1UZ) : word};
                } else {
                    problem = std::format("'{}' is no option here (dur=, delay=, ease=, step=, {})", word, verb == "along" ? "rotate=auto" : "by=x");
                }
            }
            if (!problem && verb == "along" && path.empty()) {
                problem = "names no path to move along";
            }
            if (problem) {
                note(*problem);
            } else if (verb == "along") {
                plan.alongs.push_back(AnimationPlan::Along{.ids = idsOf(named), .path = std::move(path), .turns = turns, .timing = timing});
            } else {
                plan.draws.push_back(AnimationPlan::Draw{.ids = idsOf(named), .timing = timing, .byX = byX});
            }
        } else if (verb == "stagger" && named.empty()) {
            keep(staggerOf(value), plan.staggers);
        } else if (verb == "loop" && !named.empty()) {
            keep(loopOf(named, value), plan.loops);
        } else if (verb == "step" && !named.empty()) {
            keep(rulesOf(named, value), plan.rules);
        } else if (verb == "track" && !named.empty()) {
            keep(trackOf(named, value), plan.tracks);
        } else if (verb == "tracks" && named.empty()) {
            plan.tracksFile = value;
        } else if (verb == "parallax" && !named.empty()) {
            if (const std::optional<float> factor = parseNumber<float>(value)) {
                plan.parallaxes.push_back(AnimationPlan::Parallax{.ids = idsOf(named), .factor = *factor});
            } else {
                note("is written `parallax <ids>: <factor>`, 1 moving with the drawing, 0 fixed on the screen");
            }
        } else {
            note(std::format("is no animation line ({})", listOf(kLineNames)));
        }
    }
    limitNotes(plan.notes);
    return plan;
}

SidecarLines sidecarLinesOf(std::string_view text, std::string_view path) {
    SidecarLines lines;
    if (text.size() > kSidecarMostBytes) {
        lines.notes.push_back(std::format("{}: holds {} bytes, more than the {} a sidecar may; it is not read", path, text.size(), kSidecarMostBytes));
        return lines;
    }
    // each line keeps its number, a refused one blank, so the parser's line is the sidecar's
    std::string body   = ":::animate\n";
    std::size_t number = 0UZ;
    for (const auto part : text | std::views::split('\n')) {
        std::string_view line{part};
        ++number;
        if (const std::string_view trimmed = trim(line); trimmed.starts_with(":::") || trimmed.starts_with('#')) {
            lines.notes.push_back(std::format("{}:{}: '{}' is no animation line (a comment is written `%%`)", path, number, trimmed));
            line = {};
        }
        body.append(line);
        body += '\n';
    }
    body += ":::\n";
    const Document document = parseMarkdown(body);
    if (!document.blocks.empty()) {
        lines.fields = document.blocks.front().fields;
    }
    for (const std::string& warning : document.warnings) {
        // "line N: …" of the wrapped text is line N - 1 of the sidecar
        const std::size_t colon = warning.find(':');
        const auto        at    = warning.starts_with("line ") && colon != std::string::npos ? parseNumber<std::size_t>(std::string_view{warning}.substr(5UZ, colon - 5UZ)) : std::nullopt;
        lines.notes.push_back(at.has_value() && *at > 1UZ ? std::format("{}:{}:{}", path, *at - 1UZ, warning.substr(colon + 1UZ)) : std::format("{}: {}", path, warning));
    }
    limitNotes(lines.notes);
    return lines;
}

PathPose poseAlong(const Ring& ring, float fraction) noexcept {
    const std::size_t count = ring.points.size();
    if (count == 0UZ) {
        return {};
    }
    if (count == 1UZ) {
        return PathPose{.at = ring.points.front()};
    }
    const std::size_t segments = ring.closed ? count : count - 1UZ;
    const float       along    = std::clamp(fraction, 0.0f, 1.0f) * static_cast<float>(segments);
    const std::size_t index    = std::min(static_cast<std::size_t>(along), segments - 1UZ);
    const float       within   = along - static_cast<float>(index);
    const Point       a        = ring.points[index];
    const Point       b        = ring.points[(index + 1UZ) % count];
    return PathPose{.at = Point{.x = a.x + (b.x - a.x) * within, .y = a.y + (b.y - a.y) * within}, .angleRadians = std::atan2(b.y - a.y, b.x - a.x)};
}

float linearOf(float encoded) noexcept { return encoded <= 0.04045f ? encoded / 12.92f : std::pow((encoded + 0.055f) / 1.055f, 2.4f); }

float encodedOf(float linear) noexcept { return linear <= 0.0031308f ? linear * 12.92f : 1.055f * std::pow(linear, 1.0f / 2.4f) - 0.055f; }

Colour interpolate(const Colour& from, const Colour& to, float t) noexcept {
    const auto mixed = [t](float a, float b) { return encodedOf(std::lerp(linearOf(a), linearOf(b), t)); };
    return Colour{.r = mixed(from.r, to.r), .g = mixed(from.g, to.g), .b = mixed(from.b, to.b), .a = std::lerp(from.a, to.a, t)};
}

} // namespace gr::present
