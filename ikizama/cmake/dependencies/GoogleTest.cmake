include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/03597a01ee50ed33e9dfd640b249b4be3799d395.zip
)

# For Windows: Prevent overriding the parent project's compiler/linker settings
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
# `cmake --install` installs only the Ikizama executables (T20).
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_library(ikizama::dep::gtest ALIAS gtest)
add_library(ikizama::dep::gtest_main ALIAS gtest_main)
add_library(ikizama::dep::gmock ALIAS gmock)
add_library(ikizama::dep::gmock_main ALIAS gmock_main)
