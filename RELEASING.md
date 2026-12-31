# Branches, versions and releases

How the repository is kept. Who only wants to send a change needs [CONTRIBUTING.md](CONTRIBUTING.md).

## Branches

- `main` is the only branch that lasts, and it can always be released: a change gets there when the CI is green.
- A change is made on a short branch and merged with a pull request, as **one commit** (squash), whose title says what it does.
- There are no branches for the versions. If one day a published version needs a correction while `main` already has what the
  next one changes, the branch `release/<major>.<minor>` starts from its tag, and the correction is made on `main` first.

## Versions

One number, `major.minor.patch`, for the language, the tools, the C++ API, the GUI library and the extension of VS Code. It is
written in `project(VERSION)` of [ikizama/CMakeLists.txt](ikizama/CMakeLists.txt); the extension repeats it in its `package.json` and
`package-lock.json`, and a test compares them.

- **0.9.x**: corrections, and additions that break nothing.
- **0.10, 0.11, ...**: when something must change in an incompatible way, with what to write instead under "Incompatible" in the
  changelog.
- **1.0**: when the applications written with the 0.9 have not asked for incompatible changes for some time. From there on
  [compatibility.md](ikizama/docs/compatibility.md) holds.

There are no fixed dates: a patch comes out when it has a correction worth having.

## Making a release

1. In a pull request: the new version in the three files above; in [ikizama/CHANGELOG.md](ikizama/CHANGELOG.md) what is under
   "Unreleased" moves under `## <version> — <year>-<month>-<day>`, and the
   [changelog of the extension](ikizama/editors/vscode/CHANGELOG.md) gets its section; the tests that contain the version are written
   again (`IKIZAMA_BLESS=1 ctest --preset linux-gcc-debug -R <the ones that fail>`). `python3 tools/releasenotes.py --check` says if
   something is missing.
2. After the merge, with the CI of `main` green:

   ```
   git switch main && git pull
   git tag -a v0.9.0 -m "Ikizama 0.9.0"
   git push origin v0.9.0
   ```

3. The workflow [release.yml](.github/workflows/release.yml) checks the tag, runs the whole CI again on that commit and prepares a
   **draft** of the release: the section of the changelog, the archives of the tools and the extension of VS Code for the five
   platforms, `SHA256SUMS`, and an attestation of where they were built. Who downloads a package checks it with
   `gh attestation verify <file> -R ikizama-lang/ikizama`.
4. Read the draft on GitHub, try an archive, publish it.

If the workflow fails, nothing was published: delete the tag (`git push origin :v0.9.0`, `git tag -d v0.9.0`), correct on `main` and
start again. The tag of a **published** release never moves: what is wrong is corrected by the next patch.

The archives have `ikizama-gui` too, with the documentation and the examples ([package-tools.cmake](ikizama/cmake/package-tools.cmake)). An
application with windows cannot be packaged as a program of its own yet, and the executables are not signed (U33 of the
[plan of the GUI](docs/GUI-PLAN.md)). When the version of AccessKit changes, `gui/tools/accesskit_licenses.py` writes the
licenses of what is inside it again.
The extension is not on the Marketplace nor on Open VSX yet: it is installed from the file `.vsix` of the release.

## Settings of the repository on GitHub

They are not in the files, so they are written here:

- **Rules of `main`**: changes only by pull request, with the CI green; no forced push, no deletion. **Rules of the tags `v*`**: no
  forced push; who maintains the project can delete one.
- **Pull requests**: only squash merging; the branch is deleted after the merge.
- **Actions**: read-only token by default (the workflows ask for more where they need it); approval for the first contribution of a
  person.
- **Security**: private vulnerability reporting ([SECURITY.md](SECURITY.md) sends there), secret scanning with the protection of the
  pushes, Dependabot alerts and security updates: all on. They do not see the C++ libraries of [vcpkg.json](vcpkg.json): before a
  release somebody looks at whether those that read the files of others (images, fonts, SVG, ICU) have a correction to take.
- **Account and organization**: two-factor authentication required.
