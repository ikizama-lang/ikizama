kind: write
level: 2

Write a class `Rational` for exact fractions, made with `Rational(numerator : int, denominator : int = 1)` and always kept in its
lowest terms with a positive denominator (`Rational(2, -4)` is `-1/2`). The operators `+`, `-`, `*` between two fractions, `==` and
`<` work on it, and its text, also in an interpolated string, is `"-1/2"`, or `"3"` when the denominator is 1. A denominator of 0
is a bug of the caller: the program panics.
