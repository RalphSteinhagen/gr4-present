# the target keeps its own name in every configuration: OpenDigitizer's src/ui also defines an executable called
# `index`, and CMake target names are global. Only the output file is called index, which is what Emscripten needs.
set(target_name "gr4-present")
if(EMSCRIPTEN)
  set(CMAKE_EXECUTABLE_SUFFIX ".html")
  set(EXECUTABLE_OUTPUT_PATH ${CMAKE_BINARY_DIR}/viewer-web)
endif()

include(${CMAKE_SOURCE_DIR}/cmake/EmbedBinary.cmake)
# the launch screen must draw before any resource loading works, so its pixels and glyphs live in the binary
gr4_present_embed_binaries(
  ${CMAKE_CURRENT_BINARY_DIR}/generated/EmbeddedLogos.hpp
  kLogoLightPng=${CMAKE_SOURCE_DIR}/assets/GSI_FAIR_Logo_light.png
  kLogoDarkPng=${CMAKE_SOURCE_DIR}/assets/GSI_FAIR_Logo_dark.png
  kFontAwesomeSolidOtf=${CMAKE_SOURCE_DIR}/assets/fonts/fa-solid-900.subset.otf)

# the built-in faces, gzipped once by hand (assets/fonts/README.md) and inflated at start
gr4_present_embed_binaries(
  ${CMAKE_CURRENT_BINARY_DIR}/generated/EmbeddedFonts.hpp
  kLiberationSansRegularTtfGz=${CMAKE_SOURCE_DIR}/assets/liberation/LiberationSans-Regular.ttf.gz
  kLiberationSansBoldTtfGz=${CMAKE_SOURCE_DIR}/assets/liberation/LiberationSans-Bold.ttf.gz
  kLiberationSansItalicTtfGz=${CMAKE_SOURCE_DIR}/assets/liberation/LiberationSans-Italic.ttf.gz
  kLiberationSansBoldItalicTtfGz=${CMAKE_SOURCE_DIR}/assets/liberation/LiberationSans-BoldItalic.ttf.gz
  kLiberationMonoRegularTtfGz=${CMAKE_SOURCE_DIR}/assets/liberation/LiberationMono-Regular.ttf.gz)

# the maths metrics and glyph outlines, so a formula needs no file at run time in either backend
gr4_present_embed_binaries(${CMAKE_CURRENT_BINARY_DIR}/generated/EmbeddedMathFont.hpp
                           kFiraMathClm2=${CMAKE_SOURCE_DIR}/assets/firamath/FiraMath-Regular.clm2)

# the effects every deck can name without shipping them, kept as the effect files a deck would hold
gr4_present_embed_binaries(
  ${CMAKE_CURRENT_BINARY_DIR}/generated/EmbeddedEffects.hpp
  kEffectCrtGlsl=${CMAKE_SOURCE_DIR}/assets/effects/crt.glsl
  kEffectCubeGlsl=${CMAKE_SOURCE_DIR}/assets/effects/cube.glsl
  kEffectCurlGlsl=${CMAKE_SOURCE_DIR}/assets/effects/curl.glsl
  kEffectDisintegrateGlsl=${CMAKE_SOURCE_DIR}/assets/effects/disintegrate.glsl
  kEffectFlipGlsl=${CMAKE_SOURCE_DIR}/assets/effects/flip.glsl
  kEffectGlitchGlsl=${CMAKE_SOURCE_DIR}/assets/effects/glitch.glsl
  kEffectLaserGlsl=${CMAKE_SOURCE_DIR}/assets/effects/laser.glsl
  kEffectRippleGlsl=${CMAKE_SOURCE_DIR}/assets/effects/ripple.glsl
  kEffectSineGlsl=${CMAKE_SOURCE_DIR}/assets/effects/sine.glsl)

