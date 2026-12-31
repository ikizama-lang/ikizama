kind: write
level: 3

Write a generic class `LruCache<K, V>` for keys of any type that can be the key of a map, made with
`LruCache<string, int>(capacity)`: `get(key : K) : V?` (none when it is not there), `put(key : K, value : V)`,
`contains(key : K) : bool` and `length() : int`. When a new key would exceed the capacity, the key used least recently goes; `get`
and `put` use a key, `contains` does not. Every operation takes a time that does not grow with the number of the keys.
