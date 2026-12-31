# The bare loop: a comparison, an addition and a jump per iteration (the fixed cost of the interpreter).


def count(n):
    i = 0
    while i < n:
        i = i + 1
    return i


print(count(20000000))
