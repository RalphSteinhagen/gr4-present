#include <benchmark.hpp>

#include <lunasvg.h>

#include "AnimDrawings.hpp"
#include "SvgAnimation.hpp"
#include "SvgImage.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <format>
#include <memory>
#include <ranges>
#include <string>
#include <tuple>
#include <vector>

// can a loaded lunasvg document be changed and drawn again, and at what cost, for a
// 1600 x 900 drawing of 200 paths in ten groups of twenty, as an Inkscape drawing has them (inline `style`)

namespace {

constexpr int kWidth         = 1600;
constexpr int kHeight        = 900;
constexpr int kGroups        = 10;
constexpr int kPathsPerGroup = 20;

[[nodiscard]] std::string blob(float cx, float cy, float r, float phase) {
    std::string d = std::format("M {:.2f} {:.2f}", cx + r, cy);
    for (int k = 1; k <= 8; ++k) {
        const float a0 = static_cast<float>(k - 1) * 0.785398f;
        const float a1 = static_cast<float>(k) * 0.785398f;
        const float r1 = r * (1.0f + 0.25f * std::sin(phase + static_cast<float>(k)));
        d += std::format(" C {:.2f} {:.2f} {:.2f} {:.2f} {:.2f} {:.2f}", cx + r * std::cos(a0 + 0.3f), cy + r * std::sin(a0 + 0.3f), cx + r1 * std::cos(a1 - 0.3f), cy + r1 * std::sin(a1 - 0.3f), cx + r1 * std::cos(a1), cy + r1 * std::sin(a1));
    }
    return d + " Z";
}

[[nodiscard]] std::string drawing() {
    std::string svg = std::format(R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="{0}" height="{1}" viewBox="0 0 {0} {1}">)svg", kWidth, kHeight);
    for (int group = 0; group < kGroups; ++group) {
        svg += std::format(R"svg(<g id="g{}" transform="translate({} 0)">)svg", group, group * 8);
        for (int index = 0; index < kPathsPerGroup; ++index) {
            const float cx = 80.0f + 150.0f * static_cast<float>(index % 10) + 7.0f * static_cast<float>(group);
            const float cy = 80.0f + 80.0f * static_cast<float>(group) + 30.0f * static_cast<float>(index / 10);
            svg += std::format(R"svg(<path id="p{}-{}" d="{}" style="fill:#{:06x};fill-opacity:0.8;stroke:#202020;stroke-width:2"/>)svg", group, index, blob(cx, cy, 34.0f, static_cast<float>(index)), 0x3060a0 + 0x101010 * (index % 8));
        }
        svg += "</g>";
    }
    return svg + "</svg>";
}

[[nodiscard]] bool samePixels(const lunasvg::Bitmap& a, const lunasvg::Bitmap& b) { return a.width() == b.width() && a.height() == b.height() && std::memcmp(a.data(), b.data(), static_cast<std::size_t>(a.stride() * a.height())) == 0; }

[[nodiscard]] lunasvg::Bitmap rendered(const lunasvg::Document& document) {
    lunasvg::Bitmap bitmap(kWidth, kHeight);
    bitmap.clear(0x00000000);
    document.render(bitmap);
    return bitmap;
}

} // namespace

inline const boost::ut::suite<"lunasvg probe: a changed attribute changes the pixels"> probe = [] {
    using namespace boost::ut;
    const std::string source = drawing();

    for (const auto& [name, value] : {std::pair{"d", blob(300.0f, 300.0f, 60.0f, 2.0f)}, std::pair{"transform", std::string{"rotate(30 100 100)"}}, std::pair{"opacity", std::string{"0.2"}}, std::pair{"fill", std::string{"#ff0000"}}}) {
        test(std::format("setAttribute(\"{}\") on a loaded document is drawn by the next render", name)) = [&source, name, value] {
            auto                  document = lunasvg::Document::loadFromData(source);
            const lunasvg::Bitmap before   = rendered(*document);
            document->getElementById("p3-4").setAttribute(name, value);
            expect(!samePixels(before, rendered(*document))) << "no updateLayout() called: rendering lays out what changed";
        };
    }

    "setAttribute(\"fill\") wins over the element's inline style, as an Inkscape drawing writes colours"_test = [&source] {
        auto document = lunasvg::Document::loadFromData(source);
        document->getElementById("p0-0").setAttribute("fill", "#ff0000");
        const lunasvg::Bitmap bitmap = rendered(*document);
        const std::uint8_t*   pixel  = bitmap.data() + 52 * bitmap.stride() + 80 * 4; // premultiplied BGRA, inside the blob and above its lower neighbour
        expect(pixel[2] > 150U && pixel[1] < 60U) << std::format("bgra {} {} {} {}", pixel[0], pixel[1], pixel[2], pixel[3]);
    };

    "a group drawn at 2.4 times the size lands at 2.4 times its place"_test = [&source] {
        auto            document = lunasvg::Document::loadFromData(source);
        lunasvg::Bitmap layer(3840, 2160);
        layer.clear(0x00000000);
        lunasvg::Element group = document->getElementById("g3");
        group.render(layer, lunasvg::Matrix::scaled(2.4f, 2.4f) * group.parentElement().getGlobalMatrix());
        const auto alphaAt = [&layer](float x, float y) { return layer.data()[static_cast<int>(y * 2.4f) * layer.stride() + static_cast<int>(x * 2.4f) * 4 + 3]; };
        expect(alphaAt(80.0f + 21.0f + 24.0f, 80.0f + 240.0f) > 0U) << "inside group 3, scaled";
        expect(eq(alphaAt(80.0f + 24.0f, 80.0f), 0U));
    };

    "a group drawn alone into its own bitmap holds only that group"_test = [&source] {
        auto            document = lunasvg::Document::loadFromData(source);
        lunasvg::Bitmap layer(kWidth, kHeight);
        layer.clear(0x00000000);
        document->getElementById("g3").render(layer, document->getElementById("g3").parentElement().getGlobalMatrix());
        const auto alphaAt = [&layer](int x, int y) { return layer.data()[y * layer.stride() + x * 4 + 3]; };
        expect(alphaAt(80 + 21 + 24, 80 + 240) > 0U) << "inside group 3";
        expect(eq(alphaAt(80 + 24, 80), 0U)) << "group 0 is not in it";
    };
};

inline const boost::ut::suite<"lunasvg probe: cost per frame, 1600 x 900, 200 paths"> costs = [] {
    const std::string source = drawing();

    {
        auto document = lunasvg::Document::loadFromData(source);
        for (int warmUp = 0; warmUp < 5; ++warmUp) { // the first renders pay the allocator and the caches
            (void)rendered(*document);
        }
        lunasvg::Bitmap bitmap(kWidth, kHeight);
        ::benchmark::benchmark<20>("full render, nothing changed") = [&] {
            bitmap.clear(0x00000000);
            document->render(bitmap);
        };
    }
    // the harness keeps a benchmark's name as a view, so each name is a literal
    for (const auto& [attribute, title] : {std::pair{"d", "setAttribute(d) + layout + full render"}, std::pair{"transform", "setAttribute(transform) + layout + full render"}, std::pair{"opacity", "setAttribute(opacity) + layout + full render"}, std::pair{"fill", "setAttribute(fill) + layout + full render"}}) {
        auto document = lunasvg::Document::loadFromData(source);
        (void)rendered(*document);
        lunasvg::Bitmap        bitmap(kWidth, kHeight);
        lunasvg::Element       target     = document->getElementById(std::string{attribute} == "transform" ? "g3" : "p3-4");
        int                    frame      = 0;
        const std::string_view name       = attribute;
        ::benchmark::benchmark<20>{title} = [&] {
            const float t = static_cast<float>(++frame) * 0.05f;
            if (name == "d") {
                target.setAttribute("d", blob(300.0f + t, 300.0f, 60.0f, t));
            } else if (name == "transform") {
                target.setAttribute("transform", std::format("translate({:.3f} 0) rotate({:.3f} 400 300)", 24.0f + t, t));
            } else if (name == "opacity") {
                target.setAttribute("opacity", std::format("{:.3f}", 0.5f + 0.4f * std::sin(t)));
            } else {
                target.setAttribute("fill", std::format("#{:02x}3060", frame % 256));
            }
            bitmap.clear(0x00000000);
            document->render(bitmap);
        };
    }
    {
        auto document = lunasvg::Document::loadFromData(source);
        (void)rendered(*document);
        lunasvg::Element target                                                = document->getElementById("p3-4");
        int              frame                                                 = 0;
        ::benchmark::benchmark<20>("setAttribute(d) + layout only, no render") = [&] {
            target.setAttribute("d", blob(300.0f + static_cast<float>(++frame) * 0.05f, 300.0f, 60.0f, 0.0f));
            document->updateLayout();
        };
    }
    {
        auto document = lunasvg::Document::loadFromData(source);
        (void)rendered(*document);
        lunasvg::Bitmap       layer(kWidth, kHeight);
        lunasvg::Element      group                                                                                 = document->getElementById("g3");
        lunasvg::Element      target                                                                                = document->getElementById("p3-4");
        const lunasvg::Matrix parent                                                                                = group.parentElement().getGlobalMatrix();
        int                   frame                                                                                 = 0;
        ::benchmark::benchmark<20>("setAttribute(d) + layout + render one group (20 paths) into a full-size layer") = [&] {
            target.setAttribute("d", blob(300.0f + static_cast<float>(++frame) * 0.05f, 300.0f, 60.0f, 0.0f));
            layer.clear(0x00000000);
            group.render(layer, parent);
        };
    }
    {
        auto document = lunasvg::Document::loadFromData(source);
        (void)rendered(*document);
        lunasvg::Element      group  = document->getElementById("g3");
        lunasvg::Element      target = document->getElementById("p3-4");
        const lunasvg::Box    box    = group.getGlobalBoundingBox();
        lunasvg::Bitmap       layer(static_cast<int>(std::ceil(box.w)) + 8, static_cast<int>(std::ceil(box.h)) + 8);
        const lunasvg::Matrix parent                                                                          = lunasvg::Matrix::translated(4.0f - box.x, 4.0f - box.y) * group.parentElement().getGlobalMatrix();
        int                   frame                                                                           = 0;
        ::benchmark::benchmark<20>("setAttribute(d) + layout + render one group into a layer of its own box") = [&] {
            target.setAttribute("d", blob(300.0f + static_cast<float>(++frame) * 0.05f, 300.0f, 60.0f, 0.0f));
            layer.clear(0x00000000);
            group.render(layer, parent);
        };
    }
    {
        // a 4K view rasterises the same drawing 2.4 times wider, as the viewer rasterises at the width it draws at
        constexpr float       kScale   = 2.4f;
        auto                  document = lunasvg::Document::loadFromData(source);
        lunasvg::Bitmap       bitmap(static_cast<int>(kWidth * kScale), static_cast<int>(kHeight * kScale));
        lunasvg::Element      group  = document->getElementById("g3");
        lunasvg::Element      target = document->getElementById("p3-4");
        const lunasvg::Matrix scaled = lunasvg::Matrix::scaled(kScale, kScale);
        document->render(bitmap, scaled);
        int frame                                                                         = 0;
        ::benchmark::benchmark<20>("3840 x 2160: setAttribute(d) + layout + full render") = [&] {
            target.setAttribute("d", blob(300.0f + static_cast<float>(++frame) * 0.05f, 300.0f, 60.0f, 0.0f));
            bitmap.clear(0x00000000);
            document->render(bitmap, scaled);
        };
        ::benchmark::benchmark<20>("3840 x 2160: setAttribute(d) + layout + render one group") = [&] {
            target.setAttribute("d", blob(300.0f + static_cast<float>(++frame) * 0.05f, 300.0f, 60.0f, 0.0f));
            bitmap.clear(0x00000000);
            group.render(bitmap, scaled * group.parentElement().getGlobalMatrix());
        };
        lunasvg::Element single                                                               = document->getElementById("p5-5");
        ::benchmark::benchmark<20>("3840 x 2160: setAttribute(d) + layout + render one path") = [&] {
            single.setAttribute("d", blob(800.0f + static_cast<float>(++frame) * 0.05f, 480.0f, 34.0f, 0.0f));
            bitmap.clear(0x00000000);
            single.render(bitmap, scaled * single.parentElement().getGlobalMatrix());
        };
        std::vector<std::uint8_t> frameCopy(static_cast<std::size_t>(bitmap.stride() * bitmap.height())); // a Bitmap's copy shares its pixels
        ::benchmark::benchmark<20>("3840 x 2160: copy a cached static layer's pixels into the frame") = [&] { std::memcpy(frameCopy.data(), bitmap.data(), frameCopy.size()); };
    }
    {
        int frame                                                                   = 0;
        ::benchmark::benchmark<20>("rewrite the text + loadFromData + full render") = [&] {
            std::string text = source;
            const auto  at   = text.find("id=\"p3-4\" d=\"") + 13UZ;
            const auto  end  = text.find('"', at);
            text.replace(at, end - at, blob(300.0f + static_cast<float>(++frame) * 0.05f, 300.0f, 60.0f, 0.0f));
            auto            document = lunasvg::Document::loadFromData(text);
            lunasvg::Bitmap bitmap(kWidth, kHeight);
            bitmap.clear(0x00000000);
            document->render(bitmap);
        };
    }
};

using Lines = std::vector<std::pair<std::string, std::string>>;

/// what a frame costs while a drawing's loops run, at 1600 x 900 and 3840 x 2160: the loops applied, then each moving
/// picture rasterised in its box (or, `elementByElement`, each moving element in a box of its own) and turned into the
/// viewer's RGBA (the upload is extra); returns the number of moving pictures
std::size_t frameCost(std::string_view drawing, const Lines& lines, std::string_view name, bool elementByElement = false) {
    using namespace gr::present;
    std::size_t movingPictures = 0UZ;
    for (const auto& [width, height] : {std::pair{1600U, 900U}, std::pair{3840U, 2160U}}) {
        auto timeline = timelineOf(drawing, {}, planOf(lines));
        boost::ut::expect(boost::ut::fatal(timeline.has_value()));
        const SvgStack stack                                                                                                                                                                   = stackOf(timeline->layers);
        movingPictures                                                                                                                                                                         = stack.moving.size();
        const std::vector<std::vector<lunasvg::Element>> pictures                                                                                                                              = elementByElement ? stack.moving | std::views::join | std::views::transform([](const lunasvg::Element& element) { return std::vector<lunasvg::Element>{element}; }) | std::ranges::to<std::vector>() : stack.moving;
        float                                            seconds                                                                                                                               = 1.0f;
        ::benchmark::benchmark<20>{std::format("{}, {} x {}: loops applied + each moving picture rasterised {}", name, width, height, elementByElement ? "element by element" : "in its box")} = [&] {
            seconds += 1.0f / 60.0f;
            std::ignore                 = applyTimeline(*timeline, 4.0f, std::vector<StepEntry>{StepEntry{.seconds = seconds, .played = true}});
            const lunasvg::Matrix outer = outerFor(*timeline->document, width, height);
            for (const std::vector<lunasvg::Element>& part : pictures) {
                const PixelBox  box = pixelBoxOf(part, outer, width, height);
                lunasvg::Bitmap bitmap(static_cast<int>(box.width), static_cast<int>(box.height));
                bitmap.clear(0x00000000);
                renderInto(bitmap, part, lunasvg::Matrix::translated(-static_cast<float>(box.x), -static_cast<float>(box.y)) * outer);
                const RasterImage pixels = rgbaOf(bitmap);
                boost::ut::expect(pixels.width == box.width);
            }
        };
    }
    return movingPictures;
}

/// E3 of the shipped deck, the car; E4, the generators, also element by element
inline const boost::ut::suite<"E3 and E4: cost per frame while their loops run"> frames = [] {
    const Lines car{{"tween car", "move 900 0 -> 0 0 dur=3 ease=out(3)"}, {"loop wheels", "rotate -360 0.9 on=wheel-*"}, {"loop body", "rock 1.2 0.7 on=car-body"}, {"loop trees-far", "scroll -1600 16"}, {"loop trees-near", "scroll -1600 6"}};
    boost::ut::expect(frameCost(kCarDrawing, car, "E3") == 2UZ) << "the trees and their copies in one picture, the car in another";
    const Lines generators{{"loop wave", "wave 180 140 24"}, {"loop ring-*", "rings 70 50"}, {"loop marker-*", "twinkle 0.85 1.6 0.33"}};
    std::ignore = frameCost(kWaveDrawing, generators, "E4");
    std::ignore = frameCost(kWaveDrawing, generators, "E4", true);
};

int main() { /* not needed by the UT framework */ }
