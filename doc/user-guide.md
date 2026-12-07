# gr4-present user guide

Slides in Markdown, laid out by SVG masters, animated, with live GNU Radio 4 (GR4) and OpenDigitizer charts, shown
natively or in the browser and exported to PDF. The shipped deck,
[`presentations/default/talk.md`](../presentations/default/talk.md), shows every feature; the slide ids below
(`#grid`, `#svg-car`, …) point into it.

## TL;DR

A deck is a folder with `index.yml` and a Markdown file; each level-1 heading is a slide.

```yaml
# index.yml
format: gr4-presentation/1
title: My talk
entry: talk.md
```

<!-- prettier-ignore -->
```markdown
---
title: My talk
author: Jane Doe
---

# My talk<br>a subtitle {#intro}

Visible from the start.

:::step {in=fade}
Arrives with the next key.

# Live {#live}

:::layout
grid: [(after)], [(charts)]:6
:::

:::gr4
id: charts
region: charts
workflow: workflows/controlled-sines.grc
fallback: fallback/live-charts.webp
:::
```

```bash
# built at cmake-build-<preset>/src/app/gr4-present; see the README
gr4-present --presentation=/path/to/deck --windowed     # show it
gr4-present --presentation=/path/to/deck --export=steps # write a PDF, one page per step
```

Keys: Right/Space next, Left back, N notes, F full screen, L laser pointer, B break. Everything the viewer could not
read is listed under "problems" in the side menu.

## Examples

### Running the viewer

<details>
<summary>Options, browser addresses, keys</summary>

```bash
gr4-present --windowed                                     # the shipped deck
gr4-present --presentation=/home/me/talks/tour             # a deck folder
gr4-present --presentation=https://example.org/tour        # a deck on a server
gr4-present --presentation=tour.tar.gz --view=live --step=0
```

