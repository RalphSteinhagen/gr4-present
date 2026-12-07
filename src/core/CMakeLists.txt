# presentation model, navigation/staging, manifest and package-path handling. Free of any UI toolkit: it must stay
# buildable and testable without OpenDigitizer, ImGui or a browser.
add_library(
  gr4-present-core STATIC
  Affine.cpp
  DeckFiles.cpp
  Diagnostics.cpp
  EffectShaderText.cpp
  EffectSource.cpp
  DocumentHtml.cpp
  Highlight.cpp
  LaunchOptions.cpp
  LiveRegion.cpp
  Manifest.cpp
  Markdown.cpp
  Navigation.cpp
  Plot.cpp
  PresentationLoader.cpp
  PackagePath.cpp
  RegionGeometry.cpp
  Timeline.cpp
  TypeSize.cpp)

# on this one file, so a new version recompiles it alone
set_source_files_properties(Manifest.cpp PROPERTIES COMPILE_DEFINITIONS GR4_PRESENT_VERSION="${PROJECT_VERSION}")

target_include_directories(gr4-present-core PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
                                                   $<INSTALL_INTERFACE:include>)
target_link_libraries(gr4-present-core PRIVATE gr4-present-options PUBLIC gnuradio4::gnuradio-algorithm
                                                                          gnuradio4::gnuradio-core)
