kind: write
level: 2

Write a class `Inventory`, made with `Inventory()`, with the methods:

- `add(name : string, price : real, quantity : int)`: a name that is already there gets the new price and its quantity grows;
- `remove(name : string, quantity : int) : error?`: none when it is done; an error, and nothing changes, when there is no such
  item (code `"missing"`) or there are not enough of them (code `"short"`); an item whose quantity becomes 0 is taken away;
- `quantity(name : string) : int`: 0 when there is no such item;
- `total() : real`: the sum of price times quantity;
- `names() : list<string>`: from the item with the greatest value (price times quantity) to the one with the least.
