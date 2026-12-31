kind: write
level: 2

With `typename Matrix = list<list<real>>;`, exported, write:

- `identity(size : int) : Matrix`;
- `transpose(matrix : Matrix) : Matrix`;
- `multiply(a : Matrix, b : Matrix) : Matrix | error`: an error when the columns of `a` are not as many as the rows of `b`.

The rows of a matrix all have the same length and there is at least one row and one column.
