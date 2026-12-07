---
title: gr4-present
author: John Doe, Morgue Inc.
email: JD@heaven.gov
numbering: number
---

# gr4-present<br>Markdown and SVG Slides with live GNU Radio 4 Signals {#intro}

Slides written in Markdown, laid out by SVG masters, with **GNU Radio 4** and OpenDigitizer widgets running live inside them, natively and in the browser.

![a signal chain](figures/chain.svg)

![the spectrum that chain produces](figures/gen_spectrum.png)

:::notes
Press right arrow, space or page down to advance, left arrow to go back, Home to return here. The address bar
follows the cursor, so any view can be linked or reloaded.

This deck is also the viewer's test suite: every slide demonstrates one feature and is covered by a test, so a
rendering regression shows up here first.
:::

# Text, Lists, References, and Speaker Notes<br>real bold, italic and monospace Faces {#markdown}

:::layout
grid: [(syntax, 0.45), (content)]
:::

:::syntax
```markdown
Body text, **strong**, *emphasis*
and `inline code`.

- unordered items, nested:
  - windowing[^harris]
- and ordered ones:

1. acquire
2. transform[^cooley]
3. display

[^harris]: F. J. Harris, "On the use of ...
[^cooley]: J. W. Cooley and ...

:::notes
For the presenter only: N shows them.
:::
```
:::

Body text, **strong**, *emphasis* and `inline code`.

- unordered items, nested:
  - windowing reduces spectral leakage[^harris]
- and ordered ones:

1. acquire
2. transform[^cooley]
3. display

A `:::notes` block belongs to the presenter:
**N** shows it at the foot of the screen, **S** opens a presenter window with the notes, the elapsed time and the clock.

[^harris]: F. J. Harris, "On the use of windows for harmonic analysis with the discrete Fourier transform," *Proc. IEEE*, vol. 66, no. 1, pp. 51-83, 1978.

[^cooley]: J. W. Cooley and J. W. Tukey, "An algorithm for the machine calculation of complex Fourier series," *Math. Comput.*, vol. 19, no. 90, pp. 297-301, 1965.

:::notes
This is what the panel shows: this view's notes, how far through the deck you are, and which view comes next. The
slide above does not move, so the room sees nothing change. The presenter window builds no live graphs of its own,
and the two windows follow each other, whichever one a key is pressed in.

Body text is Liberation Sans, with real bold, italic and bold-italic faces, never synthesised; code is Liberation
Mono. Both cover Latin, Greek and Cyrillic, so σ, μ, Ω, ∑, π and ≈ read the same in prose and in code.
:::

# Source Code Highlighting<br>per Language, long Lines wrap with a hanging Indent {#code}

:::layout
grid: [(code_cpp), (code_python), (code_yaml)]
:::

```cpp {area=code_cpp size=75%}
#include <cmath>
#include <span>
#include <vector>

namespace gr::present {
constexpr float kNyquist = 0.5f;

struct Sweep {
    double start = 1e3; // Hz
    double stop  = 1e6;
    int    steps = 10;
};

/// a logarithmic sweep from `start` to `stop`, `steps` points per decade, as an analyser's front panel lists it
auto frequencies(const Sweep& s) {
    std::vector<double> points;
    const double ratio =
        std::pow(10.0, 1.0 / s.steps);
    for (double f = s.start; f <= s.stop;
         f *= ratio) {
        points.push_back(f);
    }
    return points;
}
} // namespace gr::present
```

```python {area=code_python size=75%}
from dataclasses import dataclass
import math

@dataclass
class Sweep:
    start: float = 1e3   # Hz
    stop: float = 1e6
    steps: int = 10      # per decade

    def frequencies(self):
        """a log sweep, per decade"""
        ratio = 10 ** (1 / self.steps)
        f = self.start
        while f <= self.stop:
            yield f
            f *= ratio

    def decades(self) -> float:
        return math.log10(
            self.stop / self.start)

print(list(Sweep(steps=2)
           .frequencies()))
```

```yaml {area=code_yaml size=75%}
presentation:
  title: gr4-present
  author: John Doe
  slides: 54
  faces:
    body: Liberation Sans
    mono: Liberation Mono
    hand: fonts/PatrickHand-Regular.ttf
  sizes:
    title: 36pt
    body: 18pt
    floor: 12pt
  live:
    legend: bottom
  notes: |
    a block scalar keeps
    everything indented under
    it, hashes and colons included
```

:::notes
A fenced block is lexed and coloured, in Solarized's accents. A line wider than its box wraps with a hanging indent
rather than running off the slide: in code a line break carries meaning, so it is never re-flowed at word
boundaries the way prose is.
:::

# Source Code Reveal<br>@step to reveal next Lines {#code-reveal}

Each `// @step` starts the lines the next key reveals; the panel keeps its size, so nothing below it moves.

```cpp {#includes}
#include <span>
```

```cpp {#signature}
/// energy of a block: the sum of its squares (Parseval)
double sumOfSquares(std::span<const double> values) {
```

```cpp {#body}
    double total = 0.0;
    // @step
    for (const double value : values) {
        // @step
        total += value * value;
    }
    // @step
    return total;
}
```

:::notes
`@step N` names the slide's step instead of the next one. The marker line itself is not shown. The next slide
morphs this one: blocks with the same `{#id}` travel to their new places, fading from the old text into the new.
:::

# Source Code Morph<br>a GR4 Block, first Draft {#code-morph}

:::layout
grid: [(code, 0.72), (why)]
:::

:::code
```cpp {#gain}
template<typename T>
struct Gain : gr::Block<Gain<T>> {
    gr::PortIn<T>  in;
    gr::PortOut<T> out;

    GR_MAKE_REFLECTABLE(Gain, in, out);

    gr::work::Status processBulk(std::span<const T> input,
                                 std::span<T> output) {
        for (std::size_t i = 0; i < input.size(); ++i) {
            output[i] = input[i] * T{2};
        }
        return gr::work::Status::OK;
    }
};
```
:::

:::why
A block that doubles every sample, written the way a first draft is: an index, a loop, a status.

The next two slides refine it.
`transition: morph` keeps every line both versions share and moves it to its new place; only what changed fades.
:::

# Source Code Morph<br>one Sample at a Time {#code-morph-one}

:::layout
grid: [(code, 0.72), (why)]
transition: morph
duration: 1.5
:::

:::code
```cpp {#gain}
template<typename T>
struct Gain : gr::Block<Gain<T>> {
    gr::PortIn<T>  in;
    gr::PortOut<T> out;

    GR_MAKE_REFLECTABLE(Gain, in, out);

    [[nodiscard]] constexpr T processOne(T input) const noexcept {
        return input * T{2};
    }
};
```
:::

:::why
A 1:1 transform needs no loop:
`processOne` says what happens to one sample, and the scheduler does the rest -- in chunks, and with SIMD where it can.

The struct, its ports and its closing braces glided up; the loop faded out.
:::

# Source Code Morph<br>a Setting the Flow-Graph can change {#code-morph-setting}

:::layout
grid: [(code, 0.72), (why)]
transition: morph
duration: 1.5
:::

:::code
```cpp {#gain}
template<typename T>
struct Gain : gr::Block<Gain<T>> {
    using Description = gr::Doc<"scales by a settable gain">;

    gr::PortIn<T>  in;
    gr::PortOut<T> out;

    gr::Annotated<T, "gain", gr::Visible> gain = T{2};

    GR_MAKE_REFLECTABLE(Gain, in, out, gain);

    [[nodiscard]] constexpr T processOne(T input) const noexcept {
        return input * gain.value;
    }
};
```
:::

