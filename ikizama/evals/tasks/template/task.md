kind: write
level: 3

Write a small language for templates. The data are an enum `Data` with the variants `Text(string)`, `Items(list<Data>)` and
`Fields(map<string, Data>)`. Write `render(template : string, data : Data) : string | error`, where in the template:

- `{{name}}` is the text of the field `name` of the current data, and `{{.}}` the current data itself, which must be a text;
- `{{#name}}...{{/name}}` repeats what is inside for every element of the field `name`, which becomes the current data; when the
  field is a `Text` or `Fields`, what is inside appears once with it as the current data; when there is no such field, never;
- a name that is not found in the current data is looked for in the ones around it, from the nearest; spaces around a name
  (`{{ name }}`) do not count.

It is an error when a name between `{{` and `}}` is not found or is not a text, when a `{{` is never closed and when the sections
are not closed in the right order. A mistake of the sections is an error also where nothing would be repeated.
