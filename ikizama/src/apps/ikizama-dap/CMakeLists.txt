IKIZAMA_FUN_DECLARE_TARGET_EXECUTABLE(ikizamadap OUT ikizama-dap)
if (NOT ${TARGET_DECLARED})
    return()
endif()

target_sources(${TARGET_NAME} PRIVATE
    main.cpp
    debugadapter.cpp
    debugadapter.h
)

target_link_libraries(${TARGET_NAME} PRIVATE
    ikizama::common
    ikizama::dap
    ikizama::lsp
    ikizama::driver
)

set_target_properties(${TARGET_NAME} PROPERTIES WIN32_EXECUTABLE OFF)
install(TARGETS ${TARGET_NAME} RUNTIME DESTINATION bin COMPONENT tools)
