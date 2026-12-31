# Closures and upvalues: a counter that changes a captured variable, and functions passed as values.


def make_counter(step):
    count = 0

    def next():
        nonlocal count
        count = count + step
        return count

    return next


def apply(f, value):
    return f(value)


def counting(n):
    next = make_counter(3)
    last = 0
    i = 0
    while i < n:
        last = next()
        i = i + 1
    return last


def applying(n):
    offset = 7
    add = lambda x: x + offset
    total = 0
    i = 0
    while i < n:
        total = apply(add, total) % 1000003
        i = i + 1
    return total


print(counting(3000000))
print(applying(2000000))
