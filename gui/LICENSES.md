# Third-party code and data

Everything the GUI library uses that is not written for it, with its license (protocol of the plan: an entry in the
same commit that adds it). The list of DU6 in [docs/GUI-PLAN.md](../docs/GUI-PLAN.md) is the only one allowed without
asking.

## Libraries linked into the GUI

| Library | Version | License | Since | Link |
|---------|---------|---------|-------|------|
| SDL3 | 3.4.10 | zlib | U01 | https://www.libsdl.org |
| SDL3_image | 3.4.4 | zlib | U01 | https://github.com/libsdl-org/SDL_image |
| libpng (through SDL3_image and FreeType) | 1.6.58 | libpng-2.0 | U01 | http://www.libpng.org |
| libjpeg-turbo (through SDL3_image) | 3.1.4.1 | IJG, BSD-3-Clause, zlib | U01 | https://libjpeg-turbo.org |
| libwebp (through SDL3_image; decided with the user, U05) | 1.6.0 | BSD-3-Clause | U05 | https://chromium.googlesource.com/webm/libwebp |
| zlib (through libpng and FreeType) | 1.3.2 | zlib | U01 | https://zlib.net |
| FreeType | 2.14.3 | FTL (FreeType License) | U01 | https://freetype.org |
| HarfBuzz | 14.2.0 | MIT-Modern-Variant | U01 | https://harfbuzz.github.io |
| lunasvg | 3.5.0 | MIT | U01 | https://github.com/sammycage/lunasvg |
| plutovg (through lunasvg) | 1.3.3 | MIT | U01 | https://github.com/sammycage/plutovg |
| ICU (through the language) | 78.3 | Unicode-3.0 | U01 | https://icu.unicode.org |
| magic_enum (through the language) | 0.9.8 | MIT | U01 | https://github.com/Neargye/magic_enum |
| AccessKit (accesskit-c, its prebuilt static library: gui/cmake/AccessKit.cmake) | 0.24.0 | MIT or Apache-2.0; the parts derived from Chromium BSD-3-Clause (`LICENSE.chromium`); the Rust crates inside it (its `Cargo.lock`: zbus, the `windows` and `objc2` crates, ...) MIT or Apache-2.0 | U28 | https://github.com/AccessKit/accesskit-c |

## Fonts

| Font | Version | License | Since | Where | Link |
|------|---------|---------|-------|-------|------|
| Inter (variable, regular and italic) | 4.1 | SIL OFL 1.1 (`assets/fonts/OFL-Inter.txt`) | U04 | embedded in the library | https://rsms.me/inter |
| Noto Sans Arabic (variable) | google/fonts, 2022 | SIL OFL 1.1 (`tests/fonts/OFL-NotoSansArabic.txt`) | U04 | tests only | https://github.com/notofonts/arabic |
| Noto Sans Hebrew (variable) | google/fonts, 2022 | SIL OFL 1.1 (`tests/fonts/OFL-NotoSansHebrew.txt`) | U04 | tests only | https://github.com/notofonts/hebrew |
| Noto Sans JP (variable) | google/fonts `7af0d90b` | SIL OFL 1.1 (`tests/fonts/OFL-NotoSansJP.txt`) | U04 | tests only | https://github.com/notofonts/noto-cjk |
| Noto Color Emoji | googlefonts/noto-emoji `1ffdd213` | SIL OFL 1.1 (`tests/fonts/OFL-NotoColorEmoji.txt`) | U04 | tests only | https://github.com/googlefonts/noto-emoji |

The OFL allows embedding the fonts in software and distributing them with it; they are not sold alone and keep their
names.

## Icons

| Icons | Version | License | Since | Where | Link |
|-------|---------|---------|-------|-------|------|
| Lucide, a subset (`tools/icons.txt`, written by `tools/icons.py` from the package `lucide-static`) | 1.92.0 | ISC; the icons derived from Feather MIT (`assets/icons/LICENSE`, the list of those icons inside) | U05 | embedded in the library | https://lucide.dev |

## Images of the tests

`tests/images/` (U05): drawn for the tests (`landscape.*`, `heart.png`, `frame.png` made with a script of Pillow, the SVG
written by hand); no third-party content.

On Linux, SDL3 loads the system libraries of the display (X11, Wayland, libdecor), of the input methods (D-Bus,
IBus, Fcitx) and Vulkan at run time; they are not distributed with the library. vcpkg builds dbus (and expat) for SDL3
only for the headers: they are not linked. U27: SDL3 loads libayatana-appindicator (or libappindicator) and GTK 3 for the
icons of the tray, and the library loads libdbus-1 itself for the notifications and the badge (`src/platform/desktop.cpp`,
without its headers); on Windows the notifications use C++/WinRT of the Windows SDK (`windowsapp.lib`), on macOS the
UserNotifications framework of the system.

## Development tools (not distributed)

| Tool | License | Since | Link |
|------|---------|-------|------|
| GoogleTest | BSD-3-Clause | U01 | https://github.com/google/googletest |
| SDL_shadercross (feature `shader-tools`: compiles `shaders/` into `shaders/compiled/`) | zlib | U03 | https://github.com/libsdl-org/SDL_shadercross |
| DirectX Shader Compiler (through SDL_shadercross) | Apache-2.0 WITH LLVM-exception, University of Illinois/NCSA | U03 | https://github.com/microsoft/DirectXShaderCompiler |
| SPIRV-Cross (through SDL_shadercross) | Apache-2.0 | U03 | https://github.com/KhronosGroup/SPIRV-Cross |

## Published algorithms (formulas written again, no code copied)

| Algorithm | Used in | Since | Reference |
|-----------|---------|-------|-----------|
| The signed distance to a rounded rectangle with a radius per corner (Inigo Quilez) | `shaders/box.frag.hlsl` | U03 | https://iquilezles.org/articles/distfunctions2d/ |
| The shadow of a blurred rounded rectangle, exact along one axis with the error function (Evan Wallace) | `shaders/box.frag.hlsl` | U03 | https://madebyevan.com/shaders/fast-rounded-rectangle-shadows/ |
| The OKLab color space (Björn Ottosson) | `src/render/batcher.cpp`, `shaders/box.frag.hlsl` | U03 | https://bottosson.github.io/posts/oklab/ |
| Interleaved gradient noise, to dither the gradients (Jorge Jimenez) | `shaders/box.frag.hlsl` | U03 | https://www.iryoku.com/next-generation-post-processing-in-call-of-duty-advanced-warfare/ |
| The kinsoku of JIS X 4051 (the characters that never start or end a line) | `src/text/linebreak.cpp` | U04 | https://www.w3.org/TR/jlreq/ |
| The easing curves: our implementation of the equations of Robert Penner (BSD-3-Clause), in the form of easings.net | `src/reactive/easing.cpp` | U15 | http://robertpenner.com/easing/ |
| The matching of the font weights of CSS Fonts 4 | `src/text/fontcollection.cpp` | U04 | https://www.w3.org/TR/css-fonts-4/#font-style-matching |
