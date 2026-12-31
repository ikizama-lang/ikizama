IKIZAMA_FUN_DECLARE_TARGET_LIBRARY(common STATIC)

if (NOT ${TARGET_DECLARED})
    return()
endif()

target_sources(${TARGET_NAME} PRIVATE
    include/ikizama/core/common/basetypes.h
    include/ikizama/core/common/types.h
    include/ikizama/core/common/variant.h
    include/ikizama/core/common/string.h
    include/ikizama/core/common/char.h
    include/ikizama/core/common/opcode.h
    include/ikizama/core/common/constant.h
    include/ikizama/core/common/containerobjects.h
    include/ikizama/core/common/chunk.h
    include/ikizama/core/common/chunkvisitor.h
    include/ikizama/core/common/chunkdisassembler.h
    include/ikizama/core/common/opwriter.h
    include/ikizama/core/common/opmapper.h
    include/ikizama/core/common/constantoperation.h
    include/ikizama/core/common/utils.h
    include/ikizama/core/common/function.h
    include/ikizama/core/common/native.h
    include/ikizama/core/common/nativedeclarations.h
    include/ikizama/core/common/hostreference.h
    include/ikizama/core/common/bytecode.h
    include/ikizama/core/common/library.h
    include/ikizama/core/common/bytecodeverifier.h
    ${IKIZAMA_GENERATED_INCLUDE}/ikizama/core/common/version.h
    include/ikizama/core/common/platform.h
    include/ikizama/core/common/source.h
    include/ikizama/core/common/diagnostic.h
    include/ikizama/core/common/diagnosticrenderer.h
    include/ikizama/core/common/diagnosticjson.h
    include/ikizama/core/common/fixes.h
    include/ikizama/core/common/fileuri.h
    include/ikizama/core/common/json.h
    include/ikizama/core/common/formatting.h
    include/ikizama/core/common/enums.h
    include/ikizama/core/common/bytes.h
    include/ikizama/core/common/permissions.h
    include/ikizama/core/common/determinism.h
    include/ikizama/core/common/deterministicoptions.h
    include/ikizama/core/common/random.h
    include/ikizama/core/common/md5.h
    include/ikizama/core/common/regex.h
    include/ikizama/core/common/sha1.h
    include/ikizama/core/common/sha256.h
    include/ikizama/core/common/sha512.h
    include/ikizama/core/common/uuid.h
    src/types.cpp
    src/typesignature.cpp
    src/typerelations.cpp
    src/variant.cpp
    src/string.cpp
    src/char.cpp
    src/chunk.cpp
    src/chunkdisassembler.cpp
    src/opwriter.cpp
    src/function.cpp
    src/native.cpp
    src/nativedeclarations.cpp
    src/hostreference.cpp
    src/bytecode.cpp
    src/bytecodelayout.h
    src/bytecodewriter.cpp
    src/library.cpp
    src/bytecodeverifier.cpp
    src/constant.cpp
    src/source.cpp
    src/platform.cpp
    src/diagnosticrenderer.cpp
    src/diagnosticjson.cpp
    src/fixes.cpp
    src/fileuri.cpp
    src/json.cpp
    src/formatting.cpp
    src/enums.cpp
    src/bytes.cpp
    src/permissions.cpp
    src/determinism.cpp
    src/snapshots.cpp
    src/md5.cpp
    src/regex.cpp
    src/sha1.cpp
    src/sha256.cpp
    src/sha512.cpp
    src/uuid.cpp
)

target_include_directories(${TARGET_NAME} PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/include>
    $<BUILD_INTERFACE:${IKIZAMA_GENERATED_INCLUDE}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
find_package(Threads REQUIRED)
target_link_libraries(${TARGET_NAME} PUBLIC
    ikizama::dep::magic_enum
    ikizama::dep::icu::i18n
    ikizama::dep::icu::uc
    ikizama::dep::icu::data
    ikizama::dep::icu::io
    # T77: platform::Thread.
    Threads::Threads
)

if (IKIZAMA_PLATFORM_WIN32)
    # CommandLineToArgvW and BCryptGenRandom (platform.cpp).
    target_link_libraries(${TARGET_NAME} PUBLIC shell32 bcrypt)
endif()
