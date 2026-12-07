#include <gr4-present/Manifest.hpp>
#include <gr4-present/Number.hpp>
#include <gr4-present/Slice.hpp>

#include <gnuradio-4.0/Logger.hpp>
#include <gnuradio-4.0/YamlPmt.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <system_error>
#include <utility>

namespace gr::present {

namespace {

// YAML reads an unquoted `0.1` as a double and renders `0.10` back as `0.1`, so a version must be quoted
[[nodiscard]] std::string scalarToString(const gr::Value& value) {
    if (const auto text = value.get_if<std::string_view>()) {
        return std::string{*text};
    }
    if (const auto* number = value.get_if<double>()) {
        return std::format("{}", *number);
    }
    if (const auto* integer = value.get_if<std::int64_t>()) {
        return std::format("{}", *integer);
    }
    if (const auto* flag = value.get_if<bool>()) {
        return *flag ? "true" : "false";
    }
    return {};
}

[[nodiscard]] std::string stringField(const gr::property_map& map, std::string_view key) {
    const auto it = map.find(key);
    return it == map.cend() ? std::string{} : scalarToString(gr::Value{(*it).second});
}

/// seconds throughout, the unit an author thinks in
[[nodiscard]] float secondsField(const gr::property_map& map, std::string_view key, float fallback) { return parseSeconds(stringField(map, key)).value_or(fallback); }

[[nodiscard]] gr::property_map mapField(const gr::property_map& map, std::string_view key) {
    const auto it = map.find(key);
    if (it == map.cend()) {
        return {};
    }
    const gr::Value entry = (*it).second;
    if (const auto nested = entry.get_if<gr::property_map>()) {
        return nested->owned(map.resource());
    }
    return {};
}

/// a value that is no colour is reported and ignored
[[nodiscard]] std::optional<Rgb> colourField(const gr::property_map& map, std::string_view key) {
    const std::string text = stringField(map, key);
    if (text.empty()) {
        return std::nullopt;
    }
    if (const auto colour = parseHexColour(text)) {
        return colour;
    }
    gr::log::warning("colours: {}: '{}' is no colour (#rrggbb); the viewer's own is used", key, text);
    return std::nullopt;
}

/// `text: "#000000"` inks both schemes, `text: { light: ..., dark: ... }` each its own
[[nodiscard]] std::pair<std::optional<Rgb>, std::optional<Rgb>> textColoursField(const gr::property_map& colours) {
    if (const gr::property_map perScheme = mapField(colours, "text"); !perScheme.empty()) {
        return {colourField(perScheme, "light"), colourField(perScheme, "dark")};
    }
    const std::optional<Rgb> both = colourField(colours, "text");
    return {both, both};
}

/// a value that names no position is reported and ignored
[[nodiscard]] ChartLegend legendField(const gr::property_map& map, std::string_view key, ChartLegend fallback) {
    const std::string text = stringField(map, key);
    if (text.empty()) {
        return fallback;
    }
    if (const auto legend = parseChartLegend(text)) {
        return *legend;
    }
    gr::log::warning("{}: '{}' is no legend position (bottom, top, left, right or none); {} is used", key, text, kChartLegendNames[static_cast<std::size_t>(fallback)].second);
    return fallback;
}

/// a value that is no size is reported and ignored
[[nodiscard]] float pointsField(const gr::property_map& map, std::string_view key, float fallback) {
    const std::string text = stringField(map, key);
    if (text.empty()) {
        return fallback;
    }
    if (const auto size = parseTypeSize(text)) {
        return size->pointsWithin(fallback);
    }
    gr::log::warning("sizes: {}: '{}' is no size (14pt, 14, 80% or 1.2em); {} pt is used", key, text, fallback);
    return fallback;
}

/// `export: { dpi: 150 }`; absent, or not a number of pixels per inch, keeps every picture's pixels
[[nodiscard]] float dpiField(const gr::property_map& map) {
    const std::string text = stringField(map, "dpi");
    if (text.empty()) {
        return 0.0f;
    }
    if (const auto dpi = parseNumber<float>(text); dpi.has_value() && std::isfinite(*dpi) && *dpi >= 0.0f) {
        return *dpi;
    }
    gr::log::warning("export: dpi: '{}' is not a number of pixels per inch; every picture keeps its pixels", text);
    return 0.0f;
}

[[nodiscard]] TypeScale sizesField(const gr::property_map& sizes) {
    constexpr TypeScale kDefault{};
    return TypeScale{.title = pointsField(sizes, "title", kDefault.title), .subtitle = pointsField(sizes, "subtitle", kDefault.subtitle), .body = pointsField(sizes, "body", kDefault.body), .floor = pointsField(sizes, "floor", kDefault.floor), .caption = pointsField(sizes, "caption", kDefault.caption)};
}

/// each entry of `fonts:`, a file or a map of `regular`, `bold`, `italic` and `bolditalic`, in the order written
[[nodiscard]] std::vector<std::pair<std::string, FontFamily>> fontsField(const gr::property_map& fonts) {
    std::vector<std::pair<std::string, FontFamily>> families;
    for (const auto& entry : fonts) {
        const std::string      name{entry.first};
        const gr::property_map files = mapField(fonts, name);
        if (files.empty()) {
            families.emplace_back(name, FontFamily{.regular = stringField(fonts, name), .bold = {}, .italic = {}, .boldItalic = {}});
        } else {
            families.emplace_back(name, FontFamily{.regular = stringField(files, "regular"), .bold = stringField(files, "bold"), .italic = stringField(files, "italic"), .boldItalic = stringField(files, "bolditalic")});
        }
    }
    return families;
}

/// each entry of `masters:`, a name and its file, in the order written
[[nodiscard]] std::vector<std::pair<std::string, std::string>> mastersField(const gr::property_map& masters) {
    std::vector<std::pair<std::string, std::string>> named;
    for (const auto& entry : masters) {
        const std::string name{entry.first};
        if (const std::string file = stringField(masters, name); file.empty()) {
            gr::log::warning("masters: {}: names no file; it is ignored", name);
        } else {
            named.emplace_back(name, file);
        }
    }
    return named;
}

} // namespace

std::string ManifestError::message() const {
    switch (kind) {
    case Kind::invalidYaml: return std::format("presentation manifest is not valid YAML: {}", detail);
    case Kind::missingFormat: return "presentation manifest has no 'format' field";
    case Kind::unsupportedFormat: return std::format("unsupported manifest format '{}' (viewer supports '{}')", detail, kSupportedManifestFormat);
    case Kind::missingEntry: return "presentation manifest has no 'entry' field";
    case Kind::viewerTooOld: return std::format("presentation needs viewer {} or newer, this is {}", detail, viewerVersion());
    }
    return "unknown manifest error";
}

std::string_view viewerVersion() noexcept { return GR4_PRESENT_VERSION; }

bool versionAtLeast(std::string_view available, std::string_view required) noexcept {
    const auto component = [](std::string_view& text) {
        const auto dot   = text.find('.');
        const auto head  = slice(text, 0UZ, dot);
        const int  value = parseNumber<int>(head).value_or(0);
        text             = dot == std::string_view::npos ? std::string_view{} : slice(text, dot + 1UZ);
        return value;
    };
    // compared component by component, so 0.10 is newer than 0.9 rather than sorting before it as text would
    while (!available.empty() || !required.empty()) {
        const int have = component(available);
        const int want = component(required);
        if (have != want) {
            return have > want;
        }
    }
    return true;
}

std::optional<Rgb> parseHexColour(std::string_view text) noexcept {
    if (text.starts_with('#')) {
        text.remove_prefix(1UZ);
    }
    if (text.size() != 6UZ) {
        return std::nullopt;
    }
    std::array<std::uint8_t, 3UZ> channels{};
    for (std::size_t channel = 0UZ; channel < channels.size(); ++channel) {
        const char* const first = text.data() + 2UZ * channel;
        const char* const last  = first + 2UZ;
        unsigned          value = 0U;
        const auto [end, error] = std::from_chars(first, last, value, 16);
        if (error != std::errc{} || end != last) {
            return std::nullopt;
        }
        channels[channel] = static_cast<std::uint8_t>(value);
    }
    return Rgb{.red = channels[0], .green = channels[1], .blue = channels[2]};
}

namespace {
/// `steps: { in: fade, dur: 0.3s, from: below }`, the words a `:::step` takes
[[nodiscard]] Reveal stepsField(const gr::property_map& steps) {
    const std::optional<float> seconds = parseSeconds(stringField(steps, "dur"));
    return Reveal{.kind = stringField(steps, "in"), .seconds = seconds && *seconds > 0.0f ? seconds : std::nullopt, .from = stringField(steps, "from")};
}
} // namespace

std::expected<Manifest, ManifestError> parseManifest(std::string_view yaml) {
    const auto parsed = gr::pmt::yaml::deserialize(yaml);
    if (!parsed) {
        return std::unexpected(ManifestError{.kind = ManifestError::Kind::invalidYaml, .detail = std::format("line {}, column {}: {}", parsed.error().line, parsed.error().column, parsed.error().message)});
    }

    const auto [textColourLight, textColourDark] = textColoursField(mapField(*parsed, "colours"));
    Manifest manifest{
        .format               = stringField(*parsed, "format"),
        .title                = stringField(*parsed, "title"),
        .entry                = stringField(*parsed, "entry"),
        .minimumViewerVersion = stringField(mapField(*parsed, "viewer"), "minimumVersion"),
        .transitionSeconds    = secondsField(mapField(*parsed, "transition"), "duration", kDefaultTransitionSeconds),
        .advanceSeconds       = secondsField(mapField(*parsed, "transition"), "advance", 0.0f),
        .liveWaitSeconds      = secondsField(mapField(*parsed, "export"), "live_wait", 3.0f),
        .exportDpi            = dpiField(mapField(*parsed, "export")),
        .liveLegend           = legendField(mapField(*parsed, "live"), "legend", ChartLegend::bottom),
        .fonts                = fontsField(mapField(*parsed, "fonts")),
        .sizes                = sizesField(mapField(*parsed, "sizes")),
        .steps                = stepsField(mapField(*parsed, "steps")),
        .textColourLight      = textColourLight,
        .textColourDark       = textColourDark,
        .masters              = mastersField(mapField(*parsed, "masters")),
        .background           = stringField(*parsed, "background"),
        .pointer              = stringField(*parsed, "pointer"),
        .figureNumbers        = !std::ranges::contains(std::array<std::string_view, 2UZ>{"false", "off"}, stringField(*parsed, "figure-numbers")),
        .breakEffect          = stringField(mapField(*parsed, "break"), "effect"),
        .breakMinutes         = parseNumber<float>(stringField(mapField(*parsed, "break"), "minutes")).value_or(10.0f),
    };

    if (manifest.format.empty()) {
        return std::unexpected(ManifestError{.kind = ManifestError::Kind::missingFormat, .detail = {}});
    }
    if (manifest.format != kSupportedManifestFormat) {
        return std::unexpected(ManifestError{.kind = ManifestError::Kind::unsupportedFormat, .detail = manifest.format});
    }
    if (!manifest.minimumViewerVersion.empty() && !versionAtLeast(viewerVersion(), manifest.minimumViewerVersion)) {
        return std::unexpected(ManifestError{.kind = ManifestError::Kind::viewerTooOld, .detail = manifest.minimumViewerVersion});
    }
    if (manifest.entry.empty()) {
        return std::unexpected(ManifestError{.kind = ManifestError::Kind::missingEntry, .detail = {}});
    }
    return manifest;
}

} // namespace gr::present
