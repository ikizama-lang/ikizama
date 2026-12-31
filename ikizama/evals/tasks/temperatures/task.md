kind: write
level: 1

Write three functions on temperatures:

- `toFahrenheit(celsius : real) : real`: `celsius * 9 / 5 + 32`;
- `average(values : list<int>) : real?`: the mean, with its decimals, or none for an empty list;
- `report(name : string, values : list<int>) : string`: for `"Rome"` and `[20, 25, 21]` the text
  `"Rome: min 20, max 25, average 22.0"`, always with one decimal for the average; for an empty list `"Rome: no data"`.
