# hot paths, measured in instructions per run (GR4's harness reads the CPU counters); meaningful in a Release build
if(NOT EMSCRIPTEN)
  foreach(_benchmark IN ITEMS bm_Markdown bm_Highlight)
    add_executable(${_benchmark} ${_benchmark}.cpp)
    target_link_libraries(${_benchmark} PRIVATE ut ut-benchmark gr4-present-core gr4-present-options)
    target_compile_definitions(${_benchmark}
                               PRIVATE GR4_PRESENT_DEFAULT_PRESENTATION="${CMAKE_SOURCE_DIR}/presentations/default")
  endforeach()
endif()

# the lunasvg probe: what a changed drawing costs to draw again
# and the frame cost of the deck's animated examples, the drawing embedded so the browser build reads it too
set(_app_source_dir ${PROJECT_SOURCE_DIR}/src/app)
set(_car_drawing ${PROJECT_SOURCE_DIR}/presentations/default/figures/anim-car.svg)
set(_wave_drawing ${PROJECT_SOURCE_DIR}/test/fixtures/anim-wave.svg)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_car_drawing} ${_wave_drawing})
file(READ ${_car_drawing} _car_text)
file(READ ${_wave_drawing} _wave_text)
set(_drawings_header ${CMAKE_CURRENT_BINARY_DIR}/generated/AnimDrawings.hpp)
set(_drawings_text
    "#include <string_view>\ninline constexpr std::string_view kCarDrawing = R\"svg(${_car_text})svg\";\ninline constexpr std::string_view kWaveDrawing = R\"svg(${_wave_text})svg\";\n"
)
set(_drawings_old "")
if(EXISTS ${_drawings_header})
  file(READ ${_drawings_header} _drawings_old)
endif()
if(NOT _drawings_old STREQUAL _drawings_text
)# rewritten only when a drawing changed, so a configure does not rebuild the benchmark
  file(WRITE ${_drawings_header} "${_drawings_text}")
endif()
add_executable(
  bm_SvgAnimation
  bm_SvgAnimation.cpp
  ${_app_source_dir}/SvgAnimation.cpp
  ${_app_source_dir}/SvgImage.cpp
  ${_app_source_dir}/BuiltinFace.cpp
  ${_app_source_dir}/Layout.cpp)
target_include_directories(bm_SvgAnimation PRIVATE ${_app_source_dir} ${PROJECT_BINARY_DIR}/src/app/generated
                                                   ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(
  bm_SvgAnimation
  PRIVATE ut
          ut-benchmark
          gr4-present-options
          gr4-present-core
          gnuradio4::gnuradio-core
          lunasvg
          plutovg::plutovg)
if(TARGET gr4-present-recording)
  target_link_libraries(bm_SvgAnimation PRIVATE gr4-present-recording)
endif()
