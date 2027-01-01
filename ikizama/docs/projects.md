# Projects

A project is a folder with a file `project.iki` that declares what is made from its sources: **libraries**,
**executables** and **tests**. `ikizama-build` compiles them in the order of their dependencies, only when something
changed, and runs them.

```
$ ikizama-build init hello      # creates a project
$ cd hello
$ ikizama-build run             # compiles what changed, then runs the program
hello, world
$ ikizama-build test            # runs its tests
```

## The project file

The project file is written in Ikizama, with the module `build`:

```
import build;

const geometry = build::library(name: "geometry", version: "1.0.0", sources: build::files("geometry/**/*.iki"));

const shapes = build::executable(name: "shapes", main: "main.iki", libraries: [geometry]);

const tests = build::test(name: "tests", sources: build::files("tests/*.iki"), libraries: [geometry]);

build::project(name: "shapes", version: "0.1.0", targets: [geometry, shapes, tests]);
```

It **declares** the targets; `ikizama-build` does the work. A wrong name or a wrong type is an error of the compiler, with
its position. Being a program, it can compute: a function that makes similar targets, a loop over the files of a folder:

```
import build;
import strings;

const targets : list<build::Target> = [];

for (file in build::files("samples/*.iki")) {
    const name = file.split("/")[1].replace(".iki", "");
    targets.push(build::executable(name: name, main: file));
}

build::project(name: "samples", targets: targets);
```

