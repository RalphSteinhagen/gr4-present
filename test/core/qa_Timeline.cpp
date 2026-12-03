#include <boost/ut.hpp>

#include <gr4-present/Timeline.hpp>

#include <cmath>
#include <format>
#include <limits>
#include <numbers>

using namespace boost::ut;
using namespace gr::present;

namespace {

using Fields = std::vector<std::pair<std::string, std::string>>;

[[nodiscard]] Easing easing(std::string_view text) { return easingOf(text).value_or(Easing{.kind = Easing::Kind::linear}); }

} // namespace

const suite<"Timeline: easing"> easings = [] {
    "every easing is exactly 0 at 0 and exactly 1 at 1, and held outside"_test = [] {
        for (const std::string_view text : {"linear", "smooth", "in", "out", "in-out", "in(3)", "out(0.5)", "in-out(4)", "cubic-bezier(0.42, 0, 0.58, 1)", "cubic-bezier(0.3,-0.5,0.7,1.5)", "spring(100,10)", "spring(100,20)", "spring(100,40)", "steps(4)"}) {
            expect(easingOf(text).has_value()) << text;
            const Easing e = easing(text);
            expect(eased(e, 0.0f) == 0.0f and eased(e, 1.0f) == 1.0f) << text;
            expect(eased(e, -0.5f) == 0.0f and eased(e, 1.5f) == 1.0f) << text;
        }
    };

    "known points: smoothstep, powers and their mirror"_test = [] {
        expect(approx(eased(easing("smooth"), 0.25f), 0.15625f, 1e-6f));
        expect(approx(eased(easing("in"), 0.5f), 0.25f, 1e-6f));
        expect(approx(eased(easing("out"), 0.5f), 0.75f, 1e-6f));
        expect(approx(eased(easing("in-out(3)"), 0.25f), 0.0625f, 1e-6f));
        expect(approx(eased(easing("in-out(3)"), 0.75f), 0.9375f, 1e-6f));
        expect(approx(eased(easing("linear"), 0.3f), 0.3f, 1e-7f));
    };

    "cubic-bezier: the straight one is linear, CSS's ease-in-out is symmetric about its middle"_test = [] {
        for (const float t : {0.1f, 0.37f, 0.8f}) {
            expect(approx(eased(easing("cubic-bezier(0.25,0.25,0.75,0.75)"), t), t, 1e-4f)) << t;
            expect(approx(eased(easing("cubic-bezier(0.42,0,0.58,1)"), t) + eased(easing("cubic-bezier(0.42,0,0.58,1)"), 1.0f - t), 1.0f, 1e-4f)) << t;
        }
        expect(approx(eased(easing("cubic-bezier(0.42,0,0.58,1)"), 0.5f), 0.5f, 1e-4f));
    };

    "steps(4) holds each quarter and jumps at its end"_test = [] {
        expect(eased(easing("steps(4)"), 0.24f) == 0.0f);
        expect(eased(easing("steps(4)"), 0.3f) == 0.25f);
        expect(eased(easing("steps(4)"), 0.99f) == 0.75f);
    };

    "a soft spring overshoots and settles; a stiff, damped one does not overshoot"_test = [] {
        float highest = 0.0f;
        float last    = 0.0f;
        bool  rising  = true;
        for (int i = 1; i < 1000; ++i) {
            const float overdamped = eased(easing("spring(100,40)"), static_cast<float>(i) / 1000.0f);
            rising                 = rising && overdamped >= last;
            last                   = overdamped;
            highest                = std::max(highest, eased(easing("spring(100,5)"), static_cast<float>(i) / 1000.0f));
        }
        expect(highest > 1.1f) << "the soft spring overshoots";
        expect(rising and last > 0.99f) << "the damped one rises to its end";
        expect(approx(eased(easing("spring(100,5)"), 0.999f), 1.0f, 2e-3f)) << "settled within a thousandth";
    };

    "an easing that cannot be read says what it is not"_test = [] {
        for (const std::string_view text : {"bounce", "in()", "in(-1)", "cubic-bezier(1.2,0,0.5,1)", "cubic-bezier(0,0,1)", "spring(100,0)", "steps(2.5)", "steps(0)"}) {
            expect(!easingOf(text).has_value()) << text;
        }
        expect(easingOf("bounce").error().contains("linear, smooth")) << "it lists what there is";
    };
};

const suite<"Timeline: globs and progress"> progress = [] {
    "a glob: * any run, ? one character"_test = [] {
        expect(globMatches("dot-*", "dot-1") and globMatches("dot-*", "dot-") and globMatches("*", "anything"));
        expect(globMatches("bar-?", "bar-3") and !globMatches("bar-?", "bar-10"));
        expect(globMatches("a*b*c", "a-x-b-y-c") and !globMatches("a*b*c", "a-x-c"));
        expect(globMatches("wheel", "wheel") and !globMatches("wheel", "wheels"));
    };

    "a tween waits for its step, plays from the step's entry, and shows its end once the step is settled"_test = [] {
        const Timing timing{.step = 1, .delaySeconds = 0.5f, .durationSeconds = 2.0f, .ease = Easing{.kind = Easing::Kind::linear}};
        expect(progressAt(timing, 1.0f, 0.0f, std::vector<StepEntry>{{.seconds = 9.0f, .played = true}}) == 0.0f) << "step 1 not reached";
        expect(progressAt(timing, 1.0f, 0.0f, std::vector<StepEntry>{{.seconds = 9.0f, .played = true}, {.seconds = 0.4f, .played = true}}) == 0.0f) << "inside the delay";
        expect(approx(progressAt(timing, 1.0f, 0.0f, std::vector<StepEntry>{{.seconds = 9.0f, .played = true}, {.seconds = 1.5f, .played = true}}), 0.5f, 1e-6f));
        expect(progressAt(timing, 1.0f, 0.0f, std::vector<StepEntry>{{.seconds = 9.0f, .played = true}, {.seconds = 0.0f, .played = false}}) == 1.0f) << "settled";
    };

    "a stagger is a later start; a tween without its own duration takes the slide's"_test = [] {
        const Timing                 timing{.ease = Easing{.kind = Easing::Kind::linear}};
        const std::vector<StepEntry> arrived{{.seconds = 1.0f, .played = true}};
        expect(approx(progressAt(timing, 4.0f, 0.0f, arrived), 0.25f, 1e-6f));
        expect(approx(progressAt(timing, 4.0f, 0.6f, arrived), 0.1f, 1e-6f));
        expect(progressAt(Timing{.durationSeconds = 0.0f}, 4.0f, 0.0f, arrived) == 1.0f) << "dur=0 is at once";
    };
};

