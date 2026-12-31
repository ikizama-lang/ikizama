kind: write
level: 3

Write `parseCsv(text : string) : list<list<string>> | error`, which reads CSV: fields separated by commas, rows by `\n`; a field that
starts with `"` ends at the next `"` that is not doubled, and may contain commas, ends of line and `""` for a `"`. A `\n` at
the end of the text does not start another row, an empty text has no rows. A quoted field that never ends is an error.

And `records(rows : list<list<string>>) : list<map<string, string>> | error`: a map for each row after the first one, whose fields
are the names; an error when a row has another number of fields.
