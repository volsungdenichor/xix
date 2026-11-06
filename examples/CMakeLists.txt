add_executable(esdeel_counter counter.cpp)
target_link_libraries(esdeel_counter PRIVATE esdeel::esdeel)
set_target_properties(esdeel_counter PROPERTIES CXX_EXTENSIONS OFF)
