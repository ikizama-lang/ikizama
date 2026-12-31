IKIZAMA_FUN_DECLARE_TARGET_EXECUTABLE(ikizamabuild OUT ikizama-build)
if (NOT ${TARGET_DECLARED})
    return()
endif()

target_sources(${TARGET_NAME} PRIVATE
    main.cpp
    projectcommand.cpp
    projectcommand.h
    # The tests of a project are run as `ikizama-dev test` runs them.
    ../ikizama-dev/test.cpp
    ../ikizama-dev/test.h
)
target_include_directories(${TARGET_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)

target_link_libraries(${TARGET_NAME} PRIVATE
    ikizama::common
    ikizama::driver
    ikizama::embed
    ikizama::testing
    ikizama::project
)

set_target_properties(${TARGET_NAME} PROPERTIES WIN32_EXECUTABLE OFF)
install(TARGETS ${TARGET_NAME} RUNTIME DESTINATION bin COMPONENT tools)
