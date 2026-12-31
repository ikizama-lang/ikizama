kind: write
level: 3

Write a generic class `Channel<T>`, made with `Channel<int>()`:

- `subscribe(listener : (T) -> none) : () -> none` adds a function to be called with every value sent, and returns a function that
  takes it away (calling it again does nothing);
- `once(listener : (T) -> none)`: the function is called only with the next value;
- `send(value : T) : int` calls the listeners in the order in which they were added and returns how many. A listener may
  subscribe or take away listeners, itself too, while a value is sent: a listener added so is called from the next value, one
  taken away is not called any more.
