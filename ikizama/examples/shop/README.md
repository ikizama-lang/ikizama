# Shop: an example project

A tiny shop in three modules, written to show most of the language in one program:

| File | What it shows |
|---|---|
| `main.iki` | `import` (with and without `as`), qualified names across modules (`money::tax::withVat`), `const`/`var`, functions as values (`(int) -> int`, `() -> none`), recursion, `for`/`while`, `elif`, `and`/`or` with short-circuit, `break`/`continue`, labeled loops (`@coffees:` and `continue @coffees`), the `else` of loops |
| `inventory.iki` | closures that keep their own state (`makeProduct`), the exported state of a module (`operations`), a module importing another one |
| `lib/money.iki` | `export` of constants, functions and a whole namespace (`tax`), integer arithmetic |
| `lib/report.iki` | helpers that take a function as a parameter |
| `tests.iki` | tests (`#[test]` functions with `assert`, a snapshot kept in `tests.snapshots/`), run by `ikizama-dev test examples/shop/tests.iki` |

Run it in memory:

```
ikizama-dev run examples/shop/main.iki
```

or compile it into one `.ikb` file and run that (the runtime errors show the code of every module):

```
ikizamac examples/shop/main.iki
ikizama examples/shop/main.ikb
```

Every module runs once, before the modules that import it: `inventory module ready` is printed first.

Its tests run with the test runner, which prints what passed and what failed (`--format=json` for the tools):

```
ikizama-dev test examples/shop/tests.iki
```
