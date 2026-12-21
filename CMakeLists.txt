cmake_minimum_required(VERSION 3.20)
project(ResolveNegativeConverter LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # static CRT: no VC++ redistributable needed

option(BUILD_TESTS "Build core tests" ON)
option(BUILD_PLUGIN "Build the OpenFX plugin" ON)
set(OPENFX_DIR "" CACHE PATH "Existing OpenFX checkout (leave empty to download a pinned commit)")
set(OPENFX_REF "51de5a7e26d2e1c47c14fa28785a5216158d2199" CACHE STRING "OpenFX commit used when downloading")

# ---- core tests ---------------------------------------------------------------------------
if(BUILD_TESTS)
  enable_testing()
  add_executable(test_core tests/test_core.cpp)
  add_test(NAME core_vs_reference
           COMMAND test_core ${CMAKE_CURRENT_SOURCE_DIR}/tests/golden.csv)
endif()

# ---- OpenFX plugin ------------------------------------------------------------------------
if(BUILD_PLUGIN)
  if(NOT OPENFX_DIR)
    include(FetchContent)
    FetchContent_Declare(openfx
      GIT_REPOSITORY https://github.com/AcademySoftwareFoundation/openfx.git
      GIT_TAG ${OPENFX_REF}
      SOURCE_SUBDIR _no_cmake_)          # we only want the sources, not its CMake project
    FetchContent_MakeAvailable(openfx)
    set(OPENFX_DIR ${openfx_SOURCE_DIR})
  endif()

  file(GLOB OFX_SUPPORT_SOURCES ${OPENFX_DIR}/Support/Library/*.cpp)
  add_library(NegativeConverter SHARED plugin/NegativeConverter.cpp ${OFX_SUPPORT_SOURCES})
  target_include_directories(NegativeConverter PRIVATE
    ${OPENFX_DIR}/include
    ${OPENFX_DIR}/Support/include
    ${OPENFX_DIR}/Support/Plugins/include)
  set_target_properties(NegativeConverter PROPERTIES PREFIX "" SUFFIX ".ofx")
  if(WIN32)
    target_compile_definitions(NegativeConverter PRIVATE NOMINMAX _CRT_SECURE_NO_WARNINGS)
    set(OFX_ARCH Win64)
  elseif(APPLE)
    set(OFX_ARCH MacOS)
  else()
    set(OFX_ARCH Linux-x86-64)
  endif()

  # Lay the result out as an OFX bundle: NegativeConverter.ofx.bundle/Contents/<arch>/NegativeConverter.ofx
  set(BUNDLE_DIR ${CMAKE_BINARY_DIR}/bundle/NegativeConverter.ofx.bundle/Contents/${OFX_ARCH})
  add_custom_command(TARGET NegativeConverter POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${BUNDLE_DIR}
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:NegativeConverter> ${BUNDLE_DIR}/NegativeConverter.ofx)
endif()
