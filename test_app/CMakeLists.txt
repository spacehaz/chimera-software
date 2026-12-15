
# This is the project CMakeLists.txt file for the test subproject
cmake_minimum_required(VERSION 3.22)

set(COMPONENTS "main" "game_logic")
# Include the components directory of the main application:
#
set(EXTRA_COMPONENT_DIRS "../components")

# Set the components to include the tests for.
# This can be overridden from CMake cache:
# - when invoking CMake directly: cmake -D TEST_COMPONENTS="xxxxx" ..
#
set(TEST_COMPONENTS "game_logic")


include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# "Trim" the build. Include the minimal set of components, main, and anything it depends on.

project(test_app)

