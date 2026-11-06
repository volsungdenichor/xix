cmake_minimum_required(VERSION 3.25)

project(esdeel VERSION 0.1.0 DESCRIPTION "An Elm-like C++23 wrapper over SDL3" LANGUAGES CXX)

include(GNUInstallDirs)
include(CTest)

option(ESDEEL_FETCH_SDL "Download SDL 3.4.0 instead of using an installed package" OFF)
option(ESDEEL_FETCH_SDL_TTF "Download SDL_ttf 3.2.2 instead of using an installed package" ${ESDEEL_FETCH_SDL})
option(ESDEEL_BUILD_EXAMPLES "Build the esdeel examples" ${PROJECT_IS_TOP_LEVEL})

if(ESDEEL_FETCH_SDL)
    include(FetchContent)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_INSTALL ON CACHE BOOL "Install fetched SDL3 development files")
    FetchContent_Declare(SDL3
        URL https://www.libsdl.org/release/SDL3-3.4.0.tar.gz
        URL_HASH SHA256=082cbf5f429e0d80820f68dc2b507a94d4cc1b4e70817b119bbb8ec6a69584b8
        DOWNLOAD_EXTRACT_TIMESTAMP FALSE
    )
    FetchContent_MakeAvailable(SDL3)
else()
    find_package(SDL3 3.4...<4.0 CONFIG REQUIRED)
endif()

if(ESDEEL_FETCH_SDL_TTF)
    include(FetchContent)
    set(SDLTTF_SAMPLES OFF CACHE BOOL "Build SDL_ttf examples")
    set(SDLTTF_INSTALL ON CACHE BOOL "Install fetched SDL_ttf development files")
    set(SDLTTF_VENDORED OFF CACHE BOOL "Use installed FreeType and optional shaping libraries")
    FetchContent_Declare(SDL3_ttf
        URL https://www.libsdl.org/projects/SDL_ttf/release/SDL3_ttf-3.2.2.tar.gz
        URL_HASH SHA256=63547d58d0185c833213885b635a2c0548201cc8f301e6587c0be1a67e1e045d
        DOWNLOAD_EXTRACT_TIMESTAMP FALSE
    )
    FetchContent_MakeAvailable(SDL3_ttf)
else()
    find_package(SDL3_ttf 3.2...<4.0 CONFIG REQUIRED)
endif()

add_library(esdeel src/runtime.cpp)
add_library(esdeel::esdeel ALIAS esdeel)
target_compile_features(esdeel PUBLIC cxx_std_23)
set_target_properties(esdeel PROPERTIES CXX_EXTENSIONS OFF)
target_include_directories(esdeel PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_link_libraries(esdeel PRIVATE
    $<BUILD_INTERFACE:SDL3::SDL3>
    $<INSTALL_INTERFACE:SDL3::SDL3>
    $<BUILD_INTERFACE:SDL3_ttf::SDL3_ttf>
    $<INSTALL_INTERFACE:SDL3_ttf::SDL3_ttf>
)

if(ESDEEL_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if(BUILD_TESTING AND PROJECT_IS_TOP_LEVEL)
    add_subdirectory(tests)
endif()

include(CMakePackageConfigHelpers)
configure_package_config_file(cmake/esdeelConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/esdeelConfig.cmake"
    INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/esdeel"
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/esdeelConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)
install(TARGETS esdeel EXPORT esdeelTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT esdeelTargets NAMESPACE esdeel::
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/esdeel"
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/esdeelConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/esdeelConfigVersion.cmake"
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/esdeel"
)