const suite<"Timeline: the options each kind of line takes, and no other's"> options = [] {
    const auto noteOf = [](std::string key, std::string value) {
        const AnimationPlan plan = planOf(Fields{{std::move(key), std::move(value)}});
        return plan.notes.empty() ? std::string{} : plan.notes.front();
    };
    struct Line {
        std::string key;
        std::string value;
    };
    struct Refusal {
        std::string key;
        std::string value;
        std::string note;
    };
    struct Case {
        std::string          name;
        std::vector<Line>    accepted;
        std::vector<Refusal> refused;
    };
    const std::vector<Case> cases{
        {"a tween takes the timing and nothing else", {{"tween box", "opacity 0 dur=1 delay=0.2 ease=linear step=1"}}, {{"tween box", "opacity 0 repeat=2", "`tween box: opacity 0 repeat=2` 'repeat=2' is no option (dur=, delay=, ease=, step=)"}}},
        {"a morph takes start= and mode=, not the timing", {{"morph", "a -> b start=3 mode=rotational"}}, {{"morph", "a -> b dur=1", "`morph: a -> b dur=1` 'dur=1' is no morph option (start=, mode=linear, mode=rotational)"}}},
        {"an along takes the timing and rotate=auto; a draw the timing alone", {{"along dot", "arc rotate=auto dur=2 step=1"}, {"draw trace", "dur=2 by=x"}}, {{"along dot", "arc yoyo=1", "`along dot: arc yoyo=1` 'yoyo=1' is no option here (dur=, delay=, ease=, step=, rotate=auto)"}, {"draw curve", "rotate=auto", "`draw curve: rotate=auto` 'rotate=auto' is no option here (dur=, delay=, ease=, step=, by=x)"}}},
        {"a loop takes on=, repeat=, yoyo, infinite and step=, not dur=", {{"loop spin", "rotate 360 4 on=wheel repeat=3 yoyo step=1"}, {"loop spin", "rotate 360 4 infinite"}, {"loop spin", "rotate 360 4 delay=1.5 phase=0.25"}}, {{"loop spin", "rotate 360 4 dur=1", "`loop spin: rotate 360 4 dur=1` 'dur=1' is no option of a loop (on=, repeat=, yoyo, step=, delay=, phase=)"}}},
        {"a track takes ease=linear|smooth|hold, repeat and step=, not dur=", {{"track amplitude", "0 0, 1 1 ease=hold repeat step=2"}}, {{"track amplitude", "0 0, 1 1 dur=1", "`track amplitude: 0 0, 1 1 dur=1` 'dur=1' is no option of a track (ease=linear|smooth|hold, repeat, step=)"}}},
        {"a stagger takes from= and reads every other word as ids and its seconds", {{"stagger", "bar-* 0.2 from=10,20"}}, {{"stagger", "bar-* 0.2 from=10", "`stagger: bar-* 0.2 from=10` '10' is no point `from=x,y`"}}},
    };
    for (const Case& c : cases) {
        test(c.name) = [&] {
            for (const Line& line : c.accepted) {
                expect(noteOf(line.key, line.value).empty()) << line.key << ": " << line.value;
            }
            for (const Refusal& refusal : c.refused) {
                expect(eq(noteOf(refusal.key, refusal.value), refusal.note));
            }
        };
    }
};

