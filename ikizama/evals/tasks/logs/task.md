kind: write
level: 2

The lines of a log look like `2026-03-01 WARN disk: almost full`: a date, a level (`INFO`, `WARN` or `ERROR`), the name of a
component followed by `:` and a message, which may contain other colons. Write:

- an enum `Level { Info, Warn, Error }`;
- a class `Entry` with the public fields `date : string`, `level : Level`, `component : string`, `message : string`;
- `parseLog(text : string) : list<Entry> | error`: the entries of the text, one per line, without the empty lines; for a line that
  is not in the format an error whose message is `"line 3: "` followed by what is wrong, with the number of the line from 1;
- `componentsWith(entries : list<Entry>, level : Level) : list<string>`: the components with at least one entry of that level,
  once each, in alphabetical order.
