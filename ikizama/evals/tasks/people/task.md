kind: write
level: 3

A JSON text holds a list of people: `[{"name": "Hana", "age": 17, "email": "hana@example.com"}]`, where `email` can be missing.
Write a class `Person` with the public fields `name : string`, `age : int`, `email : string?`, and the functions:

- `readPeople(text : string) : list<Person> | error`: an error when the text is not JSON, is not a list or a person has no name or
  no age;
- `table(people : list<Person>) : string`: a line for each person, in the order given, with the name padded with spaces on the right
  to the length of the longest name, two spaces, the age aligned to the right in 3 characters, two spaces, the email or `-`; the
  lines are separated by `\n`, without one at the end.