# the version, commit and build time the diagnostics panel shows, so a cached viewer can be told from a new one;
# written at configure time too, so a tool that configures without building (the quality bots) can read the panel
set(_stamp_command
    ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -DVERSION=${PROJECT_VERSION}
    -DTARGET=${CMAKE_CURRENT_BINARY_DIR}/generated/BuildStamp.hpp -P ${CMAKE_SOURCE_DIR}/cmake/StampBuild.cmake)
execute_process(COMMAND ${_stamp_command})
add_custom_target(gr4-present-build-stamp COMMAND ${_stamp_command}
                  BYPRODUCTS ${CMAKE_CURRENT_BINARY_DIR}/generated/BuildStamp.hpp)

set(GR4_PRESENT_APP_SOURCES
    BuiltinFace.cpp
    BuiltinFace.hpp
    DiagnosticsPanel.cpp
    DiagnosticsPanel.hpp
    Animation.cpp
    Animation.hpp
    Canvas.cpp
    Canvas.hpp
    DocumentView.cpp
    DocumentView.hpp
    EffectLibrary.cpp
    EffectLibrary.hpp
    EffectRenderer.cpp
    EffectRenderer.hpp
    FigureCache.cpp
    FigureCache.hpp
    FallbackScene.cpp
    FallbackScene.hpp
    Fonts.cpp
    Fonts.hpp
    FormulaCache.cpp
    FormulaCache.hpp
    Grid.cpp
    Grid.hpp
    Layout.cpp
    Layout.hpp
    MathRender.cpp
    MathRender.hpp
    NotesOverlay.cpp
    NotesOverlay.hpp
    QrCodeCache.cpp
    RasterCamera.cpp
    RasterCamera.hpp
    QrCode.cpp
    QrCode.hpp
    PlotView.cpp
    PresenterBundle.cpp
    PlotView.hpp
    Texture.cpp
    Texture.hpp
    VideoStream.cpp
    VideoStream.hpp
    VideoCache.cpp
    VideoCache.hpp
    ScopedWindow.hpp
    Morph.cpp
    Morph.hpp
    StbImage.cpp
    SvgAnimation.cpp
    SvgAnimation.hpp
    SvgImage.cpp
    SvgImage.hpp
    SwipeNavigation.cpp
    SwipeNavigation.hpp
    TextRuns.cpp
    TextRuns.hpp
    SideMenu.cpp
    ShaderTransition.cpp
    ShaderTransition.hpp
    SideMenu.hpp
    Theme.cpp
    Transition.cpp
    Transition.hpp
    Theme.hpp
    WindowModeControl.cpp
    WindowModeControl.hpp
    ZoomPan.cpp
    ZoomPan.hpp)
# test/app compiles them again, against the instrumented ImGui
set(GR4_PRESENT_APP_SOURCES ${GR4_PRESENT_APP_SOURCES} PARENT_SCOPE)

add_library(qrcodegen STATIC ${CMAKE_SOURCE_DIR}/third_party/qrcodegen/qrcodegen.cpp)
target_include_directories(qrcodegen SYSTEM PUBLIC ${CMAKE_SOURCE_DIR}/third_party/qrcodegen)
target_compile_options(qrcodegen PRIVATE -w) # vendored upstream, not ours to make warning-clean

# LiveGraph is on the application rather than in GR4_PRESENT_APP_SOURCES on purpose: the test binaries compile that list
# and link the instrumented ImGui, and this translation unit reaches ImGui through ImPlot. Two of them in one binary is
# an ABI clash, not a link error, so it would fail at run time and in a way nobody would trace back here.
add_executable(
  ${target_name}
  main.cpp
  Viewer.hpp
  ViewerBrowser.cpp
  ViewerDeckFiles.cpp
  ViewerEffects.cpp
  ViewerStage.cpp
  ViewerExport.cpp
  ViewerInput.cpp
  ViewerLive.cpp
  ViewerLoading.cpp
  ViewerPresenter.cpp
  ViewerSlides.cpp
  LiveGraph.cpp
  LiveGraph.hpp
  ${GR4_PRESENT_APP_SOURCES})

