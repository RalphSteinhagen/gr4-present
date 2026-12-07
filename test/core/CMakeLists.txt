set(_core_tests
    qa_Affine
    qa_DeckFiles
    qa_Diagnostics
    qa_EffectShaderText
    qa_EffectSource
    qa_DocumentHtml
    qa_Highlight
    qa_LaunchOptions
    qa_PackagePath
    qa_PresentationLoader
    qa_Navigation
    qa_Number
    qa_Plot
    qa_Manifest
    qa_Markdown
    qa_LiveRegion
    qa_RegionGeometry
    qa_Slice
    qa_Tar
    qa_Timeline
    qa_TypeSize)
if(EMSCRIPTEN)
  list(
    REMOVE_ITEM
    _core_tests
    qa_DeckFiles
    qa_PresentationLoader
    qa_Tar) # read a real filesystem; MEMFS has no fixtures staged
endif()

foreach(_test IN LISTS _core_tests)
  add_executable(${_test} ${_test}.cpp)
  target_link_libraries(${_test} PRIVATE ut gr4-present-core gr4-present-options)
  target_compile_definitions(${_test}
                             PRIVATE GR4_PRESENT_DEFAULT_PRESENTATION="${CMAKE_SOURCE_DIR}/presentations/default")
  add_test(NAME ${_test} COMMAND ${_test})
endforeach()

target_compile_definitions(qa_Manifest PRIVATE GR4_PRESENT_PROJECT_VERSION="${PROJECT_VERSION}")

if(NOT EMSCRIPTEN)
  foreach(_test IN ITEMS qa_DeckFiles qa_Tar)
    target_compile_definitions(${_test} PRIVATE GR4_PRESENT_TAR_FIXTURES="${CMAKE_SOURCE_DIR}/test/fixtures/tar")
  endforeach()
  # a deck the viewer does not bundle, fetched from a local HTTP server as GR4's own fileio tests fetch theirs
  target_link_libraries(qa_PresentationLoader PRIVATE httplib::httplib)
  target_compile_definitions(qa_PresentationLoader
                             PRIVATE GR4_PRESENT_REMOTE_DECK="${CMAKE_SOURCE_DIR}/test/fixtures/remote-deck")
endif()
