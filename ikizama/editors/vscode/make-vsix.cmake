# Packs the extension into a .vsix file without vsce (a .vsix is a zip with a manifest). npm installs the dependencies
# of the extension (the LSP client, T54a) in the package, from package-lock.json:
#
#   cmake -P ikizama/editors/vscode/make-vsix.cmake [-DOUTPUT=<file.vsix>] [-DNPM=<npm>]
#         [-DPLATFORM=<platform> -DTOOL=<ikizama-dev> [-DLIBRARIES=<file>;...] [-DLICENSES=<file>;...]]
#   code --install-extension ikizama-<version>.vsix
#
# Default output: ikizama-<version>.vsix in the current directory (ikizama-<platform>-<version>.vsix with PLATFORM).
#
# T54: a package for one platform (PLATFORM: a target of VS Code, win32-x64, linux-x64, linux-arm64, darwin-x64,
# darwin-arm64) carries the tools: TOOL is the ikizama-dev of a Release build of that platform (stripped), which is also
# the language server, the debug adapter and the compiler (`ikizama-dev lsp|dap|compile`); it goes into bin/, with the
# shared libraries that it needs next to it (LIBRARIES: the ICU DLLs of Windows, where vcpkg links ICU dynamically). LICENSES:
# the licenses of the libraries linked into it (the `copyright` files of the vcpkg ports), into bin/licenses/ as
# <port>.txt (the name of the directory of the file). Without PLATFORM: one package for every platform, the tools from
# the settings or the PATH.

cmake_minimum_required(VERSION 3.21)

set(source "${CMAKE_CURRENT_LIST_DIR}")
file(READ "${source}/package.json" manifest)
string(JSON name GET "${manifest}" name)
string(JSON publisher GET "${manifest}" publisher)
string(JSON version GET "${manifest}" version)
string(JSON display GET "${manifest}" displayName)
string(JSON description GET "${manifest}" description)
string(JSON engine GET "${manifest}" engines vscode)
set(targets win32-x64 win32-arm64 linux-x64 linux-arm64 linux-armhf alpine-x64 alpine-arm64 darwin-x64 darwin-arm64)
if (PLATFORM)
    if (NOT PLATFORM IN_LIST targets)
        message(FATAL_ERROR "unknown PLATFORM '${PLATFORM}': one of ${targets}")
    endif()
    if (NOT TOOL OR NOT EXISTS "${TOOL}")
        message(FATAL_ERROR "PLATFORM needs TOOL, the ikizama-dev executable of that platform")
    endif()
    set(platform_attribute " TargetPlatform=\"${PLATFORM}\"")
    set(output_name "${name}-${PLATFORM}-${version}.vsix")
else()
    if (TOOL)
        message(FATAL_ERROR "TOOL needs PLATFORM, the platform of the package")
    endif()
    set(platform_attribute "")
    set(output_name "${name}-${version}.vsix")
