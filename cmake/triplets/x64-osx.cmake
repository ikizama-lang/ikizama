# The triplet x64-osx of vcpkg, with two options of CMake more (T96). On a Mac with an Intel processor Homebrew is in
# /usr/local, where the tools look by themselves: SDL_image was compiled with the jpeglib.h of there (version 80) and linked
# to the libjpeg of vcpkg (version 62), which then refused every JPEG. The libraries are built with what vcpkg has, only.
# (On Apple silicon Homebrew is in /opt/homebrew, where nothing looks.)
set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)

set(VCPKG_CMAKE_SYSTEM_NAME Darwin)
set(VCPKG_OSX_ARCHITECTURES x86_64)

# CMAKE_IGNORE_PREFIX_PATH: find_package() and the like do not look there.
# CMAKE_NO_SYSTEM_FROM_IMPORTED: the headers of the libraries found are given with -I, not with -isystem, which comes after
# the folders of the variable CPATH, where the compiler of Apple (/usr/bin/cc) can have /usr/local/include.
set(VCPKG_CMAKE_CONFIGURE_OPTIONS
    -DCMAKE_IGNORE_PREFIX_PATH=/usr/local
    -DCMAKE_NO_SYSTEM_FROM_IMPORTED=ON)
