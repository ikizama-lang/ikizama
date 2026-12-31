# Calls and recursion: the naive Fibonacci numbers and a function with several arguments.


def fibonacci(n):
    if n < 2:
        return n
    return fibonacci(n - 1) + fibonacci(n - 2)


def clamp(value, low, high):
    if value < low:
        return low
    if value > high:
        return high
    return value


def clamped(n):
    total = 0
    i = 0
    while i < n:
        total = total + clamp(i % 100, 10, 90)
        i = i + 1
    return total


print(fibonacci(30))
print(clamped(2000000))
