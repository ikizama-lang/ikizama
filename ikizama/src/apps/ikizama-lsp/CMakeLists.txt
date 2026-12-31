IKIZAMA_FUN_DECLARE_TARGET_EXECUTABLE(ikizamalsp OUT ikizama-lsp)
if (NOT ${TARGET_DECLARED})
    return()
endif()

target_sources(${TARGET_NAME} PRIVATE
    main.cpp
    languageserver.cpp
    languageserver.h
)

find_package(Threads REQUIRED)
target_link_libraries(${TARGET_NAME} PRIVATE
    Threads::Threads
    ikizama::common
    ikizama::lsp
    ikizama::driver
)

set_target_properties(${TARGET_NAME} PROPERTIES WIN32_EXECUTABLE OFF)
install(TARGETS ${TARGET_NAME} RUNTIME DESTINATION bin COMPONENT tools)
