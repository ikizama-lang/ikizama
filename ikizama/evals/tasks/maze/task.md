kind: write
level: 3

A maze is a text of lines of the same length: `#` is a wall, `S` the start, `E` the exit, every other character is free. Write
`solve(maze : string) : int?`, the smallest number of steps (up, down, left, right) from `S` to `E`, or none when the exit cannot be
reached, and `draw(maze : string) : string?`, the maze with `*` on the free cells of a shortest path between `S` and `E`.