| option                                 | effect                                                    |
| -------------------------------------- | --------------------------------------------------------- |
| `--presentation=<dir, URL or .tar.gz>` | the deck; without it the built-in `presentations/default` |
| `--windowed`, `--fullscreen`           | window mode; full screen is the default                   |
| `--theme=dark`, `--theme=light`        | force a colour scheme                                     |
| `--view=<id>`, `--step=<n>`            | start at a slide and a reveal step                        |
| `--export=slides`, `--export=steps`    | write a PDF and exit ([Export](#export-and-publishing))   |

In the browser the options are address parameters (`?presentation=…&theme=dark&view=…&step=…`), and the address
follows the current slide. A local deck opens with Load (`Ctrl+O`) or by dropping a `.md` or `.tar.gz` onto the window;
see the [README](../README.md#run).

| key                                       | does                                                         |
| ----------------------------------------- | ------------------------------------------------------------ |
| Right, Down, Space, Page Down             | next step, then next slide                                   |
| Left, Up, Backspace, Page Up              | previous                                                     |
| Home                                      | first slide                                                  |
| N                                         | speaker notes                                                |
| S                                         | presenter window with notes and clocks (browser)             |
| F                                         | full screen                                                  |
| L                                         | laser pointer                                                |
| B                                         | break screen with a countdown; `+`/`-` change it by a minute |
| P                                         | play or hold a video                                         |
| Ctrl+O, Ctrl+S                            | load a deck; save the shown deck as `.tar.gz`                |
| wheel or pinch, drag, double click or Esc | zoom, pan, reset                                             |

</details>

### The deck folder

<details>
<summary>Folder layout and <code>index.yml</code> keys</summary>

Every path is relative to the deck folder. The shipped deck uses `figures/` (SVG), `media/`, `data/` (CSV),
`workflows/` (`.grc`), `fallback/`, `effects/` (GLSL) and `fonts/`. A folder without `index.yml` opens its least nested
`.md`.

```yaml
format: gr4-presentation/1
title: gr4-present
entry: talk.md
viewer: { minimumVersion: "0.1" }
fonts: { hand: fonts/PatrickHand-Regular.ttf }
sizes: { title: 36pt, subtitle: 20pt, body: 18pt, floor: 12pt, caption: 13pt }
colours: { text: { light: "#000000", dark: "#ffffff" } } # quote colours: `#` starts a YAML comment
masters: { default: figures/master.svg, blank: figures/blank.svg }
steps: { in: fade, dur: 0.3s }
transition: { duration: 0.5s, advance: 0 }
background: starnest
pointer: laser
break: { effect: starnest, minutes: 10 }
live: { legend: bottom }
export: { live_wait: 3s, dpi: 150 }
figure-numbers: false
```

Front matter of the Markdown file: `title:`, `author:`, `email:`, `numbering:` (`none`, `number`, `number-of-total`).
A slide is `# Title<br>subtitle {#id}`.

</details>

### Text, notes, references, code, tables

<details>
<summary>Text, lists, notes and footnotes (<code>#markdown</code>, <code>#references</code>)</summary>

<!-- prettier-ignore -->
```markdown
Body text, **strong**, *emphasis* and `inline code`.

- an item with a citation[^harris]

[^harris]: F. J. Harris, "On the use of windows …"

:::notes
For the presenter only: N shows them.
:::

:::references
qr: https://ralphsteinhagen.github.io/gr4-present
label: this deck
:::
```

Footnotes are numbered deck-wide in order of first citation. `{notes=off}` on a box hides its notes, `{notes=all}` on an
empty box lists all of the slide's. `:::references 13-` lists from the 13th work on; `:::qr` with `url:` and `label:`
draws a QR code alone.

</details>

<details>
<summary>Code: highlighting, reveal by line, morph between slides (<code>#code</code>, <code>#code-reveal</code>, <code>#code-morph</code>)</summary>

````markdown
```cpp {area=code_cpp size=75% #gain}
float gain = 2.0f;
// @step
float out = gain * in;
```
````

`// @step` (in the language's comment syntax) reveals the following lines with the next key; `@step N` names the step.
With `transition: morph` on the next slide, a block with the same `{#id}` keeps shared lines and moves them.

</details>

<details>
<summary>Tables (<code>#tables</code>)</summary>

```markdown
:::striped {striped}
| block | rate | note |
| :--- | ---: | :--- |
| `Decimate` | 1 / 8 | drops … |
:::
```

</details>

### Reveal steps

<details>
<summary><code>:::step</code> and its options (<code>#steps</code>, <code>#effect-reveal</code>)</summary>

<!-- prettier-ignore -->
```markdown
Visible from the start.

:::step {in=fade}
Fades in.

:::step {in=rise from=left}         %% from=left|right|above|below
:::step {in=wipe from=above dur=0.8}
:::step {in=grow}
:::step {in=fade with}              %% with the step before
:::step {after=2}                   %% 2 s later, without a key

. . .                               %% a plain pause
```

`in=` is `fade`, `rise`, `wipe`, `grow`, `morph`, or any effect or transition name (`in=dissolve`, `in=curl dur=1.2`).
A whole box arrives the same way: `:::content {in=dissolve dur=0.8}`. Next completes a slide's steps before leaving it.

</details>

### Layout

<details>
<summary>Grid (<code>#grid</code>)</summary>

```markdown
:::layout
grid: [(syntax, 0.42), (a), (b)]:3, [(c)]
:::

:::a {frame}
Lorem ipsum …
:::
```

A row is a list of `(name[, width fraction])`; `:n` is the row's height weight. Text outside a named box goes into
`content`.

</details>

<details>
<summary>Placed boxes (<code>#placed</code>)</summary>

```markdown
:::place
deep: 0.06 0.40 0.36 0.48
odd: 0.30 0.52 0.24 0.18
:::

:::odd {frame}
Over the other.
:::
```

`x y width height` as fractions of the slide, drawn in the order written.

</details>

<details>
<summary>Box options and fit to view (<code>#autoscale</code>)</summary>

`:::name {frame size=85%}`. Options: `frame`, `size=`, `font=`, `centre`, `bottom`, `left` (formulas), `striped`,
`shrink=off` (clip instead of shrink), `fit`, `notes=off|all`, `in=`, `dur=`, `after=`, `overlay=<effect>`,
`layer=above` (over live charts).

Content too tall for its box shrinks to the 12 pt floor; what still does not fit is cut and listed under problems.

</details>

<details>
<summary>Fonts, sizes, colours (<code>#fonts</code>)</summary>

```markdown
:::box {font=hand size=120%}
Written by hand, a fifth larger.
:::

[by hand]{font=hand}, [half again]{size=150%}, [12 pt]{size=12pt}, [red]{colour=#c00000}, [underlined]{underline}
```

Faces are TrueType files registered in `index.yml` by role (`body`, `bold`, `italic`, `bolditalic`, `mono`, `title`)
or by name. Sizes are points at 1280 × 720 or relative (`80%`, `1.2em`, `caption`).
`{underline}` (Pandoc's `{.underline}`) draws one line under the words in their ink, `underline=off` takes it back.

</details>

### Pictures, video, figures, plots, formulas

<details>
<summary>Pictures and video (<code>#pictures</code>, <code>#video</code>)</summary>

<!-- prettier-ignore -->
```markdown
![alt text](figures/chain.svg)

:::video
src: media/clip.webm
audio: true      %% sound only on request
autoplay: true   %% false: first frame until P
loop: true
:::
```

SVG, PNG, JPEG, GIF and WebP, still or animated. Video is WebM/VP8; `devtools/encode-video.sh <input>` converts.
A picture fills a named box by a line such as `shot_gif: media/horse-in-motion.gif` in `:::layout`.

</details>

<details>
<summary>Figures with captions</summary>

```markdown
:::figure {#fig:spectrum}
![the spectrum](figures/spectrum.png)

caption: a spectrum, measured
:::

See [](#fig:spectrum).
```

</details>

<details>
<summary>Plots (<code>#plots</code>, <code>#inline-plot</code>)</summary>

<!-- prettier-ignore -->
````markdown
```plot
type: line
source: data/bode.csv
x: frequency
y: gain
y2: phase
logx: true
```

```plot
type: bar
stacked: true
---
stage,radio,radar
1,48,36
2,24,30
```
````

</details>

<details>
<summary>Formulas (<code>#maths</code>)</summary>

```markdown
Inline $e^{i\pi} = -1$, displayed:

$$
\mathbf{F}\{x(t)\}(f) = \int_{-\infty}^{\infty} x(t)\, e^{-2\pi i f t}\, \mathrm{d}t
$$
```

</details>

### SVG masters, cameras and transitions

<details>
<summary>Masters and named areas (<code>#master</code>, <code>#areas</code>)</summary>

A master is an SVG (Inkscape works) whose rectangles with `data-present` take the slide's parts:

```xml
<rect id="title"   data-present="markdown" x="72"  y="46"  width="1456" height="86"  fill="none"/>
<rect id="content" data-present="markdown" x="72"  y="190" width="900"  height="590" fill="none"/>
<rect id="sidebar" data-present="gr4"      x="1020" y="190" width="508" height="590" fill="none"/>
<rect id="slide_number" data-present="number" x="1512" y="827" width="56" height="56" fill="none"/>
```

```markdown
:::layout
source: figures/master.svg
portrait: figures/master-portrait.svg
sidebar: figures/fair-logo.svg | figures/fair-logo-dark.svg
outline: on
:::
```

Groups `top`, `middle` and `bottom`: only `middle` stretches. A key that is not a setting names an area and its
picture (after `|`: the one for a dark background). `outline: on` shows the areas. `{#id master=blank}` on a heading
picks a master from `index.yml`, `master=none` none.

</details>

<details>
<summary>A camera over one drawing (<code>#injector</code>, <code>#ring</code>, <code>#experiment</code>)</summary>

```markdown
:::layout
source: figures/facility.svg
anchor: experiment
rotate: 90
duration: 2.5
:::
```

Consecutive slides on the same drawing move a camera to the element `anchor:` names; a `via` frame shapes long moves.

</details>

<details>
<summary>A photograph as a stage (<code>#search-slide</code>, <code>#solvay</code>)</summary>

```markdown
:::regions
source: media/Science_FAIR.webp
wally: 0.242188 0.333333 0.078125 0.148148
:::

:::layout
source: media/Science_FAIR.webp
:::

:::stop {region=wally via=whole duration=2}
:::

:::stop
:::
```

Each `:::stop` is a step framing one region; an empty one shows the whole picture. `camera: slide` magnifies the whole
slide and shows a stop's lines beside the region (`box=` picks the side).

</details>

<details>
<summary>Branching (<code>#fork</code>, <code>#branch-a</code>, <code>#rejoin</code>)</summary>

```markdown
:::view
next: rejoin, branch-a, branch-b
:::

A detour: [branch A](#branch-a).
```

The first entry is where Next goes; the others are taken by a click. Back returns the way you came.

</details>

<details>
<summary>Transitions, effects, backgrounds (<code>#transitions</code>, <code>#effects</code>)</summary>

<!-- prettier-ignore -->
```markdown
:::layout
transition: fire        %% on the arriving slide
duration: 2
background: starnest    %% `none` turns the deck's off
overlay: scanlines
:::

:::shader
id: stars
region: screen
effect: starnest
scale: 0.5
fps: 30
lifecycle: persistent
:::
```

Transitions: `cut`, `fade`, `fade-through`, `camera`, `zoom`, `push`, `cover`, `uncover` (the last three with
`-left|-right|-up|-down`), `morph` (moves blocks with the same `{#id}` or words), or an effect: `crt`, `glitch`,
`sine`, `disintegrate`, `ripple`, `curl`, `cube`, `flip`, or a file in `effects/`. `advance: <s>` moves on by itself.

An effect is a GLSL file with a Shadertoy-style `mainImage` and header lines `@name`, `@uses`, `@author`, `@source`,
`@licence`, `@param`. Parameters: `params: name=value …` in `:::shader`, `overlay.<param>=` on a box.

</details>

<details>
<summary>Light and dark</summary>

The viewer follows the system scheme; the side menu or `--theme=` forces one. `colours: text:` sets the ink per
scheme; a picture given as `light.svg | dark.svg` is picked by the brightness behind it.

</details>

### Animating SVG slides

An `:::animate` block animates the slide's master, or the figure named by `source:`. Lines name elements by their SVG
`id` (globs `*`, `?`; set ids in Inkscape's object properties), in the drawing's own units. Slide `#svg-animate` uses
every kind of line.

<details>
<summary>A morph chain, one shape per step (<code>#svg-chain</code>)</summary>

The drawing holds the square, heart and logo with `data-step="1"`, `"2"`, `"3"`.

```markdown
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
```

</details>

<details>
<summary>A car driving in; loops paused by a step (<code>#svg-car</code>)</summary>

<!-- prettier-ignore -->
```markdown
:::animate
tween car: move 900 0 -> 0 0 dur=3 ease=out(3)
loop wheels: rotate -360 0.9 on=wheel-*
loop body: rock 1.2 0.7 on=car-body
loop trees-far: scroll -1600 16
loop trees-near: scroll -1600 6
step 1: pause wheels, body, trees-far, trees-near
:::

:::step
```

</details>

<details>
<summary>Camera with parallax layers (<code>#svg-car-close</code>)</summary>

```markdown
:::layout
source: figures/anim-car.svg
anchor: car-close
duration: 2.5
:::

:::animate
parallax trees-far: 0.3
parallax trees-near: 0.65
:::
```

</details>

<details>
<summary>A generated clip from a sidecar file (<code>#clip-01</code> … <code>#clip-08</code>)</summary>

```markdown
:::animate
tracks: figures/clip-01-waves.anim
:::
```

<!-- prettier-ignore -->
```text
%% a comment
track flash-1 opacity: 0 0, 6.332 0, 6.342 1, 6.822 0
tween before: opacity 0 dur=0.6 ease=smooth
draw trace-1: delay=2 dur=8 ease=linear by=x
loop hertz: wave @hertz-length @hertz-speed @hertz-height on=hertz-wave envelope=none
loop circle-1: along orbit-20 2.83872 on=dot-1 phase=0.46176
```

</details>

<details>
<summary>Reference: every line</summary>

| line                                                        | does                                                                  |
| ----------------------------------------------------------- | --------------------------------------------------------------------- |
| `source: <figure>`                                          | animate that figure of the slide instead of the master                |
| `morph: a -> b, dot-* -> bar-* [start=n] [mode=rotational]` | pair shapes; a glob pairs the n-th with the n-th                      |
| `tween <ids>: <property> [<from> ->] <to>`                  | animate once; `from` defaults to the value at the step's entry        |
| `along <ids>: <path id> [rotate=auto]`                      | move along a (hidden) path at an even pace                            |
| `draw <ids>: [by=x]`                                        | reveal a stroke; `by=x` from left to right, dashes kept               |
| `stagger: <ids> <seconds> [from=x,y]`                       | start each later, in document order or by distance from a point       |
| `loop <name>: <motion> <numbers> [on=<ids>]`                | a motion running across steps; acts on `<name>` unless `on=`          |
| `step <n>: stop a; start b; pause c; resume d; seek e 2.5`  | what entering step n does to loops; no rule leaves a loop alone       |
| `track <ids> <property>: t v, t v, …`                       | keyframes in seconds from the step's entry; numbers or colours        |
| `track <name>: t v, …`                                      | a named value a loop reads as `@name`                                 |
| `parallax <layer id>: <factor>`                             | how far an Inkscape layer follows a camera move (1 with it, 0 fixed)  |
| `tracks: <file>`                                            | read more lines from a sidecar (`%%` comments; no `#` or `:::` lines) |

- **Properties** (`tween`, `track`): `move dx dy`, `rotate deg [cx cy]`, `scale s [s]`, `opacity`, `fill`, `stroke`,
  `stroke-width`, `r`, `rx`, `ry`; `track` also `d`, whose keys are points `x y x y …` of one count.
- **Timing** (`tween`, `along`, `draw`): `dur=` (default: the slide's `duration:`), `delay=`, `ease=`, `step=` (default
  0, the slide's arrival). `track`: `ease=linear|smooth|hold`, `repeat`, `step=`; it holds its end values.
- **Easing**: `linear`, `smooth` (default), `in`, `out`, `in-out` with an optional power (`out(3)`),
  `cubic-bezier(a,b,c,d)`, `spring(stiffness,damping)`, `steps(n)`.
- **Loop motions**: `rotate deg period [cx cy]`, `move dx dy period`, `scale s period`, `opacity a period`,
  `scroll distance period [y]`, `rock deg period [cx cy]`, `jitter amplitude period`, `pulse depth period [spread]`,
  `twinkle depth period [spread]`, `rings speed spacing [fade]`, `wave wavelength speed amplitude [envelope=none]`,
  `along <path id> period`. Options: `on=`, `repeat=n|infinite`, `yoyo`, `step=`, `delay=`, `phase=`; any number may
  be `@name`.
- **Steps**: stepping back replays the step; jumping shows each step's end state. Elements with `data-step="n"` appear at step n;
  `:::step {in=morph}` morphs into them, and the morph source is hidden from then on. Between two slides,
  `transition: morph` morphs their paired elements; a `stagger:` or `along` line on exactly one side of a `morph:`
  staggers or bends the pairs.

</details>

<details>
<summary>Keeping it fast, and limits</summary>

Static parts are drawn once; each moving element is redrawn every frame, so cost grows with the size and number of
moving parts.

- Keep moving elements few and small; an element moves together with its highest ancestor carrying opacity, a clip
  path, a mask or a filter, so clip each moving child, not a big group.
- Thin long traces to about one point per pixel or two.
- A part whose animations have all ended is merged into the static picture by itself.
- In generated sidecars, prefer `loop … along` and `loop wave` over sampled `track` lines: they are far smaller.

Limits: no expressions or scripting (a physics-driven value is a `track` written by a script); a `<use>` of an
animated element is refused; text does not morph, a changed string cross-fades; gradients morph only with matching
stops; an unpairable pair cross-fades.
Caps against runaway decks, each told once: 50 notes, 4096 lines per plan, 256 morph pairs, 4096 points per `d` key.

</details>

### Live GR4 and OpenDigitizer

<details>
<summary>A live region (<code>#live</code>, <code>#live-audio</code>)</summary>

```markdown
:::gr4
id: charts
region: charts
workflow: workflows/controlled-sines.grc
lifecycle: run-while-visible
aspect: 4:3
fallback: fallback/live-charts.webp
:::

:::gr4
id: audio
region: audio
workflow: workflows/microphone.grc
needs: audio
standby: workflows/clap.grc
toolbar: toolbar
:::
```

| field         | meaning                                                             |
| ------------- | ------------------------------------------------------------------- |
| `id`          | the region's name                                                   |
| `region`      | the box it is drawn in (grid cell, placed box or master area)       |
| `workflow`    | the `.grc` flow graph                                               |
| `lifecycle`   | `run-while-visible`                                                 |
| `aspect`      | the chart's aspect ratio                                            |
| `fallback`    | picture shown where the graph cannot run                            |
| `widget`      | `flowgraph` draws the graph, `status` the session's log             |
| `toolbar`     | the box for its controls (`here`: above the charts)                 |
| `needs`       | a browser device: `audio`, `usb` (RTL-SDR)                          |
| `standby`     | a workflow run until the device is granted or when `workflow` fails |
| `legend`      | where the charts' shared legend goes                                |
| `export_wait` | seconds the region runs before its PDF page is taken                |

Other variants: `#live-timing`, `#live-spectrum`, `#live-graph`.

</details>

<details>
<summary>Workflows and where they run</summary>

A `.grc` file is OpenDigitizer's YAML flow graph: `blocks:` (each an `id:` such as
`gr::basic::SignalGenerator<float32>` with `parameters:`), `connections:` as `[source, port, sink, port]`, and a
`dashboard:`. Start from `workflows/controlled-sines.grc`. A `DigitizerUi::ImControlNumber` block sets the setting its
`target_map` names (`"sineSource1:frequency"`). GR4 ignores a misspelt settings key silently: check a new workflow on
screen.

- Native builds and the `WASM-Debug`/`WASM-Release` browser builds (the `full` archive) run live regions.
- `WASM-Minimal` (the `minimal` archive) and the browser's presenter window show the `fallback:` pictures.
- `node devtools/record-fallbacks.mjs <viewer-web dir> <deck dir> [--write]` records the fallback pictures.

</details>

### Export and publishing

<details>
<summary>PDF</summary>

```bash
gr4-present --presentation=/home/me/talks/tour --export=slides                       # a page per slide
gr4-present --presentation=/home/me/talks/tour --export=steps --export-to=tour.pdf   # a page per step
```

Text and SVG stay vectors; `--export-dpi=` or `export: { dpi: }` caps pictures. Animations export at each step's end
state. The export opens a window: use a virtual display (Xvfb) on a headless machine. In the browser the side menu
offers the same.

</details>

<details>
<summary>Web viewer and GitHub Pages</summary>

```bash
node devtools/serve.mjs --directory cmake-build-WASM-Release/viewer-web   # the viewer
node devtools/serve.mjs --directory /home/me/talks --cors                 # decks for a viewer elsewhere
```

`--host 0.0.0.0` serves the network (with `--https`), `--relay` follows the slide across windows. "download viewer +
deck" in the side menu saves both as a `.tar.gz` that serves itself offline.

```yaml
- uses: RalphSteinhagen/gr4-present/.github/actions/deck-site@v0.1.2
  with:
    deck: talk # the folder holding index.yml
    version: v0.1.2
    flavour: full # or minimal
```

</details>

### Troubleshooting

<details>
<summary>The problems list and common notes</summary>

The side menu's problems list shows everything that could not be read or drawn, and the viewer's version. The
terminal or browser console has operator messages.

- **Layout:** a bad `grid:`; content cut at the 12 pt floor; a glyph missing from a face.
- **Navigation:** `--view=`, a link or `next:` naming no slide.
- **Animation:** a line without a colon; an id matching nothing; a `<use>` of an animated
  element. Sidecar notes name the file and line.
- **Effects:** a shader that does not compile (file and line).
- **Renamed keywords** keep working for one release with a note naming the new spelling.

A live region stays empty: check the problems list, whether the build has the live runtime, and whether the device
was granted.

</details>