target_include_directories(${target_name} PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
# OpenDigitizer's launch screen, header-only and fetched in every flavour: the page's od-splash.js, fed from here
if(NOT opendigitizer_SOURCE_DIR)
  message(
    FATAL_ERROR "opendigitizer_SOURCE_DIR is not set: the launch screen and the WASM size stamp come from OpenDigitizer"
  )
endif()
target_include_directories(${target_name} SYSTEM PRIVATE ${opendigitizer_SOURCE_DIR}/src/ui/common)
add_dependencies(${target_name} gr4-present-build-stamp)
target_link_libraries(
  ${target_name}
  PRIVATE gr4-present-core
          gr4-present-options
          gr4-present-recording
          lunasvg
          microtex
          plutovg::plutovg
          qrcodegen
          webpdecoder
          webpdemux
          vpxdec
          webmparser
          vorbisdec
          stb)

# Touch comes from OpenDigitizer's TouchHandler rather than a second implementation of finger tracking. `ui-common` is
# the layer that carries it and nothing of the dashboard: ImGui, ImPlot, SDL3 and the RAII wrapper, which is all the
# header needs. ImGui and the RAII wrapper arrive through this layer rather than being named again here: ImGui is an
# object library, and naming it twice puts every object on the link line twice and fails with several hundred multiple
# definitions. Without OpenDigitizer the same two are taken directly.
if(GR4_PRESENT_HAS_EXPORT)
  target_compile_definitions(${target_name} PRIVATE GR4_PRESENT_HAS_EXPORT)
  target_link_libraries(${target_name} PRIVATE gr4-present-export)
endif()
if(GR4_PRESENT_WITH_OPENDIGITIZER)
  # every GR4 block library, so a deck's workflow may name any block (prepareLiveGraphs initialises each); onnx needs
  # onnxruntime and is left out
  add_library(gr4-present-block-libraries INTERFACE)
  foreach(
    _library
    Analog
    Audio
    Basic
    Beamforming
    Digital
    Electrical
    FileIo
    Filter
    Fourier
    Http
    Localisation
    Math
    Measurement
    Testing
    Trigger)
    target_link_libraries(gr4-present-block-libraries INTERFACE gnuradio4::Gr${_library}BlocksShared)
  endforeach()
  target_compile_definitions(${target_name} PRIVATE GR4_PRESENT_HAS_OPENDIGITIZER)
  # `charts` rather than `ui-common`: it is the layer that carries OpenDigitizer's own blocks, `ImPlotSink` among them,
  # and it brings `ui-common`, whose TouchHandler the charts answer touch with
  target_link_libraries(
    ${target_name}
    PRIVATE opendigitizer::flowgraph-editor
            opendigitizer::dashboard
            opendigitizer::charts
            gnuradio4::gnuradio-core
            gnuradio4::gr-audio
            gnuradio4::gr-fileio
            gnuradio4::gr-trigger
            gnuradio4::gr-localisation
            gnuradio4::gr-filter
            gr4-present-block-libraries)
  # GR4's sdr blocks, header-only and without a gnuradio4:: alias: the RTL-SDR dongle of OpenDigitizer's FM radio, read
  # natively through usbfs and in a browser through WebUSB
  if(TARGET gr-sdr)
    target_link_libraries(${target_name} PRIVATE gr-sdr)
    target_compile_definitions(${target_name} PRIVATE GR4_PRESENT_HAS_RTLSDR)
  endif()
else()
  target_link_libraries(${target_name} PRIVATE imgui raii_wrapper)
endif()

if(EMSCRIPTEN)
  target_compile_options(${target_name} PRIVATE "SHELL:-s USE_SDL=3" -pthread)
  target_link_options(
    ${target_name}
    PRIVATE
    "SHELL:-s USE_SDL=3"
    "SHELL:-s WASM=1"
    "SHELL:-s FULL_ES3=1"
    "SHELL:-s MAX_WEBGL_VERSION=2"
    "SHELL:-s MIN_WEBGL_VERSION=2"
    "SHELL:-s ALLOW_MEMORY_GROWTH=1"
    "SHELL:-s NO_EXIT_RUNTIME=1"
    "SHELL:-s MINIFY_HTML=0"
    "-sFETCH=1" # gr::algorithm::fileio reads http(s) through emscripten_fetch
    # shell.html copies the deck beside a page opened as a file into the in-memory file system before main(); the RTL-SDR's
    # WebUSB bulk read writes into the module's memory from JavaScript (GR4's RTL2832Device), as OpenDigitizer exports it
    "SHELL:-s EXPORTED_RUNTIME_METHODS=FS,addRunDependency,removeRunDependency,wasmMemory"
    # MicroTeX throws on a formula it cannot parse and the viewer catches it. Emscripten needs -fexceptions on the link
    # as well as the compile, or the catch is not generated and the throw takes the whole thread with it.
    -fexceptions
    "SHELL:-s PTHREAD_POOL_SIZE=${GR_MAX_WASM_THREAD_COUNT}"
    -pthread
    --shell-file
    ${CMAKE_CURRENT_SOURCE_DIR}/shell.html)
  if(GR4_PRESENT_WITH_OPENDIGITIZER)
    # every GR4 block library's static data, about 22 MB, past the default 16 MB a module starts with; the in-app
    # download holds the 178 MB module and its archive at once, past the default 2 GB ceiling with the deck's own data
    target_link_options(${target_name} PRIVATE "SHELL:-s INITIAL_MEMORY=64MB" "SHELL:-s MAXIMUM_MEMORY=4GB")
  endif()
  set_target_properties(${target_name} PROPERTIES LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/shell.html OUTPUT_NAME index)
  # od-splash.js counts the download against the page's od-wasm-bytes, as a compressing host sends no usable length;
  # before the service worker's stamp, which names the build after the page
  add_custom_command(
    TARGET ${target_name} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -DWASM=${EXECUTABLE_OUTPUT_PATH}/index.wasm -DHTML=${EXECUTABLE_OUTPUT_PATH}/index.html -P
            ${opendigitizer_SOURCE_DIR}/src/ui/cmake/StampWasmSize.cmake)
  # gzip takes about 60 % off the WASM; devtools/serve.mjs sends these copies to a browser that accepts gzip
  find_program(GR4_PRESENT_GZIP gzip REQUIRED)
  add_custom_command(
    TARGET ${target_name} POST_BUILD COMMAND ${GR4_PRESENT_GZIP} -9 --no-name --keep --force
                                             ${EXECUTABLE_OUTPUT_PATH}/index.wasm ${EXECUTABLE_OUTPUT_PATH}/index.js
    COMMENT "gzip the viewer for serve.mjs")

  # the worker's cache is named after the build it serves, so it is written after each link
  add_custom_command(
    TARGET ${target_name}
    POST_BUILD
    COMMAND
      ${CMAKE_COMMAND} -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/gr4-serviceworker.js
      -DPAGE=${EXECUTABLE_OUTPUT_PATH}/index.html -DGLUE=${EXECUTABLE_OUTPUT_PATH}/index.js
      -DWASM=${EXECUTABLE_OUTPUT_PATH}/index.wasm -DSPLASH=${EXECUTABLE_OUTPUT_PATH}/od-splash.js
      -DLOGO=${EXECUTABLE_OUTPUT_PATH}/app_logo.svg -DLOGO_DARK=${EXECUTABLE_OUTPUT_PATH}/app_logo_dark.svg
      -DTARGET=${EXECUTABLE_OUTPUT_PATH}/gr4-serviceworker.js -P ${CMAKE_SOURCE_DIR}/cmake/StampServiceWorker.cmake
    COMMENT "stamp the service worker with the build id")
  set_property(
    TARGET ${target_name}
    APPEND
    PROPERTY LINK_DEPENDS
             ${CMAKE_CURRENT_SOURCE_DIR}/gr4-serviceworker.js
             ${opendigitizer_SOURCE_DIR}/src/ui/web/od-splash.js
             ${CMAKE_CURRENT_SOURCE_DIR}/app_logo.svg
             ${CMAKE_CURRENT_SOURCE_DIR}/app_logo_dark.svg)
  configure_file(${CMAKE_CURRENT_SOURCE_DIR}/manifest.webmanifest ${EXECUTABLE_OUTPUT_PATH}/manifest.webmanifest
                 COPYONLY)
  configure_file(${CMAKE_CURRENT_SOURCE_DIR}/icon.png ${EXECUTABLE_OUTPUT_PATH}/icon.png COPYONLY)
  configure_file(${opendigitizer_SOURCE_DIR}/src/ui/web/od-splash.js ${EXECUTABLE_OUTPUT_PATH}/od-splash.js COPYONLY)
  # the logo od-splash.js looks for beside the page, so it asks for nothing the site does not have
  configure_file(${CMAKE_CURRENT_SOURCE_DIR}/app_logo.svg ${EXECUTABLE_OUTPUT_PATH}/app_logo.svg COPYONLY)
  configure_file(${CMAKE_CURRENT_SOURCE_DIR}/app_logo_dark.svg ${EXECUTABLE_OUTPUT_PATH}/app_logo_dark.svg COPYONLY)

  add_custom_target(
    serve-viewer
    COMMAND node ${CMAKE_SOURCE_DIR}/devtools/serve.mjs --directory ${EXECUTABLE_OUTPUT_PATH}
    DEPENDS ${target_name}
    USES_TERMINAL
    COMMENT "serve the WASM viewer on http://localhost:8000 with COOP/COEP set")
else()
  target_link_libraries(${target_name} PRIVATE SDL3::SDL3)
endif()

# staged at the root of what is served, so the source layout does not leak into the addresses people type
if(EMSCRIPTEN)
  set(_presentation_destination ${EXECUTABLE_OUTPUT_PATH})
else()
  set(_presentation_destination $<TARGET_FILE_DIR:${target_name}>)
endif()
# Each package is removed before being copied, because copy_directory only adds and overwrites: a figure deleted from a
# package would otherwise go on being served. A target rather than a POST_BUILD step, because editing a presentation
# does not relink the viewer and the staged copy must follow the source regardless.
file(GLOB _presentation_packages RELATIVE ${CMAKE_SOURCE_DIR}/presentations ${CMAKE_SOURCE_DIR}/presentations/*)
set(_stage_commands)
foreach(_package IN LISTS _presentation_packages)
  if(IS_DIRECTORY ${CMAKE_SOURCE_DIR}/presentations/${_package})
    list(
      APPEND
      _stage_commands
      COMMAND
      ${CMAKE_COMMAND}
      -E
      rm
      -rf
      ${_presentation_destination}/${_package})
  endif()
endforeach()

add_custom_target(
  stage-presentations ALL
  ${_stage_commands}
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/presentations ${_presentation_destination}
  DEPENDS ${target_name}
  COMMENT "stage the presentation packages beside the viewer")

# the release archives' packer (devtools/ci/web-archive.sh); under Emscripten a Node program reading and writing the
# host's files
add_executable(gr4-present-bundle PresenterBundleTool.cpp PresenterBundle.cpp)
target_link_libraries(gr4-present-bundle PRIVATE gr4-present-core gr4-present-options)
set_target_properties(gr4-present-bundle PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)
if(EMSCRIPTEN)
  set_target_properties(gr4-present-bundle PROPERTIES SUFFIX ".js")
  target_link_options(
    gr4-present-bundle
    PRIVATE
    "SHELL:-s NODERAWFS=1"
    "SHELL:-s ENVIRONMENT=node"
    "SHELL:-s EXIT_RUNTIME=1"
    # it holds the whole viewer, index.wasm and its packed copy, well past a fixed 16 MB heap
    "SHELL:-s ALLOW_MEMORY_GROWTH=1")
endif()
