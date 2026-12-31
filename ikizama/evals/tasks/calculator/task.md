kind: write
level: 3

Write `evaluate(text : string) : real | error`, the value of an arithmetic expression with decimal numbers (`2`, `0.5`),
`+ - * /` with the usual precedence and associativity to the left, unary minus (`-3`, `2 * -3`, `-(1 + 2)`), parentheses and spaces
anywhere between the numbers and the signs. A wrong text gives an error with the code `"syntax"` whose message ends with
`at <position>`, the index from 0 of the character where the problem is found (the length of the text when it ends too early); a
division by zero gives an error with the code `"division"`.
