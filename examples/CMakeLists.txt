add_executable(xix_counter counter.cpp)
target_link_libraries(xix_counter PRIVATE xix::xix)
set_target_properties(xix_counter PROPERTIES CXX_EXTENSIONS OFF)