const suite<"Timeline: the lines of :::animate"> lines = [] {
    "a morph line and a stagger of its targets"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"morph", "dot-* -> bar-*"}, {"stagger", "bar-* 0.08"}});
        expect(plan.notes.empty()) << std::format("{}", plan.notes);
        expect(fatal(plan.morphs.size() == 1UZ) and plan.morphs[0].from == "dot-*" and plan.morphs[0].to == "bar-*");
        expect(fatal(plan.staggers.size() == 1UZ) and plan.staggers[0].ids == std::vector<std::string>{"bar-*"} and approx(plan.staggers[0].seconds, 0.08f, 1e-6f));
    };

    "morph pairs with their own start and mode, separated by commas"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"morph", "circle -> square start=3, a->b mode=rotational"}});
        expect(plan.notes.empty());
        expect(fatal(plan.morphs.size() == 2UZ));
        expect(plan.morphs[0].from == "circle" and plan.morphs[0].to == "square" and plan.morphs[0].options.startIndex == std::optional<std::size_t>{3UZ});
        expect(plan.morphs[1].from == "a" and plan.morphs[1].to == "b" and plan.morphs[1].options.mode == MorphMode::rotational);
    };

    "tweens: numbers, a from before ->, a colour as written, and the timing options"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"tween car", "move 400 0 dur=1.2 ease=out(3)"}, {"tween #needle, hand-*", "rotate 0 -> 90 800 450 step=2 delay=0.5"}, {"tween bar-*", "fill #ff8800 -> rgb(0, 128, 255) ease=cubic-bezier(0.2, 0, 0.4, 1)"}, {"tween dot", "opacity 0"}});
        expect(plan.notes.empty()) << std::format("{}", plan.notes);
        expect(fatal(plan.tweens.size() == 4UZ));
        const AnimationPlan::Tween& car = plan.tweens[0];
        expect(car.ids == std::vector<std::string>{"car"} and car.property == AnimationPlan::Property::move and car.to == std::vector{400.0f, 0.0f} and car.from.empty());
        expect(car.timing.durationSeconds == std::optional{1.2f} and car.timing.ease == Easing{.kind = Easing::Kind::out, .parameters = {3.0f, 0.0f, 0.0f, 0.0f}});
        const AnimationPlan::Tween& needle = plan.tweens[1];
        expect(needle.ids == std::vector<std::string>{"needle", "hand-*"} and needle.from == std::vector{0.0f} and needle.to == std::vector{90.0f, 800.0f, 450.0f});
        expect(needle.timing.step == 2 and needle.timing.delaySeconds == 0.5f);
        const AnimationPlan::Tween& bars = plan.tweens[2];
        expect(bars.property == AnimationPlan::Property::fill and bars.fromColour == "#ff8800" and bars.toColour == "rgb(0, 128, 255)" and bars.timing.ease.kind == Easing::Kind::cubicBezier);
        expect(plan.tweens[3].property == AnimationPlan::Property::opacity and plan.tweens[3].to == std::vector{0.0f});
    };

    "along and draw"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"along marker", "#hyperbola rotate=auto dur=3 ease=linear"}, {"draw hyperbola", "dur=3 ease=linear"}, {"along dot-*", "arc"}});
        expect(plan.notes.empty()) << std::format("{}", plan.notes);
        expect(fatal(plan.alongs.size() == 2UZ) and fatal(plan.draws.size() == 1UZ));
        expect(plan.alongs[0].path == "hyperbola" and plan.alongs[0].turns and plan.alongs[0].timing.durationSeconds == std::optional{3.0f});
        expect(plan.alongs[1].path == "arc" and !plan.alongs[1].turns);
        expect(plan.draws[0].ids == std::vector<std::string>{"hyperbola"} and plan.draws[0].timing.ease.kind == Easing::Kind::linear);
    };

    "the source line, and a stagger from a point"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"source", "figures/car.svg"}, {"stagger", "dot-1, dot-2 dot-3 0.1 from=800,450"}});
        expect(plan.notes.empty());
        expect(plan.source == "figures/car.svg");
        expect(fatal(plan.staggers.size() == 1UZ) and plan.staggers[0].ids.size() == 3UZ and plan.staggers[0].from == std::optional{Point{.x = 800.0f, .y = 450.0f}});
    };

    "which ids a plan animates: those a tween, along or draw names, through globs; not a morph's, not a path"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"tween dot-*", "opacity 0"}, {"along marker", "track"}, {"draw curve", ""}, {"morph", "a -> b"}});
        expect(plan.animates("dot-7") and plan.animates("marker") and plan.animates("curve"));
        expect(!plan.animates("track") and !plan.animates("a") and !plan.animates("b") and !plan.animates("dots"));
    };

    "a stagger or along naming exactly a morph's side shapes the morph; any other line is the slide's own"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"morph", "dot-* -> bar-*"}, {"stagger", "bar-* 0.08"}, {"along dot-*", "arc"}, {"along marker", "track"}});
        expect(plan.shapesMorph(plan.staggers[0].ids) and plan.shapesMorph(plan.alongs[0].ids) and not plan.shapesMorph(plan.alongs[1].ids));
        expect(not plan.shapesMorph(std::vector<std::string>{"dot-1"})) << "a side is named as the morph line names it";
        expect(not plan.animates("dot-3") and plan.animates("marker"));
        expect(plan.hasTimeline());
        expect(not planOf(Fields{{"morph", "dot-* -> bar-*"}, {"along dot-*", "arc"}, {"stagger", "dot-* 0.1"}}).hasTimeline()) << "only the morph moves";
    };

    "a line that cannot be read is quoted with what is wrong, and the rest is read"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"tween x", "wobble 3"}, {"tween x", "move 3"}, {"tween x", "move 1 2 dur=fast"}, {"tween x", "fill #fff -> #000 -> #888"}, {"wiggle x", "3"}, {"along y", "dur=2"}, {"morph", "a b"}, {"stagger", "0.1"}, {"parallax trees", "far"}, {"tween ok", "opacity 0.5 ease=bounce"}, {"tween fine", "scale 2"}});
        expect(fatal(plan.notes.size() == 10UZ)) << plan.notes.size();
        expect(plan.notes[0].starts_with("`tween x: wobble 3`") and plan.notes[0].contains("is no property"));
        expect(plan.notes[1].contains("move dx dy"));
        expect(plan.notes[2].contains("'fast' is no duration"));
        expect(plan.notes[3].contains("two `->`"));
        expect(plan.notes[4].contains("is no animation line"));
        expect(plan.notes[5].contains("names no path"));
        expect(plan.notes[6].contains("from -> to"));
        expect(plan.notes[7].contains("stagger: <ids> <seconds>"));
        expect(plan.notes[8].contains("parallax <ids>: <factor>"));
        expect(plan.notes[9].contains("'bounce' is no easing"));
        expect(plan.tweens.size() == 1UZ and plan.tweens[0].property == AnimationPlan::Property::scale);
    };
};