endif()
if (NOT OUTPUT)
    set(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${output_name}")
endif()
get_filename_component(OUTPUT "${OUTPUT}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_BINARY_DIR}")

string(RANDOM LENGTH 8 suffix)
set(stage "${CMAKE_CURRENT_BINARY_DIR}/.vsix-${suffix}")
file(REMOVE_RECURSE "${stage}")
file(MAKE_DIRECTORY "${stage}/extension")
file(COPY "${source}/package.json"
          "${source}/extension.js"
          "${source}/preview.js"
          "${source}/designer.js"
          "${source}/projects.js"
          "${source}/mcp.js"
          "${source}/profile.js"
          "${source}/profilepanel.js"
          "${source}/media"
          "${source}/language-configuration.json"
          "${source}/README.md"
          "${source}/syntaxes"
          "${source}/snippets"
          "${source}/icons"
     DESTINATION "${stage}/extension")
file(COPY "${source}/../../../LICENSE" "${source}/../../../NOTICE" DESTINATION "${stage}/extension")
if (EXISTS "${source}/CHANGELOG.md")
    file(COPY "${source}/CHANGELOG.md" DESTINATION "${stage}/extension")
endif()

# T54: the tool of the platform, executable, and the licenses of what it links.
if (PLATFORM)
    get_filename_component(tool_name "${TOOL}" NAME)
    if (PLATFORM MATCHES "^win32-" AND NOT tool_name MATCHES "\\.exe$")
        message(FATAL_ERROR "the tool of ${PLATFORM} is an .exe: ${TOOL}")
    endif()
    file(COPY "${TOOL}" DESTINATION "${stage}/extension/bin"
         FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
    foreach (library ${LIBRARIES})
        if (NOT EXISTS "${library}")
            message(FATAL_ERROR "library not found: ${library}")
        endif()
        file(COPY "${library}" DESTINATION "${stage}/extension/bin"
             FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
    endforeach()
    foreach (license ${LICENSES})
        if (NOT EXISTS "${license}")
            message(FATAL_ERROR "license not found: ${license}")
        endif()
        get_filename_component(port "${license}" DIRECTORY)
        get_filename_component(port "${port}" NAME)
        configure_file("${license}" "${stage}/extension/bin/licenses/${port}.txt" COPYONLY)
    endforeach()
endif()

# The dependencies (not the ones of the tests).
file(COPY "${source}/package-lock.json" DESTINATION "${stage}/extension")
if (NOT NPM)
    # On Windows `npm`, without an extension, is there too: a script for a shell, which CMake cannot start.
    if (CMAKE_HOST_WIN32)
        find_program(NPM NAMES npm.cmd)
    else()
        find_program(NPM NAMES npm)
    endif()
endif()
if (NOT NPM)
    file(REMOVE_RECURSE "${stage}")
    message(FATAL_ERROR "npm not found (Node.js is needed for the dependencies of the extension); or pass -DNPM=<npm>")
endif()
execute_process(COMMAND "${NPM}" ci --omit=dev --ignore-scripts --no-audit --no-fund
                WORKING_DIRECTORY "${stage}/extension"
                RESULT_VARIABLE result)
if (NOT result EQUAL 0)
    file(REMOVE_RECURSE "${stage}")
    message(FATAL_ERROR "npm ci failed")
endif()
file(REMOVE "${stage}/extension/package-lock.json")

# The content type of every extension of the files (the package must declare all of them).
file(GLOB_RECURSE files RELATIVE "${stage}/extension" "${stage}/extension/*")
set(types "<Default Extension=\".vsixmanifest\" ContentType=\"text/xml\" />")
set(seen "")
foreach (file ${files})
    get_filename_component(file_name "${file}" NAME)
    string(FIND "${file_name}" "." dot REVERSE)
    if (dot LESS_EQUAL 0)
        continue()
    endif()
    string(SUBSTRING "${file_name}" ${dot} -1 extension)
    string(TOLOWER "${extension}" extension)
    if (extension IN_LIST seen)
        continue()
    endif()
    list(APPEND seen "${extension}")
    if (extension STREQUAL ".json")
        set(type "application/json")
    elseif (extension STREQUAL ".js" OR extension STREQUAL ".cjs" OR extension STREQUAL ".mjs")
        set(type "application/javascript")
    elseif (extension STREQUAL ".md")
        set(type "text/markdown")
    elseif (extension STREQUAL ".svg")
        set(type "image/svg+xml")
    elseif (extension STREQUAL ".txt")
        set(type "text/plain")
    else()
        set(type "application/octet-stream")
    endif()
    string(APPEND types "<Default Extension=\"${extension}\" ContentType=\"${type}\" />")
endforeach()

file(WRITE "${stage}/extension.vsixmanifest" "<?xml version=\"1.0\" encoding=\"utf-8\"?>
<PackageManifest Version=\"2.0.0\" xmlns=\"http://schemas.microsoft.com/developer/vsx-schema/2011\" xmlns:d=\"http://schemas.microsoft.com/developer/vsx-schema-design/2011\">
  <Metadata>
    <Identity Language=\"en-US\" Id=\"${name}\" Version=\"${version}\" Publisher=\"${publisher}\"${platform_attribute} />
    <DisplayName>${display}</DisplayName>
    <Description xml:space=\"preserve\">${description}</Description>
    <Categories>Programming Languages,Debuggers,Formatters,Testing,Snippets</Categories>
    <Properties>
      <Property Id=\"Microsoft.VisualStudio.Code.Engine\" Value=\"${engine}\" />
      <Property Id=\"Microsoft.VisualStudio.Code.ExtensionKind\" Value=\"workspace\" />
    </Properties>
    <License>extension/LICENSE</License>
  </Metadata>
  <Installation>
    <InstallationTarget Id=\"Microsoft.VisualStudio.Code\" />
  </Installation>
  <Dependencies />
  <Assets>
    <Asset Type=\"Microsoft.VisualStudio.Code.Manifest\" Path=\"extension/package.json\" Addressable=\"true\" />
    <Asset Type=\"Microsoft.VisualStudio.Services.Content.Details\" Path=\"extension/README.md\" Addressable=\"true\" />
    <Asset Type=\"Microsoft.VisualStudio.Services.Content.License\" Path=\"extension/LICENSE\" Addressable=\"true\" />
  </Assets>
</PackageManifest>
")
file(WRITE "${stage}/[Content_Types].xml" "<?xml version=\"1.0\" encoding=\"utf-8\"?>
<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">${types}<Default Extension=\"\" ContentType=\"application/octet-stream\" /></Types>
")

file(REMOVE "${OUTPUT}")
execute_process(COMMAND "${CMAKE_COMMAND}" -E tar cf "${OUTPUT}" --format=zip
                        "[Content_Types].xml" extension.vsixmanifest extension
                WORKING_DIRECTORY "${stage}"
                RESULT_VARIABLE result)
file(REMOVE_RECURSE "${stage}")
if (NOT result EQUAL 0)
    message(FATAL_ERROR "cannot create ${OUTPUT}")
endif()
message(STATUS "Created ${OUTPUT}")
