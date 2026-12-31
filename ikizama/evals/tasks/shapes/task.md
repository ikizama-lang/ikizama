kind: write
level: 2

Write an enum `Shape` with the variants `Circle(real)` (the radius), `Rectangle { width : real, height : real }` and
`Triangle(real, real, real)` (the three sides), and the functions:

- `area(shape : Shape) : real` (for a triangle, Heron's formula);
- `perimeter(shape : Shape) : real`;
- `describe(shape : Shape) : string`: `"circle"`, `"square"` for a rectangle with equal sides, `"rectangle"`, `"equilateral"` for
  a triangle with three equal sides, `"triangle"`.