const suite<"Timeline: loops and the rules of steps"> loops = [] {
    "an `along` loop circles an outline once a period; a `wave` may keep its amplitude to its ends"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"loop ion-7", "along #orbit 2.5 phase=0.3"}, {"loop string", "wave 90 30 8 envelope=none"}, {"loop lost", "along 3"}});
        expect(fatal(plan.loops.size() == 2UZ));
        expect(plan.loops[0].motion == AnimationPlan::Loop::Motion::along and plan.loops[0].path == "orbit" and approx(plan.loops[0].period(), 2.5f, 1e-6f) and approx(plan.loops[0].phase, 0.3f, 1e-6f));
        expect(not plan.loops[1].waveEnvelope);
        expect(fatal(plan.notes.size() == 1UZ) and plan.notes[0].contains("names no outline to circle along")) << std::format("{}", plan.notes);
    };
    "a loop starts `delay=` seconds after its step, at rest before; `phase=` starts it that far into a cycle"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"loop ring", "rings 100 50 delay=2"}, {"loop turn", "rotate 360 4 phase=0.25"}});
        expect(fatal(plan.notes.empty())) << std::format("{}", plan.notes);
        const std::vector<StepEntry> early{{.seconds = 1.5f, .played = true}};
        const std::vector<StepEntry> later{{.seconds = 3.0f, .played = true}};
        expect(not loopSecondsAt(plan, plan.loops[0], early).has_value()) << "not yet started";
        expect(approx(*loopSecondsAt(plan, plan.loops[0], later), 1.0f, 1e-5f));
        expect(approx(*loopSecondsAt(plan, plan.loops[1], early), 1.5f + 0.25f * 4.0f, 1e-5f)) << "a quarter of the 4 s cycle ahead";
    };

    "a tween and a track drive a circle's radius and an ellipse's radii"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"tween front", "r 4 -> 900 dur=2"}, {"track spot rx", "0 10, 1 20"}, {"tween spot", "ry 30"}});
        expect(fatal(plan.notes.empty())) << std::format("{}", plan.notes);
        expect(plan.tweens[0].property == AnimationPlan::Property::r and plan.tweens[0].from == std::vector{4.0f} and plan.tweens[0].to == std::vector{900.0f});
        expect(plan.tracks[0].property == AnimationPlan::Property::rx and plan.tweens[1].property == AnimationPlan::Property::ry);
    };
    "loops by name or on=, finite and yoyo, and a step rule that stops two and seeks one"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"loop wheels", "rotate 360 1.2 infinite on=wheel-*"}, {"loop trees-far", "scroll 400 8"}, {"loop body", "rock 2 0.8 yoyo repeat=4 step=1"}, {"step 2", "stop trees-far, trees-near; seek body 0.4"}});
        expect(plan.notes.empty()) << std::format("{}", plan.notes);
        expect(fatal(plan.loops.size() == 3UZ) and fatal(plan.rules.size() == 2UZ));
        const AnimationPlan::Loop& wheels = plan.loops[0];
        expect(wheels.name == "wheels" and wheels.ids == std::vector<std::string>{"wheel-*"} and wheels.motion == AnimationPlan::Loop::Motion::rotate and approx(wheels.period(), 1.2f, 1e-6f) and !wheels.repeat.has_value());
        expect(plan.loops[1].ids == std::vector<std::string>{"trees-far"}) << "the name is the glob when `on=` is absent";
        expect(plan.loops[2].yoyo and plan.loops[2].repeat == std::optional<std::size_t>{4UZ} and plan.loops[2].step == 1);
        expect(plan.rules[0].step == 2 and plan.rules[0].verb == AnimationPlan::StepRule::Verb::stop and plan.rules[0].names == std::vector<std::string>{"trees-far", "trees-near"});
        expect(plan.rules[1].verb == AnimationPlan::StepRule::Verb::seek and plan.rules[1].names == std::vector<std::string>{"body"} and plan.rules[1].seekSeconds == 0.4f);
        expect(plan.animates("wheel-front") and not plan.animates("wheels")) << "a loop moves what `on=` names";
    };

    "a loop runs from its step; a pause freezes it, a resume goes on, a stop rests it, a seek sets it"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"loop spin", "rotate 360 2"}, {"step 1", "pause spin"}, {"step 2", "resume spin"}, {"step 3", "stop spin"}, {"step 4", "seek spin 0.5"}});
        // entered 10 s, 7 s, 4 s, 2 s and 1 s ago: step 0 ran 3 s, step 1 paused 3 s, step 2 ran 2 s, …
        const std::vector<StepEntry> steps{{.seconds = 10.0f, .played = true}, {.seconds = 7.0f, .played = true}, {.seconds = 4.0f, .played = true}, {.seconds = 2.0f, .played = true}, {.seconds = 1.0f, .played = true}};
        const AnimationPlan::Loop&   spin = plan.loops.front();
        expect(loopSecondsAt(plan, spin, std::span{steps}.first(1UZ)) == std::optional{10.0f}) << "running since step 0";
        expect(loopSecondsAt(plan, spin, std::span{steps}.first(2UZ)) == std::optional{3.0f}) << "paused at step 1";
        expect(loopSecondsAt(plan, spin, std::span{steps}.first(3UZ)) == std::optional{7.0f}) << "3 s, then 4 s since the resume";
        expect(not loopSecondsAt(plan, spin, std::span{steps}.first(4UZ)).has_value()) << "stopped: at rest";
        expect(loopSecondsAt(plan, spin, steps) == std::optional{0.5f}) << "sought while at rest, not running";
    };

    "a `start` rule holds a loop back until its step; an export's clock (every step entered at 0 s) gives the rest pose"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"loop blink", "opacity 0 1"}, {"step 1", "start blink"}});
        expect(not loopSecondsAt(plan, plan.loops.front(), std::vector<StepEntry>{{.seconds = 5.0f, .played = true}}).has_value());
        expect(loopSecondsAt(plan, plan.loops.front(), std::vector<StepEntry>{{.seconds = 5.0f, .played = true}, {.seconds = 1.5f, .played = false}}) == std::optional{1.5f}) << "a settled step runs its loops too";
        expect(loopSecondsAt(plan, plan.loops.front(), std::vector<StepEntry>(2UZ)) == std::optional{0.0f});
    };

    "the phase: cycles run, the fraction of this one, backwards every other cycle of a yoyo, held at the end of a finite loop"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"loop a", "move 10 0 2"}, {"loop b", "move 10 0 2 yoyo"}, {"loop c", "move 10 0 2 repeat=3"}, {"loop d", "move 10 0 2 repeat=2 yoyo"}});
        expect(approx(loopPhaseAt(plan.loops[0], 3.0f).cycles, 1.5f, 1e-6f) and approx(loopPhaseAt(plan.loops[0], 3.0f).fraction, 0.5f, 1e-6f));
        expect(approx(loopPhaseAt(plan.loops[1], 2.5f).fraction, 0.75f, 1e-6f)) << "the second cycle runs back";
        expect(loopPhaseAt(plan.loops[2], 9.0f).cycles == 3.0f and loopPhaseAt(plan.loops[2], 9.0f).fraction == 1.0f);
        expect(loopPhaseAt(plan.loops[3], 9.0f).fraction == 0.0f) << "two yoyo cycles end where they began";
    };

    "loops and rules that cannot be read are told"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"loop x", "spin 3"}, {"loop x", "rotate 360"}, {"loop x", "rotate 360 0"}, {"loop x", "scroll 400 8 sideways"}, {"step two", "stop x"}, {"step 1", "halt x"}, {"step 1", "seek x"}, {"step 1", "stop"}});
        expect(fatal(eq(plan.notes.size(), 8UZ)));
        expect(plan.notes[0].contains("'spin' is no motion") and plan.notes[1].contains("rotate degrees period") and plan.notes[2].contains("period"));
        expect(plan.notes[3].contains("'sideways' is no option") and plan.notes[4].contains("'two' is no reveal step") and plan.notes[5].contains("'halt' is no rule"));
        expect(plan.notes[6].contains("seek <loop> <seconds>") and plan.notes[7].contains("names no loop"));
    };
};

