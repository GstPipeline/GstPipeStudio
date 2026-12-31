cmake_minimum_required(VERSION 3.13)
project(visionevents LANGUAGES CXX)
find_package(GpsElementSdk CONFIG REQUIRED)
add_library(custom_plugin MODULE visionevents.cpp)
set_target_properties(custom_plugin PROPERTIES OUTPUT_NAME gstvisionevents CXX_EXTENSIONS OFF)
target_compile_features(custom_plugin PRIVATE cxx_std_17)
target_compile_options(custom_plugin PRIVATE -Wall -Wextra)
target_link_options(custom_plugin PRIVATE -Wl,--no-undefined)
target_link_libraries(custom_plugin PRIVATE GpsElementSdk::Plugin)

# BEGIN GPS_PLUGIN_DEPENDENCIES
# END GPS_PLUGIN_DEPENDENCIES
