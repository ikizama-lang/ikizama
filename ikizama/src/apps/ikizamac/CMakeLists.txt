IKIZAMA_FUN_DECLARE_TARGET_EXECUTABLE(ikizamac)
if (NOT ${TARGET_DECLARED})
    return()
endif()

target_sources(${TARGET_NAME} PRIVATE
    main.cpp
    ikizamac.cpp
    ikizamac.h
    fix.cpp
    fix.h
)

target_link_libraries(${TARGET_NAME} PRIVATE
    ikizama::common
    ikizama::compiler
    ikizama::driver
)

set_target_properties(${TARGET_NAME} PROPERTIES WIN32_EXECUTABLE OFF)
install(TARGETS ${TARGET_NAME} RUNTIME DESTINATION bin COMPONENT tools)
