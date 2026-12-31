#!/usr/bin/env bash
# Builds the tools in Release, installs them and installs the VS Code extension from this checkout:
#
#   ikizama/editors/vscode/install-local.sh [--preset <preset>] [--prefix <dir>] [--no-build]
#
# 1. builds the preset (default linux-gcc-release; configured first when its build directory is missing);
# 2. installs ikizamac, ikizama, ikizama-dev, ikizama-lsp, ikizama-dap, ikizama-mcp, ... stripped, into the prefix (default
# out/install:
#    bin/ is out/install/bin, for the terminal);
# 3. packs the release package of this platform (T54: ikizama-dev bundled in it, which is also the language server,
#    the debugger and the compiler) into out/ikizama-<platform>.vsix (make-vsix.cmake, needs npm) and installs it with
#    `code`. The extension then needs no setting: leave `ikizama.toolsPath` empty (a value there wins over the bundled
#    tool).
#
# Reload the VS Code window afterwards (Developer: Reload Window).

set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
preset="linux-gcc-release"
prefix="$root/out/install"
build=1

while [[ $# -gt 0 ]]; do
    case "$1" in
        --preset) preset="$2"; shift 2 ;;
        --prefix) prefix="$(realpath -m "$2")"; shift 2 ;;
        --no-build) build=0; shift ;;
        -h|--help) sed -n '2,15p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "unknown option: $1 (see --help)" >&2; exit 2 ;;
    esac
done

for tool in cmake npm code; do
    if ! command -v "$tool" > /dev/null; then
        echo "error: \`$tool\` not found in the PATH" >&2
        exit 1
    fi
done

cd "$root"
builddir="out/build/$preset"

if [[ $build -eq 1 ]]; then
    if [[ ! -d "$builddir" ]]; then
        echo "== configure $preset"
        cmake --preset "$preset"
    fi
    echo "== build $preset"
    cmake --build --preset "$preset"
fi

echo "== install into $prefix"
cmake --install "$builddir" --prefix "$prefix" --strip

# The target of VS Code for this machine, and the vcpkg triplet whose licenses go into the package.
case "$(uname -s)-$(uname -m)" in
    Linux-x86_64) platform=linux-x64; triplet=x64-linux ;;
    Linux-aarch64) platform=linux-arm64; triplet=arm64-linux ;;
    Darwin-x86_64) platform=darwin-x64; triplet=x64-osx ;;
    Darwin-arm64) platform=darwin-arm64; triplet=arm64-osx ;;
    *) echo "error: no VS Code package for $(uname -s)-$(uname -m)" >&2; exit 1 ;;
esac
share="$builddir/vcpkg_installed/$triplet/share"
vsix="$root/out/ikizama-$platform.vsix"

echo "== pack the extension ($platform)"
cmake -DPLATFORM="$platform" -DTOOL="$prefix/bin/ikizama-dev" \
      -DLICENSES="$share/icu/copyright;$share/magic-enum/copyright" \
      -DOUTPUT="$vsix" -P ikizama/editors/vscode/make-vsix.cmake

echo "== install the extension"
code --install-extension "$vsix" --force

echo
echo "Done: tools in $prefix/bin, extension $vsix installed with its tools. Reload the VS Code window to use it."
