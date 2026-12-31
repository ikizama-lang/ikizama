kind: write
level: 2

Write `merge(intervals : list<(int, int)>) : list<(int, int)>`: the intervals, each one with its start and its end included, sorted
and with those that overlap or touch (`(1, 3)` and `(3, 5)`, not `(1, 3)` and `(4, 5)`) put together. The list given does not
change. And `covered(intervals : list<(int, int)>, point : int) : bool`: whether the point is inside one of them.