const suite<"Timeline: limits against runaway decks"> limits = [] {
    "past the most notes, the rest are one note counting them"_test = [] {
        const std::vector<std::pair<std::string, std::string>> bad(kMostNotes + 7UZ, {"nonsense", "x"});
        const AnimationPlan                                    plan = planOf(bad);
        expect(fatal(eq(plan.notes.size(), kMostNotes + 1UZ)));
        expect(plan.notes.back().contains("... and 7 more")) << plan.notes.back();
        std::string comments;
        for (std::size_t line = 0UZ; line < kMostNotes + 3UZ; ++line) {
            comments += "# no\n";
        }
        const SidecarLines read = sidecarLinesOf(comments, "x.anim");
        expect(fatal(eq(read.notes.size(), kMostNotes + 1UZ)));
        expect(read.notes.back().contains("... and 3 more")) << read.notes.back();
    };

    "past the most lines, the rest are ignored with one note"_test = [] {
        const Fields        many(kMostLines + 10UZ, {"track a", "0 0, 1 1"});
        const AnimationPlan plan = planOf(many);
        expect(eq(plan.tracks.size(), kMostLines));
        expect(fatal(eq(plan.notes.size(), 1UZ)) and plan.notes[0].contains("4096")) << (plan.notes.empty() ? std::string{} : plan.notes[0]);
    };

    "a `d` key past the most points is refused with a note"_test = [] {
        std::string key = "0";
        for (std::size_t point = 0UZ; point < kMostPathPoints + 1UZ; ++point) {
            key += " 1 2";
        }
        const AnimationPlan plan = planOf(Fields{{"track trace d", key}});
        expect(plan.tracks.empty());
        expect(fatal(eq(plan.notes.size(), 1UZ)) and plan.notes[0].contains("more than the 4096")) << (plan.notes.empty() ? std::string{} : plan.notes[0]);
    };
};

