add_executable(esdeel_tests program_test.cpp)
target_link_libraries(esdeel_tests PRIVATE esdeel::esdeel SDL3::SDL3 SDL3_ttf::SDL3_ttf)
find_file(ESDEEL_TEST_FONT
    NAMES DejaVuSans.ttf Arial.ttf arial.ttf
    PATHS /usr/share/fonts/truetype/dejavu /usr/local/share/fonts
          /Library/Fonts /System/Library/Fonts/Supplemental "$ENV{WINDIR}/Fonts"
    DOC "TrueType font used by the text rendering tests"
)
if(NOT ESDEEL_TEST_FONT)
    message(FATAL_ERROR "Text tests need a font: configure with -DESDEEL_TEST_FONT=/path/to/font.ttf")
endif()
target_compile_definitions(esdeel_tests PRIVATE ESDEEL_TEST_FONT="${ESDEEL_TEST_FONT}")
set_target_properties(esdeel_tests PROPERTIES CXX_EXTENSIONS OFF)
add_test(NAME esdeel.program COMMAND esdeel_tests)
set_tests_properties(esdeel.program PROPERTIES
    ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_RENDER_DRIVER=software"
    TIMEOUT 10
)

add_executable(esdeel_sprite_tests sprite_animation_test.cpp)
target_link_libraries(esdeel_sprite_tests PRIVATE esdeel::esdeel)
add_test(NAME esdeel.sprite-animation COMMAND esdeel_sprite_tests)
