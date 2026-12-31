kind: write
level: 3

Write a class `Sheet`, made with `Sheet()`, a small spreadsheet whose cells are named with a capital letter and a number from 1
(`A1`, `C12`):

- `set(cell : string, text : string)` writes a cell: a number (`"2.5"`), or a formula, `=` followed by terms separated by `+` or `-`,
  where a term is factors separated by `*` and a factor is a number, a cell or `SUM(A1:B3)`, the sum of the cells of a rectangle;
  there may be spaces between them. A formula may name cells that are written later;
- `value(cell : string) : real | error`: the value now, also after the cells it depends on have changed; a cell never written is
  worth 0. The errors have the code `"syntax"` for a text that is neither a number nor a formula, `"cycle"` for a cell that depends on
  itself; a cell that depends on one with an error has the same error. However many
  times a cell is named, each call of `value` computes it once: forty cells that each name the one before three times are quick.