const suite<"Timeline: keyframe tracks"> tracks = [] {
    "a track moves path data point by point: keys of equal point counts, a tween cannot"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"track trace d", "0 0 10 50 20 100 10, 2 0 30 50 0 100 30"}, {"track bad d", "0 0 0 1 1, 1 0 0 1 1 2 2"}, {"tween trace", "d 0 0 1 1"}});
        expect(fatal(plan.tracks.size() == 1UZ) and plan.tracks[0].property == AnimationPlan::Property::d and plan.tracks[0].keys[1].numbers == std::vector{0.0f, 30.0f, 50.0f, 0.0f, 100.0f, 30.0f});
        expect(fatal(plan.notes.size() == 2UZ));
        expect(plan.notes[0].contains("3 points, where its first key has 2")) << plan.notes[0];
        expect(plan.notes[1].contains("path data moves by a track")) << plan.notes[1];
    };
    "a named track, an element track, and a loop's number read from a track"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"track amplitude", "0 0, 2 30, 6 5 ease=smooth"}, {"track ring-* opacity", "0 1, 1 0 repeat step=1"}, {"track dot fill", "0 #ff0000, 2 #0000ff"}, {"loop wave", "wave 180 140 @amplitude"}, {"tracks", "figures/wave.anim"}});
        expect(plan.notes.empty()) << std::format("{}", plan.notes);
        expect(fatal(plan.tracks.size() == 3UZ));
        expect(plan.tracks[0].name == "amplitude" and plan.tracks[0].keys.size() == 3UZ and plan.tracks[0].between == AnimationPlan::Track::Between::smooth);
        expect(plan.tracks[1].name.empty() and plan.tracks[1].ids == std::vector<std::string>{"ring-*"} and plan.tracks[1].property == AnimationPlan::Property::opacity and plan.tracks[1].repeat and plan.tracks[1].step == 1);
        expect(plan.tracks[2].property == AnimationPlan::Property::fill and plan.tracks[2].keys[1].colour == "#0000ff");
        const AnimationPlan written = planOf(Fields{{"track sky fill", "0 rgb(10, 20, 30), 5 #fff"}});
        expect(written.notes.empty() and fatal(written.tracks.size() == 1UZ) and written.tracks[0].keys[0].colour == "rgb(10, 20, 30)") << "a colour's own commas are no key's end";
        expect(plan.loops.front().tracked == std::vector<std::string>{"", "", "amplitude"});
        expect(plan.tracksFile == "figures/wave.anim");
        expect(plan.animates("ring-3") and plan.animates("dot") and not plan.animates("amplitude"));
        const AnimationPlan shortening = planOf(Fields{{"track length", "0 200, 2 46"}, {"track speed", "0 240, 2 55.2"}, {"loop wave", "wave @length @speed 11"}});
        expect(shortening.notes.empty() and shortening.loops.size() == 1UZ) << "a wave whose length and speed follow tracks has its period from them";
    };

    "between keys linearly, smoothly or held; held at the ends, or round again when it repeats"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"track a", "0 0, 2 30, 6 10"}, {"track b", "0 0, 2 30 ease=hold"}, {"track c", "1 0, 3 10 repeat"}});
        expect(approx(trackValueAt(plan.tracks[0], 1.0f), 15.0f, 1e-5f) and approx(trackValueAt(plan.tracks[0], 4.0f), 20.0f, 1e-5f));
        expect(trackValueAt(plan.tracks[0], -1.0f) == 0.0f and trackValueAt(plan.tracks[0], 9.0f) == 10.0f);
        expect(trackValueAt(plan.tracks[1], 1.9f) == 0.0f and trackValueAt(plan.tracks[1], 2.0f) == 30.0f);
        expect(approx(trackValueAt(plan.tracks[2], 4.0f), 5.0f, 1e-5f)) << "4 s is 1 s into its second round";
    };

    "a track's time: played from its step's entry, at its end once settled, running on when it repeats"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"track a", "0 0, 4 1 step=1"}, {"track b", "0 0, 4 1 repeat"}});
        expect(trackSecondsAt(plan.tracks[0], std::vector<StepEntry>{{.seconds = 9.0f, .played = true}}) == 0.0f) << "step 1 not reached";
        expect(trackSecondsAt(plan.tracks[0], std::vector<StepEntry>{{.seconds = 9.0f, .played = true}, {.seconds = 1.5f, .played = true}}) == 1.5f);
        expect(trackSecondsAt(plan.tracks[0], std::vector<StepEntry>{{.seconds = 9.0f, .played = true}, {.seconds = 1.5f, .played = false}}) == 4.0f);
        expect(trackSecondsAt(plan.tracks[1], std::vector<StepEntry>{{.seconds = 7.0f, .played = false}}) == 7.0f);
    };

    "a parallax line names layers and how far each moves with the camera"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"parallax trees-far", "0.3"}, {"parallax trees-near, kerb", "0.7"}});
        expect(plan.notes.empty() and fatal(plan.parallaxes.size() == 2UZ));
        expect(plan.parallaxes[0].ids == std::vector<std::string>{"trees-far"} and plan.parallaxes[0].factor == 0.3f);
        expect(plan.parallaxes[1].ids == std::vector<std::string>{"trees-near", "kerb"});
        expect(plan.animates("kerb") and plan.hasTimeline());
    };

    "tracks that cannot be read are told"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"track x wobble", "0 1"}, {"track a", "0"}, {"track a", "1 0, 0 1"}, {"track a", "0 1, 1 2 bounce=3"}, {"track a", ""}});
        expect(fatal(eq(plan.notes.size(), 5UZ)));
        expect(plan.notes[0].contains("'wobble' is no property") and plan.notes[1].contains("no key") and plan.notes[2].contains("forward in time"));
        expect(plan.notes[3].contains("no option of a track") and plan.notes[4].contains("has no key"));
    };
};

const suite<"Timeline: numbers that are not finite"> nonFinite = [] {
    const auto notesOf = [](std::string key, std::string value) { return planOf(Fields{{std::move(key), std::move(value)}}).notes; };

    "a phase, a duration, a seek and a stagger of nan or inf are reported, and the plan still works"_test = [&] {
        const AnimationPlan plan = planOf(Fields{{"track amp", "0 1, 1 5"}, {"loop wheel", "rotate @amp 2 phase=nan"}});
        expect(fatal(eq(plan.notes.size(), 1UZ))) << "the track is read, the loop is refused";
        expect(plan.notes[0].contains("is no fraction of a cycle")) << plan.notes[0];
        expect(eq(notesOf("loop wheel", "rotate @amp 2 phase=inf").size(), 1UZ));
        expect(eq(notesOf("tween box", "opacity 0 dur=inf").size(), 1UZ));
        expect(eq(notesOf("tween box", "opacity 0 delay=inf").size(), 1UZ));
        expect(eq(notesOf("tween box", "opacity inf").size(), 1UZ));
        expect(eq(notesOf("track a", "0 1, 1 inf").size(), 1UZ));
        expect(eq(notesOf("track a", "inf 1, 2 3").size(), 1UZ));
        expect(eq(notesOf("step 1", "seek wheel inf").size(), 1UZ));
        expect(eq(notesOf("stagger", "a inf").size(), 1UZ));
        expect(eq(notesOf("stagger", "a 0.1 from=nan,0").size(), 1UZ));
    };

    "a track asked at nan or inf returns its first sample, and the value of one key stays in range"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"track amp", "0 1, 1 5"}});
        expect(fatal(not plan.tracks.empty()));
        for (const float seconds : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity()}) {
            expect(eq(trackAt(plan.tracks[0], seconds).key, 0UZ)) << seconds;
            expect(std::isfinite(trackValueAt(plan.tracks[0], seconds))) << seconds;
        }
        AnimationPlan::Track repeating = plan.tracks[0];
        repeating.repeat               = true;
        expect(eq(trackAt(repeating, std::numeric_limits<float>::quiet_NaN()).key, 0UZ));
    };

    "a loop at an enormous time stays in range"_test = [] {
        AnimationPlan::Loop loop{};
        loop.numbers = {90.0f, 1.0f};
        loop.yoyo    = true;
        expect(std::isfinite(loopPhaseAt(loop, 1e30f).fraction));
    };

    "an easing of steps(0), a spring of no damping, and a ring of fewer than two points end cleanly"_test = [] {
        expect(not easingOf("steps(0)").has_value());
        expect(not easingOf("steps(inf)").has_value());
        expect(not easingOf("spring(100,0)").has_value());
        expect(not easingOf("spring(inf,10)").has_value());
        const Ring none = resampled(CubicPath{.points = {{0.0f, 0.0f}}, .closed = false}, 4UZ);
        expect(eq(none.points.size(), 4UZ));
        expect(eq(resampled(CubicPath{}, 3UZ).points.size(), 3UZ));
    };
};