:::why
The constant became a setting:
reflected, so a toolbar slider, a `.grc` file or a remote client can set it while the graph runs,
and documented by its `Description`.

Lines moved down to make room for the new ones; each keeps its identity across all three slides.
:::

# Tables<br>aligned per Column, plain or striped {#tables}

:::layout
grid: [(plain), (striped)], [(plain_md), (striped_md)]
:::

:::plain
| block | rate | note |
| :--- | ---: | :--- |
| `Decimate` | 1 / 8 | drops samples *after* filtering, never before |
| `FFT` | 1 | a **windowed** transform, long enough to wrap inside its own column |
| `Sink` | 1 | terminal |
:::

:::striped {striped}
| block | rate | note |
| :--- | ---: | :--- |
| `Decimate` | 1 / 8 | drops samples *after* filtering, never before |
| `FFT` | 1 | a **windowed** transform, long enough to wrap inside its own column |
| `Sink` | 1 | terminal |
:::

:::plain_md {size=85%}
```markdown
:::plain
| block | rate | note |
| :--- | ---: | :--- |
| `Decimate` | 1 / 8 | drops ... |
| `FFT` | 1 | a **windowed** ... |
| `Sink` | 1 | terminal |
:::
```
:::

:::striped_md {size=85%}
```markdown
:::striped {striped}
| block | rate | note |
| :--- | ---: | :--- |
| `Decimate` | 1 / 8 | drops ... |
| `FFT` | 1 | a **windowed** ... |
| `Sink` | 1 | terminal |
:::
```
:::

:::notes
A GitHub-flavoured table: the delimiter row decides each column's alignment, and a cell keeps its inline markup;
`{striped}` on the box shades every other row. A column asks for the width of its widest cell. When the columns
together ask for more than the box has, only the columns above their fair share give anything up, and a cell breaks
its lines before anything is made smaller.
:::

# Reveal Steps<br>fade, rise, wipe or grow, from a Side, together, or timed {#steps}

:::layout
grid: [(syntax, 0.48), (content)]
:::

:::syntax {size=90%}
```markdown
Visible from the start.

:::step {in=fade}     %% or rise, wipe, grow, morph
Fades in.

:::step {in=rise from=left}
Rises in from the left.  %% from=right|above|below

:::step {in=wipe from=above dur=0.8}
- wiped down from above,
- a list arrives whole

:::step {in=grow}
Grows into place.

:::step {in=fade with}   %% with: same key
Arrives together with it.

:::step {after=2}     %% seconds after the last
Two seconds later, no key.

. . .                 %% a plain pause, as Pandoc
The next key again.
```
:::

Visible from the start.

:::step {in=fade}

Fades in.

:::step {in=rise from=left}

Rises in from the left.

:::step {in=wipe from=above dur=0.8}

- wiped down from above,
- a list arrives whole

:::step {in=grow}

Grows into place.

:::step {in=fade with}

Arrives together with it.

:::step {after=2}

Two seconds later, no key.

. . .

The next key again.

:::notes
`. . .`, three spaced dots on a line of their own, is a plain pause, as in Pandoc; `:::step` carries a pause's
options, and its times are seconds: `in=fade|rise|wipe|grow`, `from=left|right|above|below` for a rise or a wipe,
`dur=`, `after=` counted from the end of the reveal before, and `with` to arrive together with the step before.
`steps: { in: fade, dur: 0.3s }` in index.yml is how every step and pause arrives that names no way of its own.
`Next` advances the step first and only then follows an edge, so a presenter never skips past half a slide. Any key
still works during a timed step, and moving anywhere restarts its clock.
:::

# Grid Layout<br>Rows and Cells, written as Text {#grid}

:::layout
grid: [(syntax, 0.42), (a), (b)]:3, [(c)]
:::

:::syntax {frame size=85%}
```markdown
:::layout
grid: [(syntax, 0.42), (a), (b)]:3, [(c)]
:::

:::a {frame}
Lorem ipsum ...
:::
```
:::

:::a {frame size=85%}
**a** and **b** share what the syntax column leaves of the first row, 0.58 of its width, half each:
a cell's number is a fraction of its row, and cells without one split the rest.
Lorem ipsum[^cicero] dolor sit amet, consectetur adipiscing elit, sed do eiusmod tempor incididunt ut labore et dolore magna aliqua.
Ut enim ad minim veniam, quis nostrud exercitation ullamco laboris nisi ut aliquip ex ea commodo consequat.
:::

[^cicero]: M. T. Cicero, *De finibus bonorum et malorum*, Book I, §§ 32-33, 45 BC; the "lorem ipsum" filler is a scrambled excerpt of it.

:::b {frame size=85%}
**b** The `:3` after the row is its weight: three parts of the height against the one part of a row that says nothing.
Duis aute irure dolor in reprehenderit in voluptate velit esse cillum dolore eu fugiat nulla pariatur.
Excepteur sint occaecat cupidatat non proident, sunt in culpa qui officia deserunt mollit anim id est laborum.
:::

:::c {frame size=85%}
**c** The second row holds one cell across the whole width; words outside any named box fill `content`.
Sed ut perspiciatis unde omnis iste natus error sit voluptatem accusantium doloremque laudantium, totam rem aperiam, eaque ipsa quae ab illo inventore veritatis et quasi architecto beatae vitae dicta sunt explicabo.
:::

:::notes
`grid:` is a shorthand of its own, not YAML. A cell is `(name)`, a row is a list of cells in brackets. A cell's
number is a fraction of its row, `(syntax, 0.42)`; a row's `:3` is a weight against the other rows. A row that states
nothing and holds only prose takes the height its words need. A box nobody fills collapses and gives its share to the
rest of its row. A slide without `grid:` has one box, `content`, and that is where words outside any named box go.
`{frame}` draws a box, so where it stops shows. What the grid cannot read -- an unclosed bracket, a number that is
none, cells claiming more than their row -- is named in the problems list.
:::

# Placed Boxes<br>anywhere on the Slide, as Fractions {#placed}

:::place
banner: 0.06 0.24 0.88 0.12
deep: 0.06 0.40 0.36 0.48
shallow: 0.46 0.40 0.48 0.16
syntax: 0.46 0.60 0.48 0.28
odd: 0.30 0.52 0.24 0.18
:::

:::banner {frame}
`:::place` puts each box at `x y width height`, as fractions of the slide; `{frame}` draws it.
:::

:::deep {frame size=90%}
**deep** starts at 0.06 0.40 and is 0.36 wide and 0.48 tall:
a deep, narrow box beside a shallow one, which rows cannot draw.
:::

:::shallow {frame size=90%}
**shallow** starts on the same line, 0.16 tall.
:::

:::syntax {frame size=80%}
```markdown
:::place
deep: 0.06 0.40 0.36 0.48
shallow: 0.46 0.40 0.48 0.16
odd: 0.30 0.52 0.24 0.18
:::

:::odd {frame}
Over both, ...
:::
```
:::

:::odd {frame size=90%}
**odd** lies over **deep** and the example:
boxes are drawn in the order they are written, and a framed one covers what is under it;
a live chart is drawn over every box, unless the box says `{frame layer=above}`.
:::

:::notes
Rows of boxes cover what a deck usually wants. Placed boxes say what rows cannot: a deep, narrow box and a shallow,
wide one start on the same line without ending on it, and a box may lie over others. The four numbers are the same
ones a photograph's regions use.
:::

# SVG Slide Master<br>Bands that stretch to any Screen {#master}

