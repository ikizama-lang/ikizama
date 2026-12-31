# Security

Report a security problem **privately**, with
[Report a vulnerability](https://github.com/ikizama-lang/ikizama/security/advisories/new), not in an issue. Write what an attacker
can do, the program or the file that shows it, and the version (`ikizama-dev --version`).

These are security problems:

- a program that does what its [permissions](ikizama/docs/tools.md#permissions) do not allow;
- a `.ikb` or `.ikl` file, also one made on purpose, that makes the virtual machine read or write memory that is not its own;
- a source file that does the same to the compiler or to the language server;
- a project file or a dependency that reaches files, the network or another program while the project is only opened or read.

A wrong error message, a crash that touches no memory of others or a program that never ends are not: they are bugs, and an
issue is the place for them.

The packages of a [release](https://github.com/ikizama-lang/ikizama/releases) are attested: `gh attestation verify <file> -R ikizama-lang/ikizama`
tells whether the CI of this repository built them.

Corrections are made for the **last version published**: until the 1.0 there are no older versions kept up to date.