const suite<"Timeline: a sidecar of more lines"> sidecars = [] {
    "a sidecar's lines are a block's: `%%` comments dropped, the first colon splitting, in the order written"_test = [] {
        const SidecarLines read = sidecarLinesOf("%% written by a generator\ntrack amplitude: 0 0, 1 20 %% rising\nloop wave: wave 180 140 @amplitude\n", "figures/wave.anim");
        expect(read.notes.empty()) << (read.notes.empty() ? std::string{} : read.notes.front());
        expect(fatal(eq(read.fields.size(), 2UZ)));
        expect(read.fields[0] == std::pair<std::string, std::string>{"track amplitude", "0 0, 1 20"});
        expect(read.fields[1].first == "loop wave");
    };

    "a heading, a fence and a line without a colon are told with the sidecar's own path and line"_test = [] {
        const SidecarLines read = sidecarLinesOf("track a: 0 1, 1 2\n# a comment as Python writes it\n:::\nno colon here\ntrack b: 0 1, 1 2\n", "figures/x.anim");
        expect(fatal(eq(read.notes.size(), 3UZ)));
        expect(read.notes[0].starts_with("figures/x.anim:2:") and read.notes[0].contains("`%%`"));
        expect(read.notes[1].starts_with("figures/x.anim:3:"));
        expect(read.notes[2].starts_with("figures/x.anim:4:") and read.notes[2].contains("'no colon here'")) << read.notes[2];
        expect(eq(read.fields.size(), 2UZ)) << "the lines after them are read";
    };

    "a sidecar larger than a generator's keys is not read"_test = [] {
        const SidecarLines read = sidecarLinesOf(std::string(kSidecarMostBytes + 1UZ, ' '), "big.anim");
        expect(read.fields.empty() and eq(read.notes.size(), 1UZ));
    };
};

const suite<"Timeline: the steps of a visit"> visits = [] {
    const Cursor first{.viewId = "car", .step = 0UZ};
    const Cursor second{.viewId = "car", .step = 1UZ};
    const Cursor elsewhere{.viewId = "title", .step = 0UZ};

    "an arrival played forward plays step 0 from the end of the move; a forward step plays the steps it enters"_test = [=] {
        const StepVisit arrived = visitAfter(StepVisit{}, elsewhere, first, true, 12.0, 10.0);
        expect(arrived == StepVisit{.viewId = "car", .entries = {{12.0, true}}}) << "the move in ends at 12";
        const StepVisit stepped = visitAfter(arrived, first, Cursor{.viewId = "car", .step = 2UZ}, true, std::nullopt, 15.0);
        expect(stepped == StepVisit{.viewId = "car", .entries = {{12.0, true}, {15.0, true}, {15.0, true}}});
        const std::vector<StepEntry> clock = stepClockOf(stepped, 2UZ, 16.0);
        expect(clock.size() == 3UZ and clock[0].seconds == 4.0f and clock[2].seconds == 1.0f and clock[2].played);
    };

    "a step back keeps the steps before the target and replays the target; a jump and an arrival not played forward settle every step reached"_test = [=] {
        const StepVisit stepped = visitAfter(visitAfter(StepVisit{}, elsewhere, first, true, 12.0, 10.0), first, second, true, std::nullopt, 15.0);
        expect(visitAfter(stepped, second, first, true, std::nullopt, 20.0) == StepVisit{.viewId = "car", .entries = {{20.0, true}}}) << "step 0 played again from now";
        const StepVisit third = visitAfter(stepped, second, Cursor{.viewId = "car", .step = 2UZ}, true, std::nullopt, 16.0);
        expect(visitAfter(third, Cursor{.viewId = "car", .step = 2UZ}, second, true, std::nullopt, 20.0) == StepVisit{.viewId = "car", .entries = {{12.0, true}, {20.0, true}}}) << "the steps before keep their entries";
        expect(visitAfter(stepped, second, Cursor{.viewId = "title", .step = 3UZ}, true, std::nullopt, 21.0) == StepVisit{.viewId = "title", .entries = {{21.0, false}, {21.0, false}, {21.0, false}, {21.0, false}}}) << "back to another view";
        expect(visitAfter(stepped, second, first, false, std::nullopt, 20.0) == StepVisit{.viewId = "car", .entries = {{20.0, false}}}) << "a jump";
        expect(visitAfter(StepVisit{}, elsewhere, first, false, std::nullopt, 22.0) == StepVisit{.viewId = "car", .entries = {{22.0, false}}}) << "an arrival not played forward";
    };

    "what still plays: a tween until its end, a loop until paused, stopped or run through"_test = [] {
        const AnimationPlan plan = planOf(Fields{{"tween a", "opacity 0 dur=2 delay=1"}, {"loop spin", "rotate 360 4 on=a"}, {"loop twice", "rotate 360 4 on=a repeat=2"}, {"step 1", "pause spin"}});
        const Timing        timing{.step = 0, .delaySeconds = 1.0f, .durationSeconds = 2.0f};
        const auto          played = [](float seconds) { return std::vector<StepEntry>{{.seconds = seconds, .played = true}}; };
        expect(playingAt(timing, 1.0f, 0.0f, played(2.0f)) and not playingAt(timing, 1.0f, 0.0f, played(3.0f))) << "the delay and the duration";
        expect(not playingAt(timing, 1.0f, 0.0f, std::vector<StepEntry>{{.seconds = 2.0f, .played = false}}) and not playingAt(Timing{.step = 1}, 1.0f, 0.0f, played(0.0f))) << "settled, or its step not reached";
        expect(playingAt(plan, plan.loops[0], played(9.0f))) << "an infinite loop never ends";
        expect(playingAt(plan, plan.loops[1], played(5.0f)) and not playingAt(plan, plan.loops[1], played(9.0f))) << "two turns of 4 s";
        expect(not playingAt(plan, plan.loops[0], std::vector<StepEntry>{{.seconds = 9.0f, .played = true}, {.seconds = 1.0f, .played = true}})) << "paused at step 1";
    };

    "a deck opened at step 2 has no visit: a frame settles its steps from then; another view's times are not reused"_test = [=] {
        expect(visitSeen(StepVisit{}, Cursor{.viewId = "car", .step = 2UZ}, 5.0) == StepVisit{.viewId = "car", .entries = {{5.0, false}, {5.0, false}, {5.0, false}}});
        const StepVisit other{.viewId = "title", .entries = {{1.0, true}}};
        expect(visitSeen(other, first, 5.0) == StepVisit{.viewId = "car", .entries = {{5.0, false}}}) << "a reload onto a view of as many steps";
        const StepVisit seen = visitSeen(StepVisit{.viewId = "car", .entries = {{1.0, true}}}, first, 5.0);
        expect(seen.entries == std::vector<StepEntered>{{1.0, true}}) << "its own visit stands";
    };

    "a forward step onto a view whose visit is another's does not keep that view's times"_test = [=] {
        const StepVisit stale{.viewId = "title", .entries = {{1.0, true}, {2.0, true}}};
        expect(visitAfter(stale, first, second, true, std::nullopt, 9.0) == StepVisit{.viewId = "car", .entries = {{9.0, false}, {9.0, false}}}) << "settled: it was not this visit";
    };
};

