# T94: a `.heapprofile` written by the tools: FILE is JSON with the memory of the program SOURCE.
cmake_minimum_required(VERSION 3.20)

file(READ "${FILE}" profile)
string(JSON root GET "${profile}" head callFrame functionName)
string(JSON children LENGTH "${profile}" head children)
string(JSON samples LENGTH "${profile}" samples)
string(JSON version GET "${profile}" ikizama version)
string(JSON points LENGTH "${profile}" ikizama points bytes)
string(JSON allocations LENGTH "${profile}" ikizama allocations bytes)
string(JSON end GET "${profile}" ikizama end)
string(JSON path GET "${profile}" ikizama files 0 path)

if (NOT root STREQUAL "(root)" OR children LESS 1 OR points LESS 1 OR NOT samples EQUAL allocations OR
    NOT version EQUAL 1 OR end LESS 1000000)
    message(FATAL_ERROR "root ${root}, samples ${samples}, points ${points}, allocations ${allocations}, end ${end}")
endif()

# The same file (the case of a drive letter apart).
string(TOLOWER "${path}" path)
string(TOLOWER "${SOURCE}" source)

if (NOT path STREQUAL source)
    message(FATAL_ERROR "the profile is of '${path}', not of '${source}'")
endif()
