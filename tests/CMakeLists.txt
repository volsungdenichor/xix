add_executable(xix_tests program_test.cpp)
target_link_libraries(xix_tests PRIVATE xix::xix SDL3::SDL3 SDL3_ttf::SDL3_ttf)
find_file(XIX_TEST_FONT
    NAMES DejaVuSans.ttf Arial.ttf arial.ttf
    PATHS /usr/share/fonts/truetype/dejavu /usr/local/share/fonts
          /Library/Fonts /System/Library/Fonts/Supplemental "$ENV{WINDIR}/Fonts"
    DOC "TrueType font used by the text rendering tests"
)
if(NOT XIX_TEST_FONT)
    message(FATAL_ERROR "Text tests need a font: configure with -DXIX_TEST_FONT=/path/to/font.ttf")
endif()
target_compile_definitions(xix_tests PRIVATE XIX_TEST_FONT="${XIX_TEST_FONT}")
set_target_properties(xix_tests PROPERTIES CXX_EXTENSIONS OFF)
add_test(NAME xix.program COMMAND xix_tests)
set_tests_properties(xix.program PROPERTIES
    ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_RENDER_DRIVER=software"
    TIMEOUT 10
)

add_executable(xix_sprite_tests sprite_animation_test.cpp)
target_link_libraries(xix_sprite_tests PRIVATE xix::xix)
add_test(NAME xix.sprite-animation COMMAND xix_sprite_tests)

add_executable(xix_polygon_tests polygon_test.cpp)
target_link_libraries(xix_polygon_tests PRIVATE xix::xix)
add_test(NAME xix.polygon COMMAND xix_polygon_tests)

add_executable(xix_layout_tests layout_test.cpp)
target_link_libraries(xix_layout_tests PRIVATE xix::xix)
add_test(NAME xix.layout COMMAND xix_layout_tests)

add_executable(xix_paint_tests paint_test.cpp)
target_link_libraries(xix_paint_tests PRIVATE xix::xix)
add_test(NAME xix.paint COMMAND xix_paint_tests)
