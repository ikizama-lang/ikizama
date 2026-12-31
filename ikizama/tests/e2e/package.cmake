# T77b: the packages, from the project projects/uses: an executable, extracted elsewhere and run without the tools; the
# sources of projects/chain, whose library another project builds. Variables:
#   TOOL       ikizama-build
#   RUNTIME    the virtual machine
#   WORKDIR    the folder with the projects
cmake_minimum_required(VERSION 3.20)

set(ENV{NO_COLOR} 1)
unset(ENV{IKIZAMA_BLESS})
set(folder ${WORKDIR}/packages)
file(REMOVE_RECURSE ${folder})
file(MAKE_DIRECTORY ${folder})

# run(<exit code> <folder> <command>...): the output in `out`, the errors in `err`.
function(run expected directory)
    execute_process(COMMAND ${ARGN} WORKING_DIRECTORY ${directory} RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if (NOT code STREQUAL expected)
        message(FATAL_ERROR "exit code ${code}, expected ${expected}: ${ARGN}\n--- stdout\n${out}\n--- stderr\n${err}")
    endif()
    string(REPLACE "\r\n" "\n" out "${out}")
    set(out "${out}" PARENT_SCOPE)
    set(err "${err}" PARENT_SCOPE)
endfunction()

# extract(<project> <variable>): the only package of a project; the folder in it.
function(extract project variable)
    file(GLOB archives ${WORKDIR}/projects/${project}/build/package/*)
    list(LENGTH archives count)
    if (NOT count EQUAL 1)
        message(FATAL_ERROR "one package expected: ${archives}")
    endif()
    file(ARCHIVE_EXTRACT INPUT ${archives} DESTINATION ${folder}/${project})
    file(GLOB found ${folder}/${project}/*)
    set(${variable} ${found} PARENT_SCOPE)
endfunction()

# The executable: its libraries inside it, its permission, its arguments (also the ones that look like options).
run(0 ${WORKDIR}/projects/uses ${TOOL} package --allow-read=data --runtime ${RUNTIME})
if (NOT err MATCHES "packaged build/package/uses-0\\.1\\.0-[a-z]+-[a-z0-9]+\\.(tar\\.gz|zip) \\(--allow-read=data\\)")
    message(FATAL_ERROR "unexpected messages:\n${err}")
endif()
extract(uses package)
file(GLOB program ${package}/uses ${package}/uses.exe)
run(0 ${package} ${program} --version a)
if (NOT out STREQUAL "<12>\n--version,a\nciao\n")
    message(FATAL_ERROR "unexpected output:\n${out}")
endif()
# The permission is of the folder where it runs; os::exit gives the exit code.
run(3 ${folder} ${program})
if (NOT out MATCHES "E0521")
    message(FATAL_ERROR "unexpected output:\n${out}")
endif()

# The sources of a library, built by a project that has only them.
file(COPY ${WORKDIR}/projects/chain DESTINATION ${folder}/sources PATTERN build EXCLUDE)
file(REMOVE_RECURSE ${WORKDIR}/projects/packed)
file(RENAME ${folder}/sources/chain ${WORKDIR}/projects/packed)
run(0 ${WORKDIR}/projects/packed ${TOOL} package text)
extract(packed sources)
file(WRITE ${folder}/user/project.iki "import build;\nconst text = build::path(\"../packed/chain-0.2.0\").library(\"text\");\n"
    "build::project(name: \"user\", targets: [build::executable(name: \"user\", main: \"main.iki\", libraries: [text])]);\n")
file(WRITE ${folder}/user/main.iki "import io;\nimport text;\nio::print(text::show(6));\n")
run(0 ${folder}/user ${TOOL} run)
if (NOT out STREQUAL "<16>")
    message(FATAL_ERROR "unexpected output:\n${out}")
endif()
