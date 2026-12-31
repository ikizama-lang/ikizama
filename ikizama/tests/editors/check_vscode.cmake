# Checks of the VS Code extension (T49) that need no Node.js: every JSON file of the extension is valid and the
# keywords highlighted by the TextMate grammar are exactly the reserved words of the scanner, so that the grammar
# cannot fall behind the language. T81: the version of the extension is the version of Ikizama (project(VERSION)).
#
# cmake -DEXTENSION_DIR=<editors/vscode> -DSCANNER=<scanner.cpp>
#       -DCOMPONENT_PARSER=<componentparser.cpp> -DVERSION=<version> -P check_vscode.cmake

cmake_minimum_required(VERSION 3.21)

set(failures "")

file(GLOB_RECURSE json_files "${EXTENSION_DIR}/*.json")
list(FILTER json_files EXCLUDE REGEX "/(node_modules|\\.vscode-test)/")
foreach (json_file ${json_files})
    file(READ "${json_file}" text)
    string(JSON type ERROR_VARIABLE error TYPE "${text}")
    if (error)
        list(APPEND failures "${json_file}: invalid JSON: ${error}")
    endif()
endforeach()

if (DEFINED VERSION)
    foreach (manifest package.json package-lock.json)
        file(READ "${EXTENSION_DIR}/${manifest}" text)
        string(JSON extension_version GET "${text}" version)
        if (NOT extension_version STREQUAL VERSION)
            list(APPEND failures "${manifest}: version ${extension_version}, Ikizama is ${VERSION} (ikizama/CMakeLists.txt)")
        endif()
    endforeach()
endif()

# Keywords of the scanner: entries `{"word", Token::TokenType::...}` of the table of reserved identifiers.
file(READ "${SCANNER}" scanner)
string(REGEX MATCHALL "\\{\"[a-z_]+\", Token::TokenType::" entries "${scanner}")
set(scanner_keywords "")
foreach (entry ${entries})
    string(REGEX REPLACE "^\\{\"([a-z_]+)\".*" "\\1" word "${entry}")
    list(APPEND scanner_keywords ${word})
endforeach()

# Keywords of the grammar: the alternatives `\b(a|b|c)\b` of repository.keywords.
file(READ "${EXTENSION_DIR}/syntaxes/ikizama.tmLanguage.json" grammar)
string(JSON count LENGTH "${grammar}" repository keywords patterns)
set(grammar_keywords "")
math(EXPR last "${count} - 1")
foreach (i RANGE ${last})
    string(JSON match GET "${grammar}" repository keywords patterns ${i} match)
    if (NOT match MATCHES "^\\\\b\\(([a-z_|]+)\\)\\\\b$")
        list(APPEND failures "keyword pattern ${i} is not of the form \\b(a|b)\\b: ${match}")
        continue()
    endif()
    string(REPLACE "|" ";" words "${CMAKE_MATCH_1}")
    list(APPEND grammar_keywords ${words})
endforeach()

list(SORT scanner_keywords)
list(SORT grammar_keywords)
list(LENGTH scanner_keywords scanner_count)
if (scanner_count EQUAL 0)
    list(APPEND failures "no keywords found in ${SCANNER}")
endif()
if (NOT scanner_keywords STREQUAL grammar_keywords)
    set(missing ${scanner_keywords})
    list(REMOVE_ITEM missing ${grammar_keywords})
    set(extra ${grammar_keywords})
    list(REMOVE_ITEM extra ${scanner_keywords})
    list(APPEND failures "keywords differ: not highlighted [${missing}], not keywords [${extra}]")
endif()

# U17: the words of the components, recognized by their place: every `checkWord("word"` of the parser is in the grammar of
# the `.ikui` files.
file(READ "${COMPONENT_PARSER}" parser)
string(REGEX MATCHALL "checkWord\\(\"[a-z]+\"" entries "${parser}")
file(READ "${EXTENSION_DIR}/syntaxes/ikui.tmLanguage.json" component_grammar)
list(LENGTH entries word_count)
if (word_count EQUAL 0)
    list(APPEND failures "no words found in ${COMPONENT_PARSER}")
endif()
foreach (entry ${entries} "self\"" "parent\"" "component\"")
    string(REGEX REPLACE "^(checkWord\\(\")?([a-z]+)\"$" "\\2" word "${entry}")
    if (NOT component_grammar MATCHES "[(|]${word}[)|]")
        list(APPEND failures "the word `${word}` of the components is not highlighted (ikui.tmLanguage.json)")
    endif()
endforeach()

if (failures)
    list(JOIN failures "\n" message)
    message(FATAL_ERROR "${message}")
endif()
message(STATUS "VS Code extension: ${scanner_count} keywords, all JSON files valid")
