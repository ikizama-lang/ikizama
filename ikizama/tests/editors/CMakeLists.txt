# Checks of the editor support (T49): see check_vscode.cmake.
add_test(NAME editors_vscode
    COMMAND ${CMAKE_COMMAND}
        "-DEXTENSION_DIR=${PROJECT_SOURCE_DIR}/editors/vscode"
        "-DVERSION=${PROJECT_VERSION}"
        "-DSCANNER=${PROJECT_SOURCE_DIR}/src/core/compiler/src/scanner.cpp"
        "-DCOMPONENT_PARSER=${PROJECT_SOURCE_DIR}/src/core/compiler/src/componentparser.cpp"
        -P ${CMAKE_CURRENT_LIST_DIR}/check_vscode.cmake
)
