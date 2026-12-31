# Kakeibo

The showcase of Ikizama and of its GUI library: 家計簿, the ledger of a household. Entries that are searched, changed and
undone, budgets, charts, files, and a report on the terminal made of the same code. It starts with more than 100,000
entries: 26 years of a house shared by twelve people. Everything is in Ikizama, about 3,700 lines with the tests; there is
no C++.

![The overview, with a year of one person](../../tests/apps/kakeibo.snapshots/overview_light.png)

![All the years](../../tests/apps/kakeibo.snapshots/overview_all.png)

![All the expenses of the house](../../tests/apps/kakeibo.snapshots/entries_house.png)

## Running it

From the root of the repository, with `ikizama-gui` and `ikizama-dev` in the `PATH`:

```sh
ikizama-gui gui/examples/kakeibo/kakeibo.ikui              # the application
ikizama-gui --watch gui/examples/kakeibo/kakeibo.ikui      # it follows the files while they are edited
ikizama-gui --preview --component Budgets gui/examples/kakeibo/budgets.ikui

ikizama-dev run gui/examples/kakeibo/report.iki -- --sample --month 2026-11     # the report, without a window
ikizama-dev run gui/examples/kakeibo/report.iki -- --sample --query "category:food amount>30"

ikizama-dev test gui/examples/kakeibo/core/tests.iki       # the core
ikizama-gui test gui/tests/apps/kakeibo.iki                # the application, without opening windows
```

The first time it shows the sample ledger of the house. A large ledger is read a part at a time, by a generator that a
timer takes further between two frames: a bar shows how much of it is done. What is written is kept in the folder of the application, and
shown the next time; `--data-folder <folder>` uses another one. **File > Sample ledger** brings the house back, **Sample of
one year** is a single person in 2026, some hundreds of entries.

## What to try

- Click a month in the chart of the overview, then a part of the ring: its entries are searched.
- **Month**, **Year**, **5 years**, **All** at the top (Ctrl+1 to Ctrl+4) hold in every page: the sums, the entries listed
  and searched, the budgets (as many as the months). The arrows go by as much as is shown; a column of a chart opens its
  year, then its month. **Trends** compares with the same time before.
- In the entries write a search; it filters at each pause, and a search left half written keeps the last good result. In
  the house the notes say who: `aiko category:travel`.
- Select some rows, drag the badge of one of them onto a category at the side, then **Undo** in the bar at the bottom.
- Right-click a row. Drop a CSV file (`date,payee,amount`, and if there `category`, `note`) anywhere on the window.
- Lower a budget, then write an entry that passes it: the desktop shows a notification.
- **Settings** (Ctrl+,): dark, accent, density, all while the application runs.

## The search

| Written | Finds |
|---|---|
| `market`, `"studio kanda"` | the words in the payee or in the note |
| `category:food` | a category |
| `amount>50`, `amount<=9.99` | the size of the amount, spent or received |
| `month:2026-11`, `date>=2026-12-24` | when |
| `-market` | what is not like this |
| `a b`, `a or b`, `(a or b) c` | both, either, groups |

## Where things are

`core/` knows nothing of the window: the application and the report both import it.

| File | What it does | What it shows of the language |
|---|---|---|
| `core/money.iki`, `core/dates.iki` | amounts in cents, days and months | classes with operators and derived contracts (`equatable`, `ordered`, `key`) |
| `core/ledger.iki` | entries, changes and their inverses, JSON | enums with data, `match`, errors as values with `?` |
| `core/history.iki` | undo and redo | a generic class |
| `core/query.iki` | the search | a tokenizer as a generator, a parser, a recursive enum |
| `core/reports.iki` | sums, payments that come back, what is worth knowing | generic functions with constraints, closures, generators |
| `core/files.iki` | the ledger in its file, the changes as lines after it | `fs`, `json`, a last line cut short that does no harm |
| `core/csv.iki`, `core/sample.iki` | CSV, the sample ledger | generators, `math::Random` with a seed |
| `core/tests.iki` | the tests of the core | `#[test]`, `assert` |
| `report.iki` | the report on the terminal | `args`, exit codes, permissions |

| File | What it does | What it shows of the GUI library |
|---|---|---|
| `kakeibo.ikui` | the window, the sidebar, the actions | actions shared by menus, buttons and shortcuts; file dialogs, drops, notifications, a window that is remembered |
| `store.ikui` | the ledger shown, each change through one function | a model that the pages follow, a component without a look |
| `overview.ikui`, `trends.ikui`, `charts.ikui` | the time chosen, and how it changed; figures, ring, columns, lines | charts made of `ui::Path`, bindings, behaviors, springs |
| `entries.ikui` | table, search, selection | sorted and filtered models, a table that makes only the rows in sight, context menu, drag |
| `budgets.ikui` | a card for each budget | states and transitions, `#[container]` |
| `dialogs.ikui` | an entry, the settings | forms with their errors, a drawer, the theme changed while it runs, preferences kept with `#[derive(json)]` |

The tests are in [gui/tests/apps/kakeibo.iki](../../tests/apps/kakeibo.iki); a session driven from outside is in
[gui/tests/e2e/kakeibo.drive](../../tests/e2e/kakeibo.drive).

## With 100,000 entries

What makes it answer is in few places:

- The table makes only the rows in sight; its model is sorted once, by a number (`Date.index()`), and then filtered.
- A search starts at the first pause of the typing, and reads a text made ready in each entry (`Entry.words`).
- The sums read an index of the entries by month (`reports::Months`), which keeps the sums of each month
  and makes again only those that a change touches: a year, five or all are sums of months.
- A change is a line added to `ledger.json.changes`; the whole ledger (some 12 MB) is written only the first time, and when
  the lines are more than a thousand.
- Reading it, the days and the amounts already met are not read again (`Texts` in `core/ledger.iki`).

Measured once on a Linux PC, Release build, without drawing: the first start 0.56 s, a start that reads the file 1.8
s, another month or year about 70 ms, five years 0.15 s, all 0.2 to 0.3 s, a search about 90 ms, a new entry 30 ms
(0.8 s the first one, which writes the whole ledger), the table sorted by amount 0.1 s and by payee 0.3 s, all the
rows selected 0.1 s.

## Limits met while writing it

Of the language:

- There is no type for dates in the standard library, nor the local time zone: `core/dates.iki` has its own, in UTC.
- A `for` of a tree does not take a tuple apart (`place.0`), and `match` has no patterns for lists.
- A property with the name of an imported module hides the module inside the component: hence `store.ikui`, not
  `book.ikui`.

Of the GUI library:

- There are no charts among the controls: those here are drawn with `ui::Path`.
- `TabBar` with the focus takes Left and Right also with Alt: here a click does not give it the focus.
- An item takes the focus only once it is shown: after a change of page `focusSearch()` waits for a `ui::after(0, ...)`.
- A drop area over the whole window takes the context menus of what is under it: the pages are inside the area.
