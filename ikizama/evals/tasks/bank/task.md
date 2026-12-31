kind: write
level: 2

Write the accounts of a bank, with amounts in cents (`int`):

- an abstract class `Account` with an owner and a balance that starts at 0: `owner() : string`, `balance() : int`,
  `deposit(amount : int)`, `withdraw(amount : int) : error?` (none when it is done, else an error and nothing changes) and the
  abstract method `available() : int`, the most that can be withdrawn;
- `Checking(owner : string, overdraft : int)`, whose balance can go down to `-overdraft`;
- `Savings(owner : string)`, which cannot go below 0, with `addInterest(percent : int)`, which adds the per cent of the balance
  rounded down;
- a static function `Account::opened() : int`, how many accounts have been made, of any kind;
- a function `transfer(from : Account, to : Account, amount : int) : error?`, which moves the money or changes nothing.
