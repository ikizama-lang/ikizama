IKIZAMA_FUN_DECLARE_TARGET_LIBRARY(driver STATIC)

if (NOT ${TARGET_DECLARED})
    return()
endif()

# The error catalog, embedded for `ikizamac --explain`.
set(IKIZAMA_ERROR_CATALOG ${PROJECT_SOURCE_DIR}/docs/errors.md)
set(IKIZAMA_ERROR_CATALOG_CPP ${CMAKE_CURRENT_BINARY_DIR}/generated/errorcatalog.cpp)
add_custom_command(
    OUTPUT ${IKIZAMA_ERROR_CATALOG_CPP}
    COMMAND ${CMAKE_COMMAND}
        -DINPUT=${IKIZAMA_ERROR_CATALOG}
        -DOUTPUT=${IKIZAMA_ERROR_CATALOG_CPP}
        -DNAME=errorCatalog
        -P ${CMAKE_CURRENT_LIST_DIR}/cmake/embed.cmake
    DEPENDS ${IKIZAMA_ERROR_CATALOG} ${CMAKE_CURRENT_LIST_DIR}/cmake/embed.cmake
    COMMENT "Embedding the error catalog"
    VERBATIM
)

# T68: the reference for the AI assistants, for `ikizama-dev reference`.
set(IKIZAMA_AI_REFERENCE ${PROJECT_SOURCE_DIR}/docs/ai-reference.md)
set(IKIZAMA_AI_REFERENCE_CPP ${CMAKE_CURRENT_BINARY_DIR}/generated/aireference.cpp)
add_custom_command(
    OUTPUT ${IKIZAMA_AI_REFERENCE_CPP}
    COMMAND ${CMAKE_COMMAND}
        -DINPUT=${IKIZAMA_AI_REFERENCE}
        -DOUTPUT=${IKIZAMA_AI_REFERENCE_CPP}
        -DNAME=languageReference
        -P ${CMAKE_CURRENT_LIST_DIR}/cmake/embed.cmake
    DEPENDS ${IKIZAMA_AI_REFERENCE} ${CMAKE_CURRENT_LIST_DIR}/cmake/embed.cmake
    COMMENT "Embedding the reference for the assistants"
    VERBATIM
)

# T87: the standard library, for the server of the assistants (`ikizama-mcp`).
set(IKIZAMA_LIBRARY_REFERENCE ${PROJECT_SOURCE_DIR}/docs/stdlib.md)
set(IKIZAMA_LIBRARY_REFERENCE_CPP ${CMAKE_CURRENT_BINARY_DIR}/generated/libraryreference.cpp)
add_custom_command(
    OUTPUT ${IKIZAMA_LIBRARY_REFERENCE_CPP}
    COMMAND ${CMAKE_COMMAND}
        -DINPUT=${IKIZAMA_LIBRARY_REFERENCE}
        -DOUTPUT=${IKIZAMA_LIBRARY_REFERENCE_CPP}
        -DNAME=libraryReference
        -P ${CMAKE_CURRENT_LIST_DIR}/cmake/embed.cmake
    DEPENDS ${IKIZAMA_LIBRARY_REFERENCE} ${CMAKE_CURRENT_LIST_DIR}/cmake/embed.cmake
    COMMENT "Embedding the reference of the standard library"
    VERBATIM
)

target_sources(${TARGET_NAME} PRIVATE
    include/ikizama/core/driver/driver.h
    include/ikizama/core/driver/exitcodes.h
    include/ikizama/core/driver/limits.h
    include/ikizama/core/driver/packagedprogram.h
    include/ikizama/core/driver/profiling.h
    src/driver.cpp
    src/limits.cpp
    src/packagedprogram.cpp
    src/profiling.cpp
    ${IKIZAMA_ERROR_CATALOG_CPP}
    ${IKIZAMA_AI_REFERENCE_CPP}
    ${IKIZAMA_LIBRARY_REFERENCE_CPP}
)

target_include_directories(${TARGET_NAME} PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
# Not the compiler (D5): the VM executable links this library.
target_link_libraries(${TARGET_NAME} PUBLIC
    ikizama::common
    ikizama::stdlib
    ikizama::vm
)
