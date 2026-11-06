add_executable(esdeel_tests program_test.cpp)
target_link_libraries(esdeel_tests PRIVATE esdeel::esdeel SDL3::SDL3)
set_target_properties(esdeel_tests PROPERTIES CXX_EXTENSIONS OFF)
add_test(NAME esdeel.program COMMAND esdeel_tests)
set_tests_properties(esdeel.program PROPERTIES
    ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_RENDER_DRIVER=software"
    TIMEOUT 10
)
