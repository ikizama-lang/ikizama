# The example of an application in C++ with its interface in Ikizama (U30, gui/docs/embedding.md). Built with the GUI
# (gui/CMakeLists.txt, run by the CTest gui_e2e_example_embedding), or on its own against the installed package, as an
# application would be (the CTest gui_e2e_embedding_package, gui/tests/e2e/package.cmake):
#
#     cmake -S gui/examples/embedding -B build -DCMAKE_PREFIX_PATH=<the prefix of the installation of Ikizama>
#
# The module `meters` is a library of its own, so that ikizama_gui_natives() can write its declarations,
# meters.natives.json, for the tools: with it the language server and `ikizamac --natives meters.natives.json` know the
# items of the application in dashboard.ikui.
cmake_minimum_required(VERSION 3.20)

if (CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(gui-embedding-example LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    find_package(ikizama CONFIG REQUIRED COMPONENTS gui)
    macro(ikizama_gui_target_options)
    endmacro()
endif()

add_library(gui-embedding-meters STATIC meters.cpp meters.h)
target_link_libraries(gui-embedding-meters PUBLIC ikizama::gui)
ikizama_gui_target_options(gui-embedding-meters)

add_executable(gui-embedding-example main.cpp)
target_link_libraries(gui-embedding-example PRIVATE gui-embedding-meters)
ikizama_gui_target_options(gui-embedding-example)

ikizama_gui_natives(meters
    FUNCTION example::addMeters
    HEADER meters.h
    LIBRARIES gui-embedding-meters
    TARGET gui-embedding-example
)
