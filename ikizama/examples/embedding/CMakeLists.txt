# The embedding example (T45): an application that uses Ikizama as its scripting language. Built with the project and
# run by the CTest e2e_example_embedding.
#
# The library `stage` is a library of its own, so that ikizama_natives() (T80, cmake/IkizamaNatives.cmake) can write its
# declarations, stage.natives.json, for the tools: `ikizamac --natives stage.natives.json scene.iki` compiles the scene
# without the application, which then runs the .ikb (CTest e2e_example_embedding_natives_*).
add_library(embedding-stage STATIC stage.cpp stage.h)
target_link_libraries(embedding-stage PUBLIC ikizama::embed)
_IKIZAMA_FUN_APPLY_BUILD_OPTIONS(embedding-stage)

add_executable(embedding-example main.cpp)
target_link_libraries(embedding-example PRIVATE embedding-stage)
_IKIZAMA_FUN_APPLY_BUILD_OPTIONS(embedding-example)

ikizama_natives(stage
    FUNCTION stage::addStage
    HEADER stage.h
    LIBRARIES embedding-stage
    TARGET embedding-example
)