It runs in a sandbox: it can import `build`, `math` and `strings` (and files of its own), not `io`, `fs`, `os` nor `time`,
and it has a limit of steps and of memory. So its result depends only on the file, on the names of the files of the
project and on the project files of its [dependencies](#dependencies), which run in the same sandbox: reading a project is
always safe. `import build;` exists only in a project file: elsewhere it is an unknown
library (E0214).

### The module `build`

| Function | |
|---|---|
| `library(name, sources, version = "0.0.0", libraries = none) -> build::Library` | a [compiled library](libraries.md), written in `build/lib/<name>.ikl`. The targets that list it in their `libraries` import it with `import <name>;`, so the name is written like a variable and is not the one of a module of the standard library. Its `sources` (`list<string>`) are **one module**: they see each other's names without importing each other, and they run in the order of the list |
| `executable(name, main, libraries = none) -> build::Executable` | a program, written in `build/bin/<name>.ikb`, from its main file; the files that it imports (`import "util/geo.iki";`) are found by the compiler and are not listed |
| `test(name, sources, libraries = none) -> build::Test` | the `#[test]` functions of some files, each one a program, as for `ikizama-dev test`; nothing is written |
| `project(name, targets, version = "0.0.0", files = none)` | declares the project, once (E0802, E0803). The libraries that the targets use are targets too, also when they are not listed. `files` (`list<string>`) are put in its [packages](#packages) besides what the targets need: data, images |
| `path(path, version = none) -> build::Dependency` | another project, in a folder of this machine: [below](#dependencies) |
| `git(url, tag, version, branch, commit) -> build::Dependency` | another project, in a git repository: [below](#dependencies) |
| `files(pattern, exclude = none) -> list<string>` | the files of the project that match a pattern, sorted in the same way on every platform: `*` is any characters of a name, `?` one character, `**` any number of folders (also none). The hidden files and folders (`.git`) and the folder `build` are left out |

`build::Library`, `build::Executable` and `build::Test` are `build::Target`s, with the read-only property `name`.
`libraries` is a `list<build::Library>`.

The paths are relative to the folder of the project file and written with `/`; they stay inside it (E0800). The names of
the targets are all different (E0801); the ones of executables and tests are made of letters, digits, `_` and `-`.

### Libraries that use libraries

A target sees the libraries it lists and the ones that they use. Importing another library of the project is an error
(E0223) that says to list it, so the project file always tells the whole order. A target is made with libraries that
already exist, so a cycle cannot be written.

The libraries that are not of the project (`import controls;`) are looked for in `--lib-path`, `IKIZAMA_PATH` and
`lib/ikizama` of the installation, as [ikizamac](tools.md) does, but not next to the main file.

## Dependencies

A project can use the libraries of other projects:

```
import build;

const geometry = build::path("../geometry");
const shapes = build::git("https://example.com/shapes.git", version: ">=1.2, <2");

const app = build::executable(
    name: "app", main: "main.iki", libraries: [geometry.library("geometry"), shapes.library("shapes")]);

build::project(name: "app", version: "0.1.0", targets: [app]);
```

`library(name)` gives a library that the other project declares; `name` and `version` are the ones of the project. The
library is compiled with the targets of this project, in this folder `build`, from its sources; nothing is written in the
folder of the other project. Its executables and tests are not targets here.

- **`build::path(path)`**: a project of this machine, relative to the folder of the project file (`../geometry`). Its
  changes are seen by the next build. `version` is a range that its version must be in.
- **`build::git(url, ...)`**: the project at the root of a git repository, with exactly one of
  - `version: ">=1.2, <2"`: the highest tag that is a version in the range (`v1.4.0` or `1.4.0`);
  - `tag: "v1.4.0"`, `branch: "main"`;
  - `commit: "..."`, all its characters.

  The command `git` must be installed: it downloads the repository, with the credentials it already has. The URL is
  `https://`, `ssh://`, `file://` (also `http://` and `git://`) or `user@host:path`, without a password. Submodules and
  Git LFS files are not downloaded. The warnings of its sources are not shown.

A dependency can have dependencies of its own; a project inside a repository uses only the projects of the same
repository (`build::path`) or of others (`build::git`). Two projects cannot use each other (E0804).

### Versions

The versions are the ones of [semver.org](https://semver.org). A range is a list of conditions separated by commas, all of
them true, each one with `>=`, `>`, `<=`, `<` or `=`; the missing numbers are 0 (`>=1.2` is `>=1.2.0`). A pre-release
(`2.0.0-beta`) is chosen only by a range that names one of the same version (`>=2.0.0-beta`).

There is **one version** of a repository for the whole project: when several projects ask for it, the highest version that
all of them accept. When there is none, the error says who asks for what (E0805). Two libraries with the same name, from
different projects, are an error too (E0801): `import` has only the name.

### The lock file

`project.lock`, beside the project file, keeps what was chosen of each repository: the tag or the branch, the commit and
the fingerprint of its files. It is written by `ikizama-build` and kept in git with the project: everybody builds the same
commits, whatever is tagged later or moved. It is not edited by hand.

- A choice stays until the project file asks for something else, or until `ikizama-build update` (all of them) or
  `ikizama-build update shapes` (by the name of the project).
- After a merge with conflicts in it, `ikizama-build update` writes it again.
- The lock file of a dependency does not count: only the one of the project that is built.

What is downloaded is kept in a cache, shared by the projects of the user: `IKIZAMA_CACHE`, by default
`~/.cache/ikizama` (`~/Library/Caches/Ikizama` on macOS, `%LOCALAPPDATA%\Ikizama\cache` on Windows). It can be removed at
any time. A build whose commits are in the cache does not use the network.

## Packages

`ikizama-build package` makes an archive in `build/package`: `.zip` on Windows, `.tar.gz` elsewhere. There is no
central registry of packages.

### An executable

```
$ ikizama-build package shapes --allow-read=data
packaged build/package/shapes-0.1.0-linux-x64.tar.gz (--allow-read=data)
```

The archive has **one executable** to copy and run, without Ikizama installed: the VM with the program and the libraries it
imports at its end. Beside it, the `files` of the project, its `README`, `LICENSE` and `NOTICE` files and the licenses of
the VM; on Windows also the DLLs that the VM uses, which must stay beside the executable.

- Every argument of the command line is of the program (`os::args()`), also `--help`; the exit codes are the ones of
  [ikizama](tools.md#exit-codes).
- Its **permissions** are the ones given to `package`, none by default: who makes the package decides, who runs it cannot
  change them. A relative path is of the folder where the program is run, not of the one of the executable. A project
  file cannot grant them.
- The runtime errors tell the file and the line, without the code; `--no-debug-info` leaves them out.
- The package is for the platform where it is made. The VM is the `ikizama` beside `ikizama-build`; `--runtime <file>`
  gives another one, of the same version.
- On macOS the executable cannot be signed with `codesign`, because of what follows the VM: one downloaded with a browser
  is stopped by Gatekeeper until the user allows it.
- The programs that use native modules of an application (`import ui;`) cannot be packaged so.

### A library

The format of the `.ikl` files is not stable between versions, so a library is distributed as **sources**: `ikizama-build
package geometry` makes the package of its project (`<project>-<version>`), with the project file, the lock file, the
sources of all the targets with the files they import, the `files` of the project and the projects inside its folder that
it uses. A project outside its folder (`build::path("../other")`) cannot be packaged: use `build::git`. The files that a
program or a component only names in a string (an image) are listed in `files`.

Who uses it extracts it in a folder and writes `build::path("vendor/geometry-1.0.0")`.

## Commands

Every command finds the `project.iki` of the current folder or of the nearest folder above it (or `--project <path>`). The
options are in [tools.md](tools.md#ikizama-build).

| Command | |
|---|---|
| `ikizama-build build [targets...]` | compiles the targets given and the libraries they use; all of them without names |
| `ikizama-build run [target] [-- args...]` | compiles an executable and runs it in the current folder, with the arguments after `--` and the permissions given (`--allow-read`, ...); the name can be left out when the project has one executable |
| `ikizama-build test [targets...]` | compiles the libraries of the tests, then runs them |
| `ikizama-build package [targets...]` | makes the [packages](#packages): of the executables given, all of them without names; of the sources for a library, or when the project has no executables |
| `ikizama-build update [names...]` | chooses again the versions of the [dependencies](#dependencies) in git repositories and writes `project.lock` |
| `ikizama-build clean` | removes what the builds wrote: the other files of the folder `build` stay |
| `ikizama-build describe [--json]` | the targets, in the order of the builds |
| `ikizama-build init [folder]` | creates a project: `project.iki`, a program, a test, a `.gitignore`, and `AGENTS.md` (included by `CLAUDE.md`), which tells an AI assistant how to build and test it. The files that are already there are not touched |

What was done and the diagnostics go to stderr; stdout is of the programs run and of `describe`.

The outputs run without `ikizama-build` too: `ikizama --lib-path build/lib build/bin/shapes.ikb`.

### `describe --json`

One JSON object, for the tools that cannot run Ikizama:

```json
{"name":"shapes","version":"0.1.0","root":"/home/me/shapes","dependencies":[],"targets":[
  {"name":"geometry","kind":"library","version":"1.0.0","sources":["geometry/geometry.iki"],"libraries":[],
   "output":"build/lib/geometry.ikl"},
  {"name":"shapes","kind":"executable","sources":["main.iki"],"libraries":["geometry"],
   "output":"build/bin/shapes.ikb"},
  {"name":"tests","kind":"test","sources":["tests/shapes.iki"],"libraries":["geometry"],"output":null}
]}
```

The paths are relative to `root`; `libraries` are the ones that the target lists; every target comes after the ones it
uses. `dependencies` are the other projects: `name`, `version`, `source` (the path or the URL as it is declared), `root` and,
for a git repository, `reference` and `commit`; a target of one of them has a member `dependency`, its `source`, and its
`sources` are relative to its `root`. New members can be added.

## In the editor

The language server (`ikizama-lsp`), the debugger (`ikizama-dap`) and the VS Code extension know the projects: the
one of a file is the nearest `project.iki` above it.

- **The libraries come from their sources**: a file sees the libraries of its target without a build. Go to definition
  opens the source of a library, and a change of a library, also not saved, is seen at once by the files that use it;
  while the library has an error they go on with what it was. All the files of a library are compiled together, as in a
  build. A file that no target lists sees all the libraries of the project.
- **The project file** has completion, hover and errors, also the ones of its evaluation (E0800–E0806). It is read as it is
  in the editor; while it has an error, the project stays what it was. Nothing is ever downloaded: a project of a git
  repository that is not in the cache yet is an error (E0806) until `ikizama-build build` fetches it.
- **The debugger** takes the name of an executable, `"target": "app"`, instead of a program
  ([tools.md](tools.md#ikizama-dap)): it builds the libraries that it uses, then debugs it, with breakpoints in their
  sources too.
- **VS Code** has a task for each target (`build app`, `run app`, `test tests`), the executable to run and debug in the
  status bar, and `F5` on any file of the project; see the README of the extension.

## What is compiled again

A target is compiled again when one of its inputs is different from the last time:

- the text of its sources and of the files that they import (not their dates);
- the **interface** of the libraries of the project that it uses, also through other libraries: what they export, with the
  types, their classes and enums, their version. A change of the body of a function, of a private function or of a comment
  compiles only the library; the programs find the new code when they run;
- the files of the other compiled libraries that it imports;
- for a library of another project, its folder (another version is in another one);
- its declaration in the project file, the options (`-W`, `-A`, `--no-debug-info`), the declarations of `--natives`, the
  version of Ikizama;
- its output, when it was removed or changed.

These fingerprints are in `build/ikizama-build.json`, which can be removed at any time. The warnings of a target that is
up to date are shown again.

The targets that do not depend on each other are compiled at the same time (`--jobs`); the outputs and the messages are the
same as one at a time. When a target has errors, the ones that use it are skipped and the others are compiled.
