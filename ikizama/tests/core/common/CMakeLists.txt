IKIZAMA_FUN_DECLARE_TARGET_EXECUTABLE(common TESTS OUT commontests)

if (NOT ${TARGET_DECLARED})
    return()
endif()

target_sources(${TARGET_NAME} PRIVATE
    stringtests.cpp
    constanttests.cpp
    chunktests.cpp
    chunkdisassemblertests.cpp
    opwritertests.cpp
    varianttests.cpp
    opcodetests.cpp
    opmappertests.cpp
    bytecodetests.cpp
    bytecodeverifiertests.cpp
    nativetests.cpp
    typestests.cpp
    sourcetests.cpp
    diagnosticrenderertests.cpp
    fixestests.cpp
    jsontests.cpp
    formattingtests.cpp
    enumstests.cpp
    hostreferencetests.cpp
    bytestests.cpp
    permissionstests.cpp
    snapshotstests.cpp
    uuidtests.cpp
    regextests.cpp
    determinismtests.cpp
)

target_link_libraries(${TARGET_NAME} PRIVATE
    ikizama::dep::gtest
    ikizama::dep::gtest_main
    ikizama::tests::global
    ikizama::common
)

target_compile_definitions(${TARGET_NAME} PRIVATE __IKIZAMA_TESTS)

add_test(NAME ${TARGET_NAME} COMMAND ${TARGET_NAME})
