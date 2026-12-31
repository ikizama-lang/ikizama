IKIZAMA_FUN_DECLARE_TARGET_LIBRARY(vm STATIC)

if (NOT ${TARGET_DECLARED})
    return()
endif()

target_sources(${TARGET_NAME} PRIVATE
    include/ikizama/core/vm/diagnostics.h
    include/ikizama/core/vm/heap.h
    include/ikizama/core/vm/linker.h
    include/ikizama/core/vm/profile.h
    include/ikizama/core/vm/valuestack.h
    include/ikizama/core/vm/virtualmachine.h
    include/ikizama/core/vm/virtualmachineexception.h
    src/diagnostics.cpp
    src/heap.cpp
    src/linker.cpp
    src/profile.cpp
    src/profiler.cpp
    src/profiler.h
    src/virtualmachine.cpp
    src/arithmetic.h
    src/vmsupport.h
    src/execution.cpp
    src/nativevalues.cpp
    src/generators.cpp
    src/errors.cpp
    src/stackprofile.cpp
    src/debugging.cpp
    src/runtimetypes.cpp
    src/texts.cpp
    src/containers.cpp
    src/values.cpp
)

target_include_directories(${TARGET_NAME} PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_link_libraries(${TARGET_NAME} PUBLIC
    ikizama::common
    ikizama::dep::magic_enum
)

# T53: GCC merges the identical ends of the handlers of the interpreter (the jump to the next instruction) into one
# block: the handlers then share one indirect jump, which the processor predicts worse (+12% on the bare loops once the
# loop had two instances, the ordinary one and the one of the debugger). Each handler keeps its own jump.
# T93: with a third instance (the profiler) the ordinary one moved in memory and lost 8% on some benchmarks without a
# change of its code: the functions and the targets of the jumps are aligned, so that a change elsewhere does not move them.
if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    # T92: also the files of the operations that the loop calls, compiled as when they were with it.
    set_source_files_properties(
        src/virtualmachine.cpp
        src/containers.cpp
        src/execution.cpp
        src/generators.cpp
        src/runtimetypes.cpp
        src/texts.cpp
        src/values.cpp
        PROPERTIES
            COMPILE_OPTIONS "-fno-crossjumping;-fno-tree-tail-merge;-falign-functions=64;-falign-jumps=32")
endif()
