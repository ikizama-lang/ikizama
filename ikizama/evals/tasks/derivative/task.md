kind: write
level: 3

Write an enum `Expr` for the expressions in a variable x: `Number(int)`, `X`, `Add(Expr, Expr)`, `Multiply(Expr, Expr)`; and:

- `valueAt(expr : Expr, x : int) : int`;
- `simplify(expr : Expr) : Expr`: from the leaves up, a sum or a product of two numbers becomes a number, `0 + e` and `e + 0` become
  `e`, `1 * e` and `e * 1` become `e`, `0 * e` and `e * 0` become `0`;
- `derivative(expr : Expr) : Expr`, simplified;
- `show(expr : Expr) : string`: `(x + 3)` for a sum, `(2 * x)` for a product.
