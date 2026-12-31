# T93: a `.cpuprofile` written by the tools: FILE is JSON with the tree of the calls of the program SOURCE.
cmake_minimum_required(VERSION 3.20)

file(READ "${FILE}" profile)
string(JSON nodes LENGTH "${profile}" nodes)
string(JSON samples LENGTH "${profile}" samples)
string(JSON deltas LENGTH "${profile}" timeDeltas)
string(JSON root GET "${profile}" nodes 0 callFrame functionName)
string(JSON version GET "${profile}" ikizama version)
string(JSON path GET "${profile}" ikizama files 0 path)

if (nodes LESS 3 OR samples LESS 1 OR NOT samples EQUAL deltas OR NOT root STREQUAL "(root)" OR NOT version EQUAL 1)
    message(FATAL_ERROR "nodes ${nodes}, samples ${samples}, timeDeltas ${deltas}, root ${root}, version ${version}")
endif()

# The same file (the case of a drive letter apart).
string(TOLOWER "${path}" path)
string(TOLOWER "${SOURCE}" source)

if (NOT path STREQUAL source)
    message(FATAL_ERROR "the profile is of '${path}', not of '${source}'")
endif()