const suite<"Timeline: a pose along an outline"> poses = [] {
    "along a straight open line: the point by length, the direction of the line"_test = [] {
        const Ring     line{.points = {{0.0f, 0.0f}, {10.0f, 0.0f}, {20.0f, 0.0f}, {30.0f, 0.0f}}, .closed = false};
        const PathPose start  = poseAlong(line, 0.0f);
        const PathPose middle = poseAlong(line, 0.5f);
        const PathPose end    = poseAlong(line, 1.0f);
        expect(start.at == Point{0.0f, 0.0f} and approx(middle.at.x, 15.0f, 1e-5f) and approx(end.at.x, 30.0f, 1e-5f));
        expect(approx(middle.angleRadians, 0.0f, 1e-6f));
    };

    "down a vertical line the angle is a quarter turn (y down); a closed ring comes back to its start"_test = [] {
        const Ring down{.points = {{0.0f, 0.0f}, {0.0f, 10.0f}}, .closed = false};
        expect(approx(poseAlong(down, 0.5f).angleRadians, std::numbers::pi_v<float> / 2.0f, 1e-6f));
        const Ring square{.points = {{0.0f, 0.0f}, {10.0f, 0.0f}, {10.0f, 10.0f}, {0.0f, 10.0f}}, .closed = true};
        expect(approx(poseAlong(square, 0.875f).at.x, 0.0f, 1e-5f) and approx(poseAlong(square, 0.875f).at.y, 5.0f, 1e-5f)) << "the closing side";
        expect(approx(poseAlong(square, 1.0f).at.x, 0.0f, 1e-5f) and approx(poseAlong(square, 1.0f).at.y, 0.0f, 1e-5f));
    };
};

const suite<"Timeline: colours in linear light, as a colour tween mixes them"> colours = [] {
    "the sRGB transfer at known points (IEC 61966-2-1)"_test = [] {
        expect(approx(linearOf(0.5f), 0.214041f, 1e-5f));
        expect(approx(encodedOf(0.5f), 0.735357f, 1e-5f));
        expect(approx(linearOf(0.04f), 0.04f / 12.92f, 1e-7f)) << "the linear toe";
        expect(approx(encodedOf(linearOf(0.3f)), 0.3f, 1e-6f));
    };

    "black and white mixed half-way is half the light, not half the code value"_test = [] {
        const Colour grey = interpolate(Colour{.r = 0.0f, .g = 0.0f, .b = 0.0f, .a = 1.0f}, Colour{.r = 1.0f, .g = 1.0f, .b = 1.0f, .a = 0.0f}, 0.5f);
        expect(approx(grey.r, 0.735357f, 1e-5f) and approx(grey.g, 0.735357f, 1e-5f));
        expect(approx(grey.a, 0.5f, 1e-6f)) << "alpha is mixed as it is";
    };

    "the ends of a colour interpolation are its ends"_test = [] {
        const Colour red{.r = 1.0f, .g = 0.0f, .b = 0.0f, .a = 1.0f};
        const Colour teal{.r = 0.0f, .g = 0.5f, .b = 0.5f, .a = 0.8f};
        const Colour start = interpolate(red, teal, 0.0f);
        const Colour end   = interpolate(red, teal, 1.0f);
        expect(approx(start.r, 1.0f, 1e-6f) and approx(start.g, 0.0f, 1e-6f));
        expect(approx(end.g, 0.5f, 1e-5f) and approx(end.a, 0.8f, 1e-6f));
    };
};

int main() { return boost::ut::cfg<>.run({.report_errors = true}) ? 1 : 0; }