:::layout
source: figures/master.svg
portrait: figures/master-portrait.svg
:::

An Inkscape drawing lays out this slide:
its named boxes take the title, this text and the footer, and its middle band stretches so the same master fills a phone held upright.

![the master's bands and named boxes](figures/master-annotated.svg)

:::notes
`data-present` says what belongs in each box, and the boxes themselves are hidden while the backdrop is drawn. A box
named `footnotes` takes the slide's footnotes, which otherwise sit above the footer. A deck of one look names its
masters once, `masters: { default: figures/master.svg, blank: figures/blank.svg }` in index.yml: every slide without a
`:::layout source:` takes `default`, a heading's `{#id master=blank}` another, `master=none` leaves the slide bare. The
drawing is in three groups, `top`, `middle` and `bottom`: the top and bottom bands keep their shape at the screen's
edges, the middle one stretches between them. A screen taller than wide takes the `portrait:` master instead, where
the sidebar sits under the prose.
:::

# SVG Slide Master<br>Named Areas {#areas}

:::layout
source: figures/master.svg
portrait: figures/master-portrait.svg
sidebar: figures/fair-logo.svg | figures/fair-logo-dark.svg
outline: on
:::

Each named box of the master holds what the slide puts there:
this text in `content`, the drawing on the right in `sidebar`, fitted with its aspect ratio kept -- the first file where the master is light behind it, the one after `|` where it is dark, whichever scheme the viewer is in.
`outline: on` draws every area with its name.

```markdown
:::layout
source: figures/master.svg
sidebar: figures/fair-logo.svg | figures/fair-logo-dark.svg
outline: on
:::
```

:::notes
Any key in the layout directive other than its settings -- `source`, `portrait`, `anchor`, `transition`, `region`,
`via`, `camera`, `grid`, `duration`, `advance`, `rotate`, `font`, `size` and `outline` -- names an area and what
belongs in it. A box an author drew is a frame, not a stretch target. A `:::place` block adds boxes of its own over
the drawing, at fractions of the slide, for what one slide needs and the master does not draw. `grid:` rows divide
the master's `content` box instead, `grid: [(a), (b), (c)], [(d), (e), (f)]` six cells without a coordinate.
:::

# Fit to View<br>an overfull Slide shrinks, down to a Floor {#autoscale}

:::layout
grid: [(intro)], [(clipped), (resized)]:8
:::

:::intro
This slide holds more than fits a 720-pixel view at full size; it was measured before it was drawn and scaled to fit.
:::

:::clipped {frame shrink=off}
**clipped** `{shrink=off}`: the type keeps its size and what does not fit is cut at the box's edge.

Lorem ipsum dolor sit amet, consectetur adipiscing elit, sed do eiusmod tempor incididunt ut labore et dolore magna aliqua.
Ut enim ad minim veniam, quis nostrud exercitation ullamco laboris nisi ut aliquip ex ea commodo consequat.
Duis aute irure dolor in reprehenderit in voluptate velit esse cillum dolore eu fugiat nulla pariatur.
Excepteur sint occaecat cupidatat non proident, sunt in culpa qui officia deserunt mollit anim id est laborum.

Sed ut perspiciatis unde omnis iste natus error sit voluptatem accusantium doloremque laudantium, totam rem aperiam, eaque ipsa quae ab illo inventore veritatis et quasi architecto beatae vitae dicta sunt explicabo.
Nemo enim ipsam voluptatem quia voluptas sit aspernatur aut odit aut fugit, sed quia consequuntur magni dolores eos qui ratione voluptatem sequi nesciunt.
Neque porro quisquam est, qui dolorem ipsum quia dolor sit amet, consectetur, adipisci velit, sed quia non numquam eius modi tempora incidunt ut labore et dolore magnam aliquam quaerat voluptatem.

At vero eos et accusamus et iusto odio dignissimos ducimus qui blanditiis praesentium voluptatum deleniti atque corrupti quos dolores et quas molestias excepturi sint occaecati cupiditate non provident, similique sunt in culpa qui officia deserunt mollitia animi, id est laborum et dolorum fuga.
Et harum quidem rerum facilis est et expedita distinctio.
Nam libero tempore, cum soluta nobis est eligendi optio cumque nihil impedit quo minus id quod maxime placeat facere possimus, omnis voluptas assumenda est, omnis dolor repellendus.
:::

:::resized {frame}
**resized**: the same words, scaled down until they fit, to the 12 pt floor.

Lorem ipsum dolor sit amet, consectetur adipiscing elit, sed do eiusmod tempor incididunt ut labore et dolore magna aliqua.
Ut enim ad minim veniam, quis nostrud exercitation ullamco laboris nisi ut aliquip ex ea commodo consequat.
Duis aute irure dolor in reprehenderit in voluptate velit esse cillum dolore eu fugiat nulla pariatur.
Excepteur sint occaecat cupidatat non proident, sunt in culpa qui officia deserunt mollit anim id est laborum.

Sed ut perspiciatis unde omnis iste natus error sit voluptatem accusantium doloremque laudantium, totam rem aperiam, eaque ipsa quae ab illo inventore veritatis et quasi architecto beatae vitae dicta sunt explicabo.
Nemo enim ipsam voluptatem quia voluptas sit aspernatur aut odit aut fugit, sed quia consequuntur magni dolores eos qui ratione voluptatem sequi nesciunt.
Neque porro quisquam est, qui dolorem ipsum quia dolor sit amet, consectetur, adipisci velit, sed quia non numquam eius modi tempora incidunt ut labore et dolore magnam aliquam quaerat voluptatem.

At vero eos et accusamus et iusto odio dignissimos ducimus qui blanditiis praesentium voluptatum deleniti atque corrupti quos dolores et quas molestias excepturi sint occaecati cupiditate non provident, similique sunt in culpa qui officia deserunt mollitia animi, id est laborum et dolorum fuga.
Et harum quidem rerum facilis est et expedita distinctio.
Nam libero tempore, cum soluta nobis est eligendi optio cumque nihil impedit quo minus id quod maxime placeat facere possimus, omnis voluptas assumenda est, omnis dolor repellendus.
:::

:::notes
When a section's content is taller than the view it is scaled down uniformly, to a 12 pt floor; what still does not
fit there is cut off and named in the problems list. A section that already fits is drawn untouched, reveal steps
are never invented to make content fit, and a title is never scaled for the content below it. A box told
`{shrink=off}` clips instead, and what is clipped is named in the problems list.
:::

# Custom Fonts and Sizes<br>a Face and a Size for the Deck, a Slide, a Box or a few Words {#fonts}

:::layout
grid: [(deck_md, 0.5), (deck)], [(box_md, 0.5), (box)], [(span_md, 0.5), (span)]
:::

:::deck_md {frame size=95%}
```yaml
# index.yml: the deck's own faces and sizes
fonts:
  hand: fonts/PatrickHand-Regular.ttf  # a name of its own
sizes: { title: 36pt, subtitle: 20pt, body: 18pt, floor: 12pt, caption: 13pt }
colours: { text: { light: "#000000", dark: "#ffffff" } }  # or one for both
```
:::

:::deck {frame}
A deck names TrueType faces in its package, by role (body, bold, italic, mono, title) or by a name of its own, and sets its sizes once.
A slide picks one up with `font:` and `size:` in its `:::layout`.
`colours: text` inks its words, once or per scheme; on a master each box takes the scheme's ink that suits the drawing under it, whatever the system's scheme. `[a few words]{colour=#c00000}` ink only those, `{underline}` underlines them; `{size=caption}` sets the deck's caption size.
:::

:::box_md {frame size=95%}
```markdown
:::box {font=hand size=120%}
This whole box is written by hand,
a fifth larger than the body.
:::
```
:::

:::box {frame font=hand size=120%}
This whole box is written by hand, a fifth larger than the body.
:::

:::span_md {frame size=95%}
```markdown
In the body face, [by hand]{font=hand},
[half again]{size=150%}, [at 12 pt]{size=12pt},
[1.2 em]{size=1.2em}, [underlined]{underline},
and `code` stays mono.
```
:::

:::span {frame}
In the body face, [by hand]{font=hand}, [half again]{size=150%}, [at 12 pt]{size=12pt}, [1.2 em]{size=1.2em}, [underlined]{underline}, and `code` stays mono.
:::

:::notes
A deck brings its own faces in `index.yml`: a role (body, bold, italic, bolditalic, mono, title) or a name of its own,
as a TrueType file in the package -- TrueType because that is what the PDF export can embed. A slide sets `font:` and
`size:` in its layout, a box in its braces, a few words as `[words]{font=... size=... colour=... underline}`. Sizes are points at 1280 x
720, or relative: 80 % or 1.2em of what surrounds them. A glyph the face lacks comes from the built-in Liberation face
behind it, and the problems list notes it once. Auto-shrink stops at the 12 pt floor, but never shrinks a size the
author set. Patrick Hand is by Patrick Wagesreiter, under the SIL Open Font License.
:::

# Pictures<br>PNG, JPEG, GIF and WebP, still or animated {#pictures}

:::place
preamble: 0.048 0.16 0.904 0.13
shot_gif: 0.048 0.31 0.234 0.282
cap_gif: 0.048 0.598 0.234 0.06
shot_png: 0.297 0.37 0.219 0.292
cap_png: 0.297 0.667 0.219 0.06
shot_jpg: 0.531 0.31 0.203 0.361
cap_jpg: 0.531 0.676 0.203 0.06
shot_webp: 0.748 0.37 0.203 0.361
cap_webp: 0.748 0.736 0.203 0.06
sources: 0.048 0.81 0.904 0.11
:::

:::layout
shot_gif: media/horse-in-motion.gif
shot_png: media/alpha-circles.png
shot_jpg: media/hubble-deep-field.jpg
shot_webp: media/hubble-deep-field.webp
:::

:::preamble
The format is read from the bytes, never from the file name, so a mislabelled file still decodes.
:::

:::cap_gif {notes=off size=8}
*The Horse in Motion*, Muybridge, 1878, animated GIF, 350 kB[^muybridge]
:::

:::cap_png {notes=off size=8}
`alpha-circles.png`, drawn for this deck, 18 kB
:::

:::cap_jpg {notes=off size=8}
Hubble Ultra Deep Field, JPEG, 188 kB[^hubble]
:::

:::cap_webp {notes=off size=8}
The same field, WebP, 90 kB[^hubble]
:::

:::sources {notes=all}
:::

[^muybridge]: E. Muybridge, *The Horse in Motion*, photographs, 1878; animation by N. Dilmen. Public domain.
[^hubble]: NASA, ESA, S. Beckwith (STScI) and the HUDF Team, *Hubble Ultra Deep Field*, 2004. Public domain.

:::notes
The pictures were placed rather than arranged in rows, so they step up and down; the two Hubble fields are the same
size, to be compared.
:::

# Video<br>WebM Clips, with Sound only on Request {#video}

:::layout
grid: [(content, 0.5), (details)]
:::

:::video
src: media/Steamboat_Willie_(1928)_by_Walt_Disney_extract.webm
audio: true
:::

:::details
A `:::video` plays when the slide is reached and loops; leaving the slide rewinds it.
`autoplay: false` holds the first frame until **P**;
`loop: false` stops on the last;
`audio: true` lets it speak, as this one does.[^willie]

```markdown
:::video
src: media/Steamboat_Willie_(1928).webm
audio: true      %% sound only on request
autoplay: true   %% false: first frame until P
loop: true       %% false: stops on the last
:::
```
:::

[^willie]: W. Disney and U. Iwerks, *Steamboat Willie*, Celebrity Productions, 1928. Public Domain.

:::notes
Sound is off unless the slide asks for it: a clip that starts talking the moment a slide appears happens once per
conference. VP8 rather than H.264 or AV1: royalty-free, decoded natively by browsers, and a decoder-only build is
214 kB of WASM. `devtools/encode-video.sh` converts anything ffmpeg can read. The clip entered the U.S. public domain
in 2024, and four of its frames are the decoder's test fixture.
:::

# Plots<br>from a CSV File {#plots}

:::layout
grid: [(intro)], [(chart)]:6
:::

:::intro
A `plot` block reading `data/bode.csv`: a single-pole low-pass, its phase on a second axis.
:::

:::chart
```plot
type: line
source: data/bode.csv
x: frequency
y: gain
y2: phase
xlabel: frequency [Hz]
ylabel: gain [dB]
y2label: phase [deg]
logx: true
```
:::

:::notes
The block takes the same `key: value` header the `:::` directives use, then either a `---` line and rows of CSV, or a
`source:` naming a CSV in the package. The curve crosses -3 dB and -45 degrees at the 100 Hz corner, as the transfer
function says it should.
:::

# Plots<br>from in-slide Data {#inline-plot}

:::layout
grid: [(grouped), (piled)]:3, [(grouped_md), (piled_md)]:2
:::

:::grouped
```plot
type: bar
title: side by side
xlabel: stage
ylabel: kS/s
---
stage,radio,radar
1,48,36
2,24,30
3,12,18
4,6,11
5,3,7
```
:::

:::piled
```plot
type: bar
stacked: true
title: piled up
xlabel: stage
ylabel: kS/s
---
stage,radio,radar
1,48,36
2,24,30
3,12,18
4,6,11
5,3,7
```
:::

:::grouped_md {size=85%}
````markdown
```plot
type: bar
title: side by side
xlabel: stage
ylabel: kS/s
---
stage,radio,radar
1,48,36
...
```
````
:::

:::piled_md {size=85%}
````markdown
```plot
type: bar
stacked: true      %% piled, not beside
title: piled up
---
stage,radio,radar
1,48,36
...
```
````
:::

# LaTeX Formulas<br>Examples: inline $E=mc^2$, or as aligned Equations {#maths}

:::layout
grid: [(fourier_md, 0.45), (fourier)]:3, [(maxwell_md, 0.45), (maxwell)]:7.5, [(sources)]:1
:::

:::fourier_md {size=85% fit}
```markdown
### Fourier transform[^fourier]

$$
\mathbf{F}\{x(t)\}(f) = \int_{-\infty}^{\infty}
  x(t)\, e^{-2\pi i f t}\, \mathrm{d}t
$$
```
:::

:::fourier {notes=off fit}
### Fourier transform[^fourier]

$$
\mathbf{F}\{x(t)\}(f) = \int_{-\infty}^{\infty} x(t)\, e^{-2\pi i f t}\, \mathrm{d}t
$$
:::

:::maxwell_md {size=70% fit}
```markdown
### Maxwell's equations[^maxwell]

$$
\begin{aligned}
& \text{\tiny Gauss, electricity:} & \nabla \cdot \mathbf{D} &= \rho \\
& \text{\tiny Gauss, magnetism:} & \nabla \cdot \mathbf{B} &= 0 \\
...
\end{aligned}
$$

$$
\mathbf{D} = \varepsilon_0 \mathbf{E} + \mathbf{P}, \quad
\mathbf{H} = \frac{1}{\mu_0} \mathbf{B} - \mathbf{M}
$$
```
:::

:::maxwell {notes=off left fit}
### Maxwell's equations[^maxwell]

$$
\begin{aligned}
& \text{\tiny Gauss' law for electricity:} & \nabla \cdot \mathbf{D} &= \rho \\
& \text{\tiny Gauss' law for magnetism:} & \nabla \cdot \mathbf{B} &= 0 \\
& \text{\tiny Faraday's law of induction:} & \nabla \times \mathbf{E} &= -\frac{\partial \mathbf{B}}{\partial t} \\
& \text{\tiny Ampère's law:} & \nabla \times \mathbf{H} &= \mathbf{J} + \frac{\partial \mathbf{D}}{\partial t}
\end{aligned}
$$

$$
\mathbf{D} = \varepsilon_0 \mathbf{E} + \mathbf{P}, \quad \mathbf{H} = \frac{1}{\mu_0} \mathbf{B} - \mathbf{M}
$$
:::

:::sources {notes=all fit}
:::

[^fourier]: J. Fourier, *Théorie analytique de la chaleur*. Paris, France: Firmin Didot, 1822.
[^maxwell]: J. C. Maxwell, "A dynamical theory of the electromagnetic field," *Phil. Trans. R. Soc. Lond.*, vol. 155, pp. 459-512, 1865.

:::notes
`$...$` sets maths in the line, `$$...$$` displays it, and `\begin{aligned}` lines rows up at each `&`; the labels
stand in a left-aligned column of their own, the material equations in a line beneath. A `[^label]` is written once,
anywhere in the deck, as `[^label]: ...`; markers are numbered by where a work is first cited in the whole deck,
IEEE's rule, so the number here is the number on the References slide. A label never defined draws a question mark
rather than disappearing quietly.
:::

# SVG-based Animations<br>the Lines of an `:::animate` Block {#svg-animate}

:::layout
grid: [(syntax, 0.56), (content)]
:::

:::syntax {size=78%}
```markdown
:::animate
source: figures/x.svg   %% a figure; else the master
morph: dot-* -> bar-* start=3 mode=rotational
tween car: move 400 0 dur=1.2 ease=out(3)
tween dot-*: opacity 0 -> 1 delay=0.2 step=1
along marker: track rotate=auto dur=3
draw curve: dur=3 ease=linear
stagger: dot-* 0.08 from=800,450
loop wheels: rotate -360 0.9 on=wheel-*
loop trees: scroll -1600 6
step 1: pause wheels, trees; seek x 2
track amplitude: 0 0, 2 30 ease=smooth repeat
loop wave: wave 180 140 @amplitude
parallax trees-far: 0.3
tracks: figures/x.anim  %% more lines, the same schema
:::
```
:::

Every line names elements of the drawing by `id`, globs allowed, in the drawing's own units.
`ease=` is `linear`, `smooth`, `in`, `out`, `in-out(p)`, `cubic-bezier(…)`, `spring(k,d)` or `steps(n)`.
A `loop` is `rotate`, `move`, `scale`, `opacity`, `scroll`, `rock`, `jitter`, `pulse`, `twinkle`, `rings` or `wave`, and runs on through steps until a `step` rule stops it.

:::notes
A tween's `from` is the value at its step's entry; stepping back or jumping shows each step's end, loops running.
The next slides show each kind of line in use: a circle that becomes a square, a heart and FAIR's logo; the summary
clips of beam instrumentation, from wave fronts and sound ranging to a button pickup, a linac, a beam's ring-down, radar
and the beam's noise; and a car with loops and a camera move with parallax.
:::

# SVG-based Animations<br>a Camera over one large Drawing, framed Piece by Piece {#injector}

:::layout
source: figures/facility.svg
anchor: injector
:::

This frames the injector of a drawing far larger than the view.

:::notes
In the manner of Sozi: one drawing, and each slide a frame of it. The next two slides frame other parts of the same
drawing, so the viewer moves the camera between them instead of cutting.
:::

# SVG-based Animations<br>between Frames the Camera moves, it does not cut {#ring}

:::layout
source: figures/facility.svg
anchor: ring
:::

One master, one picture: the move is automatic.

:::notes
Unrelated scenes cross-fade instead, and an author overrides either with `transition:` -- `cut`, `fade`,
`fade-through`, `camera`, `zoom`, or `push`, `cover` and `uncover`, each also `-left`, `-right`, `-up` or `-down`. A
long camera move pulls back on its way, along van Wijk and Nuij's optimal path, unless a `via` frame says how.
:::

# SVG-based Animations<br>the Camera turns with the Drawing: rotate {#experiment}

:::layout
source: figures/facility.svg
anchor: experiment
rotate: 90
:::

The experiment lies beneath the ring, turned a quarter; `rotate: 90` turns the camera with it on the way down.

:::notes
Easing is smoothstep, so a move neither starts nor stops abruptly, and the turn rides the same easing as the move.
The same camera works over a photograph, next.
:::

# SVG-based Animations<br>one Shape, four Steps {#svg-chain}

:::layout
source: figures/anim-chain.svg
:::

:::animate
morph: mark-circle -> mark-square
morph: mark-square -> mark-heart
morph: mark-heart -> mark-logo
:::

:::step {in=morph dur=1 after=1.5}

:::step {in=morph dur=1 after=1.5}

:::step {in=morph dur=1 after=1.5}

:::notes
One drawing holds a circle, a square on step 1, a heart on step 2 and the FAIR logo on step 3 (`data-step`); each
`morph:` line pairs a shape with the next, and each step morphs into the next 1.5 s after the one before, its
outline resampled and matched, its colour mixed in linear light. A square into a heart starts its outline where its
points travel least; the heart becomes FAIR's orange arc, and the letters, the dot and the second arc, which have no
partner, fade in. The logo's own paths, their colours written on each path, share the shapes' view box, so every
morph is between outlines of one drawing size.
:::

# SVG-based Animations<br>X-ray Diffraction: Bragg's Law {#clip-01}

:::layout
source: figures/clip-01-waves.svg
:::

:::animate
tracks: figures/clip-01-waves.anim
:::

:::notes
Station 1, after the summary clips: 1887, the waves are real. Hertz's dipole sends Maxwell's wave across the board;
then the same wave, ten billion times shorter, meets a crystal (1912–13). Two planes reflect it; the lower
reflection lags by $2d\sin\theta$. Out of step the two cancel, and as the angle sweeps into step they add to twice the
height: $2d\sin\theta = n\lambda$. The bright spot on the film becomes Laue's photograph.
:::

# SVG-based Animations<br>How to find your Dragon {#clip-02}

:::layout
source: figures/clip-02-sound-ranging.svg
:::

:::animate
tracks: figures/clip-02-sound-ranging.anim
:::

:::notes
Station 2, after the summary clips: sound ranging, 1916. Laue's disc becomes the dragon, the four lattice planes become
four microphones behind the front. Each report reaches each microphone a little later the farther it is; rifles and
near bursts crack among them. Tucker's hot-wire microphone answers only to the dragon's slow report, a band from 2 to
15 Hz, so the filtered channels show just the reports; their time differences give three hyperbolae that cross at
the dragon.
:::

# SVG-based Animations<br>RF Σ-Δ-Hybrid Beam Position Detection {#clip-03}

:::layout
source: figures/clip-03-bpm.svg
:::

:::animate
tracks: figures/clip-03-bpm.anim
:::

:::notes
Station 3, after the summary clips: the dragon becomes the bunch, the four microphones become the buttons of a pickup
on a short stretch of pipe. The bunch passes every half second carrying its own field: in a smooth pipe a fast bunch's
field is a thin disc (about the bunch length over $\gamma$), its lines ending on the wall as the image charge that
travels with it; nothing is radiated. Each button collects the lines that end on it, the nearer the more, so as the
disc crosses the buttons each channel gives a pulse (rise and fall: the button sees the charge arrive and leave) that
swells and shrinks as the beam drifts. The field lines drawn carry equal flux, so their count on a button is its
amplitude. From the amplitudes, $x \propto (R - L)/(R + L)$ and $y \propto (T - B)/(T + B)$: one measurement per
passage, drawn below the channels against time; the end-on inset shows the beam and the cross following it. A slow
beam spreads its field along the pipe, and the pulses widen.
:::

# SVG-based Animations<br>ToF: Time of Flight {#clip-04}

:::layout
source: figures/clip-04-speed.svg
:::

:::animate
tracks: figures/clip-04-speed.anim
:::

:::notes
Station 4, after the summary clips: the pickup's cross-section turns into a pipe seen in perspective, the four
electrodes into four pickups along it. A bunch at a constant speed passes them one after another; with the pickups
equally spaced, the pulses arrive at equal intervals, and the speed is $v = L/\Delta t$.
:::

# SVG-based Animations<br>ToF → Energy at low β {#clip-04b}

:::layout
source: figures/clip-04-linac.svg
:::

:::animate
tracks: figures/clip-04-linac.anim
:::

:::notes
The same pipe, now with drift tubes: alternate tubes hang on opposite poles of one radio-frequency supply, and the
voltage flips while the bunch is shielded inside a tube, so every gap it crosses pushes it on. Ising proposed it in
1924, Widerøe built the first in 1928, Alvarez made the tubes part of one resonant cavity. Faster after every gap, the
bunch reaches the equally spaced pickups at shrinking intervals: $v = L/\Delta t$ and $E = \tfrac{1}{2} m v^2$.
:::

# SVG-based Animations<br>HV kick or RF chirp it, and hear it ring {#clip-05}

:::layout
source: figures/clip-05-btf.svg
:::

:::animate
tracks: figures/clip-05-btf.anim
:::

:::notes
Station 5, after the summary clips: the straight pipe bows into a stretch of a ring, a kicker with a known drive sits on
it; one kick and the beam rings at its tune, the wiggle travelling along the train; then a sweep of the drive, and the
ratio of each pickup's response to the drive, $|H(f)|$, builds up in the spectrum column and peaks at the tune.
:::

# SVG-based Animations<br>Radar: Pulse and Chirp Echo Ranging {#clip-06}

:::layout
source: figures/clip-06-radar.svg
:::

:::animate
tracks: figures/clip-06-radar.anim
:::

:::notes
Station 6, after the summary clips: the machine fades, its pickups become receiving antennas and the kicker the
transmitter; the beam becomes a dragon over the place where it stood in 1916. A short pulse goes out, its echo
reaches each antenna after the transmitter's leg plus its own; then a long chirp, buried in noise at the antennas,
which the matched filter compresses back into a sharp peak. One range ellipse and 1916's hyperbolae meet at the
same place.
:::

# SVG-based Animations<br>Schottky Noise Spectra {#clip-07}

:::layout
source: figures/clip-07-schottky.svg
:::

:::animate
tracks: figures/clip-07-schottky.anim
:::

:::notes
Station 7, after the summary clips: the antennas fold onto a storage ring as pickups, the dragon becomes a bunch
that spreads round the ring into a coasting beam; each particle circles at its own revolution frequency, set by its
momentum. Each pickup hears the particles pass as noise; the spectrum shows a band at every harmonic of the
revolution frequency, $n$ times wider at the $n$-th, since $\Delta f / f = \eta \, \Delta p / p$.
:::

# SVG-based Animations<br>Stochastic Cooling {#clip-08}

:::layout
source: figures/clip-08-cooling.svg
:::

:::animate
tracks: figures/clip-08-cooling.anim
:::

:::notes
Station 8, after the summary clips: stochastic cooling. Pickup 1 hears the beam's noise, an amplifier sends it across
the ring, so the signal arrives at the kicker before the particles do, and the kicker nudges each particle towards
the nominal momentum. The beam's spread across the pipe shrinks, the particles' speeds draw together, and the Schottky
bands narrow and grow taller, their area kept.
:::

# SVG-based Animations<br>a Car drives in, the Trees pass by {#svg-car}

:::layout
source: figures/anim-car.svg
:::

:::animate
tween car: move 900 0 -> 0 0 dur=3 ease=out(3)
loop wheels: rotate -360 0.9 on=wheel-*
loop body: rock 1.2 0.7 on=car-body
loop trees-far: scroll -1600 16
loop trees-near: scroll -1600 6
step 1: pause wheels, body, trees-far, trees-near
:::

`loop` keeps a motion running across steps: wheels turn, the body rocks, two rows of trees scroll at two speeds.

:::step

`step 1: pause …` holds every loop where it stands.

:::notes
The car's move is a `tween` from 900 to its place; the loops start at the slide's arrival and run on through any step
that has no rule for them. A scrolled layer is drawn twice, one width apart, so its edge never shows. `stop` would
return a loop to its rest pose; `pause` keeps it where it is, and `resume` goes on from there.
:::

# SVG-based Animations<br>the Camera moves in, the Trees move by their Distance {#svg-car-close}

:::layout
source: figures/anim-car.svg
anchor: car-close
duration: 2.5
:::

:::animate
loop wheels: rotate -360 0.9 on=wheel-*
loop body: rock 1.2 0.7 on=car-body
loop trees-far: scroll -1600 16
loop trees-near: scroll -1600 6
parallax trees-far: 0.3
parallax trees-near: 0.65
:::

`parallax` says how far a layer moves with the camera: 1 with the drawing, less as if further away.

:::notes
One drawing, two frames of it: the camera moves from the whole road to the car. The road and the car move with the
drawing; the near trees keep back a third of the move and the far ones more than two thirds, so they seem to lie
behind each other.
:::

# Photograph as a Stage<br>Where is Wally? {#search-slide}

:::regions
source: media/Science_FAIR.webp
fair-stand: 0.812500 0.370370 0.171875 0.212963
charlemagne: 0.369792 0.092593 0.109375 0.324074
wally: 0.242188 0.333333 0.078125 0.148148
:::

:::layout
source: media/Science_FAIR.webp
:::

Each key moves to the next `:::stop`; only the picture moves.

`:::regions` names `wally: 0.24 0.33 0.08 0.15`, and `:::stop {region=wally}` frames it.

:::notes
Under `camera: image`, the default, only the picture moves inside its box. `region=` names a region the `:::regions`
block declared, or gives four fractions of the picture. `via=whole` pulls back to the whole picture on the way,
`duration=` sets the pace. The empty last stop frames the whole picture again.
:::

:::stop {region=fair-stand}
:::

:::stop {region=charlemagne}
:::

:::stop {region=wally via=whole duration=2}
:::

:::stop
:::

# 5th Solvay Conference on Electrons and Photons<br>Brussels, 24-29 October 1927 {#solvay}

:::layout
source: media/Solvay_conference_1927.webp
camera: slide
:::

:::view
next: fork
:::

Seventeen of the twenty-nine in this photograph were or became Nobel laureates.[^solvay]

[^solvay]: B. Couprie, *Fifth Solvay International Conference on Electrons and Photons*, photograph, Brussels, 1927. Public domain.

:::notes
The same `:::stop`s under `camera: slide`: the whole slide is magnified, heading and words included, and a stop's
lines are the box shown beside the region while it is current. `box=` picks the side. The empty last stop is the
slide as it was authored.
:::

:::stop {region="0.2375 0.4360 0.075 0.1272"}
## William Lawrence Bragg<br>(1890-1971)

X-ray crystallography:<br>Bragg's law and the first crystal structures

Nobel Prize: 1915 (Physics)

:::aside
```markdown
:::stop {region="0.2375 0.4360
             0.075 0.1272"}
## William Lawrence Bragg ...
:::
```
:::
:::

:::stop {region="0.2906 0.4905 0.075 0.1272"}
## Marie Curie<br>(1867-1934)

radioactivity;<br>discovered polonium and radium

Nobel Prizes: 1903 (Physics),<br>1911 (Chemistry)
:::

:::stop {region="0.8344 0.4450 0.075 0.1272" via=whole duration=3}
## Niels Bohr<br>(1885-1962)

the structure of the atom;<br>complementarity

Nobel Prize: 1922 (Physics)
:::

:::stop {region="0.5156 0.5086 0.075 0.1272"}
## Albert Einstein<br>(1879-1955)

special and general relativity;<br>light quanta and the photoelectric effect

Nobel Prize: 1921 (Physics)
:::

:::stop
:::

# Branching<br>Next goes on; a Click takes a Detour {#fork}

:::layout
grid: [(content)], [(diagram)]:3
:::

:::view
next: rejoin, branch-a, branch-b
:::

`Next` goes straight on.
A branch is a detour, taken by a click on it, here or in the drawing: [branch A](#branch-a), [branch B](#branch-b).

:::diagram {centre}
![the fork](figures/branch-fork.svg)
:::

# Branch A<br>a Detour; Next rejoins {#branch-a}

:::layout
grid: [(content)], [(diagram)]:3
:::

:::view
next: rejoin
:::

`Next` rejoins; `Previous` goes back the way you came.

:::diagram {centre}
![branch A](figures/branch-a.svg)
:::

# Branch B<br>the other Detour {#branch-b}

:::layout
grid: [(content)], [(diagram)]:3
:::

:::view
next: rejoin
:::

`Next` rejoins; `Previous` goes back the way you came.

:::diagram {centre}
![branch B](figures/branch-b.svg)
:::

# Rejoined<br>both Detours end here {#rejoin}

:::layout
grid: [(content)], [(diagram)]:3
:::

The deck carries on from here, into its live part.

:::diagram {centre}
![rejoined](figures/branch-rejoin.svg)
:::

# Slide Transitions<br>how the next Slide arrives, said by that Slide {#transitions}

:::layout
grid: [(content, 0.4), (stage)]:9, [(skip)]:1
:::

:::stage
id: tour
region: stage
from: markdown
to: solvay
transitions: push-up, cover-left, uncover-right, fade-through, zoom, fire, fire2, crt, glitch, waterfall, sine, disintegrate, ripple, curl, cube, flip, hexagons, burn, ripple2, rombic
:::

A slide's `:::layout` says how it arrives, with `duration:` in seconds; Next plays each one on the right.
[Fire and morph at full size](#tour-fire) are a detour.

:::skip
[[ skip to next](#live)]{size=140%}
:::

```markdown {follow}
%% @step
transition: push-up
%% @step
transition: cover-left
%% @step
transition: uncover-right
%% @step
transition: fade-through
%% @step
transition: zoom
%% @step
transition: fire
%% @step
transition: fire2
%% @step
transition: crt
%% @step
transition: glitch
%% @step
transition: waterfall
%% @step
transition: sine
%% @step
transition: disintegrate
%% @step
transition: ripple
%% @step
transition: curl
%% @step
transition: cube
%% @step
transition: flip
%% @step
transition: hexagons
%% @step
transition: burn
%% @step
transition: ripple2
%% @step
transition: rombic
```

:::view
next: live, tour-fire
:::

:::notes
A transition belongs to the slide it leads to, so a deck reads one way whichever slide it came from. Moves: `cut`,
`fade`, `fade-through`, `camera`, `zoom`, `push`, `cover` and `uncover` -- each of the last three also `-left`,
`-right`, `-up` or `-down` -- and `morph`; any other name is an effect, the viewer's own or the deck's `effects/`
(`fire`, `fire2`, `waterfall`, `hexagons`, `burn`, `ripple2` and `rombic` are this deck's). The detour returns here; Next goes straight on. A camera move over one picture pulls back on its way, as far as the distance needs (van Wijk and
Nuij's optimal path), unless a `via` frame says how.
:::

# fire<br>the old Slide burns away {#tour-fire}

:::layout
transition: fire
duration: 2
:::

`transition: fire`

![the Solvay conference, 1927](media/Solvay_conference_1927.webp)

:::view
next: tour-morph-a
:::

# Morph<br>what both Slides show moves; the Rest fades {#tour-morph-a}

:::layout
transition: fire
duration: 2
:::

Signal

:::view
next: tour-morph-b
:::

# Morph<br>what both Slides show moves; the Rest fades {#tour-morph-b}

:::layout
transition: morph
duration: 2
:::

Antenna, then filter, then decimation, then the

Signal

`transition: morph` -- a block with the same `{#id}`, or the same words, on both slides travels from where it was to where it is.

:::view
next: transitions
:::

# Live Charts<br>based on a GR4 Flow-Graph {#live}

:::layout
grid: [(after)], [(charts)]:6
:::

:::gr4
id: charts
region: charts
workflow: workflows/controlled-sines.grc
lifecycle: run-while-visible
aspect: 4:3
fallback: fallback/live-charts.webp
:::

:::after
follows the same API syntax as OpenDigitizer[^opendigitizer]: `workflows/controlled-sines.grc`
:::

[^opendigitizer]: FAIR and GSI, *OpenDigitizer*, software, 2026. [Online]. Available: https://github.com/fair-acc/opendigitizer

:::notes
A live region is declared, not placed: the document names a workflow, the layout says where it goes. The workflow is
OpenDigitizer's own example, a sine and its sum with a second one, drawn by OpenDigitizer in the deck's colours and
type.
:::

# Live Chart<br>OpenDigitizer Plots with Event Annotations {#live-timing}

:::layout
grid: [(caption)], [(timing)]:5
:::

:::gr4
id: timing
region: timing
workflow: workflows/functions.grc
lifecycle: run-while-visible
fallback: fallback/live-timing-timing.webp
:::

:::caption
from `workflows/functions.grc`, with the timing events that trigger function changes.
:::

# Live Chart<br>Spectrum View {#live-spectrum}

:::layout
grid: [(caption)], [(spectrum)]:5
:::

:::gr4
id: spectrum
region: spectrum
workflow: workflows/spectrum.grc
lifecycle: run-while-visible
fallback: fallback/live-spectrum-spectrum.webp
:::

:::caption
A clock, a test spectrum generator and the sink that shows it, from `workflows/spectrum.grc`.
:::

:::notes
Each live slide runs its own graph on GR4's thread pools; all of them draw into the one canvas.
:::

# Live Chart<br>Dashboard & Flow-Graph Views w/ Toolbar {#live-graph}

:::place
dashboard: 0.048 0.15 0.40 0.78
graph: 0.48 0.15 0.47 0.52
toolbar_title: 0.48 0.69 0.47 0.05
toolbar: 0.48 0.74 0.47 0.19
:::

:::gr4
id: dashboard
region: dashboard
workflow: workflows/modulated-sines.grc
lifecycle: run-while-visible
toolbar: toolbar
fallback: fallback/live-graph-dashboard.webp
:::

:::gr4
id: graph
region: graph
workflow: workflows/modulated-sines.grc
widget: flowgraph
lifecycle: run-while-visible
fallback: fallback/live-graph-graph.webp
:::

:::toolbar_title
### Toolbar:
:::

:::notes
One workflow three times: what it draws, what it is, and what controls it. The carrier (sine 1, 12 Hz) times the
modulation (sine 2, 5 Hz), plus noise, so the spectrum shows lines at 12 ± 5 Hz, 7 and 17 Hz; the controls set each
source while the graph runs, and the flow graph leaves them out, since the toolbar shows them.
:::

# Live Chart<br>w/ Microphone Source & Schmitt-Trigger (clap your hand) {#live-audio}

:::place
audio: 0.048 0.115 0.904 0.76
toolbar: 0.048 0.885 0.904 0.06
:::

:::gr4
id: audio
region: audio
workflow: workflows/microphone.grc
needs: audio
standby: workflows/clap.grc
lifecycle: run-while-visible
toolbar: toolbar
:::

:::notes
Until the browser grants the microphone, `standby:` plays a recorded clap instead. A region with no `standby:` shows its
`fallback:` recording until then, its toolbar kept, so a control in the workflow can grant the device, as
OpenDigitizer's RTL-SDR connect button does for `needs: usb`.
:::

# Effect Shaders<br>Effects the Deck brings along, compiled when the Slide needs them {#effects}

:::layout
grid: [(syntax, 0.5), (content)]
:::

:::syntax {size=85%}
```glsl
// @name    starnest
// @uses    background viewport break
// @author  Pablo Roman Andrioli
// @source  https://www.shadertoy.com/view/XlfGRj
// @licence MIT

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = fragCoord.xy / iResolution.xy - .5;
    …
}
```
:::

:::content
An effect is one GLSL file in the deck's `effects/` folder, named after the file;
`mainImage` is called once per pixel with the clock, the pointer, the theme's colours and the `@param` values as uniforms;
`@author`, `@source` and `@licence` say where it comes from.

The viewer brings its own too:
`crt`, `glitch`, `sine`, `disintegrate`, `ripple`, `curl`, `cube`, `flip` and `laser`;
`fire`, `fire2`, `waterfall`, `hexagons`, `burn`, `ripple2` and `rombic` are this deck's.

A slide names one as a `transition:`, a `background:`, an `overlay:`, a `:::shader` viewport, or a step's `in=`.
:::

:::notes
`//--- pass: BufferA` … `Image` splits a file into passes that feed each other through `@channel0 BufferA`, for
effects that remember the frame before. A shader that does not compile is listed under Problems with its file and
line, and the slide is drawn without it.
:::

# Background<br>behind the Words, over the Theme {#effect-background}

:::layout
grid: [(syntax, 0.45), (content)]
background: starnest
:::

:::syntax
```markdown
:::layout
background: starnest
:::
```

```yaml
# index.yml: every slide that names none
background: starnest
```
:::

:::content
The background runs on while the next slide shows the same one,
and starts again otherwise; `background: none` turns the deck's off for one slide.

Zoom in: it is drawn into the slide like a picture and moves with it.
The star field is "Star Nest" by Pablo Roman Andrioli, unchanged[^starnest].
:::

[^starnest]: P. R. Andrioli, "Star Nest," GLSL fragment shader, MIT licence. [Online]. Available: https://www.shadertoy.com/view/XlfGRj

# Viewport<br>an Effect in a Box, like a live Chart {#effect-viewport}

:::layout
grid: [(syntax, 0.45), (screen)]
:::

:::syntax
```markdown
:::shader
id: stars
region: screen
effect: starnest
scale: 0.5          %% renders at half size
fps: 30
lifecycle: persistent
:::
```
:::

:::shader
id: stars
region: screen
effect: starnest
scale: 0.5
fps: 30
lifecycle: persistent
:::

:::notes
Press and drag inside it: the effect sees the pointer as `iMouse` and turns the star field. An effect with
`@param` lines takes `params: name=value …`. `lifecycle: persistent` keeps its clock running
while the slide is away; otherwise it starts again on every visit.
:::

# Overlay<br>an Effect drawn from what is under it {#effect-overlay}

:::layout
grid: [(syntax, 0.45), (content)]
:::

:::syntax
```markdown
:::layout
overlay: scanlines   %% the whole slide
:::

:::content {overlay=scanlines}
This box only.
:::
```
:::

:::content {overlay=scanlines overlay.strength=1 overlay.curvature=0.3}
The effect reads the box as it was drawn, `iContent`, and draws in its place.

![the deep field](media/hubble-deep-field.webp)
:::

# Reveal<br>a Step or a Box arriving through an Effect {#effect-reveal}

:::layout
grid: [(syntax, 0.45), (content)]
:::

:::syntax
```markdown
:::step {in=dissolve}    %% its @duration
:::step {in=ripple}      %% any transition
:::step {in=curl dur=1.2}
:::step {in=crt}
:::step {in=cube}

:::content {in=dissolve dur=0.8}
The whole box.
:::
```
:::

Visible from the start.

:::step {in=dissolve}

`dissolve`: burns in through noise:
the effect mixes what was there, `iSlideFrom`, with what arrives, `iSlideTo`, as the reveal's `iProgress` goes from 0 to 1, over the effect's `@duration` unless `dur=` says otherwise.
Lorem ipsum dolor sit amet, consectetur adipiscing elit, sed do eiusmod tempor incididunt ut labore et dolore magna aliqua.

:::step {in=ripple}

`ripple`: every transition is a reveal too: a ripple spreads over the box.
Ut enim ad minim veniam, quis nostrud exercitation ullamco laboris nisi ut aliquip ex ea commodo consequat.

:::step {in=curl dur=1.2}

`curl`: a page turns from its corner.
Duis aute irure dolor in reprehenderit in voluptate velit esse cillum dolore eu fugiat nulla pariatur.

:::step {in=crt}

`crt`: a tube switches on.
Excepteur sint occaecat cupidatat non proident, sunt in culpa qui officia deserunt mollit anim id est laborum.

:::step {in=cube}

`cube`: and a cube turns its next face to the front.
Sed ut perspiciatis unde omnis iste natus error sit voluptatem accusantium doloremque laudantium, totam rem aperiam.

# Pointer and Break<br>L for a Laser Pointer, B for a Break {#effect-pointer}

:::layout
grid: [(syntax, 0.45), (content)]
:::

:::syntax
```yaml
# index.yml
pointer: laser        # the viewer's own
break:
  effect: starnest
  minutes: 10
```
:::

:::content
`L` turns the pointer into a laser dot with a fading trail, over the slide and under the menus;
left still with no button held, the dot fades out after a moment and returns with the next move.

`B` covers the slide with the break effect and counts down "back in 10:00";
`+` and `-` add or take a minute, and any navigation key ends the break where the talk left off.
:::

# References<br>every Source, numbered as cited {#references}

:::layout
grid: [(list)]:12, [(log)]
:::

:::list
Every work the deck cites, numbered as on its slides; `:::references 13-` lists them from the 13th on.
Resting on a mark shows its work, a click leads here; `:::figure {#fig:id}` numbers a picture, `[](#fig:id)` names it.

:::references
qr: https://ralphsteinhagen.github.io/gr4-present
label: this deck
:::
:::

<!-- the session's log, kept from launch: the latest warning, the count per level, and its history on a click -->
:::gr4
id: log
region: log
widget: status
:::
