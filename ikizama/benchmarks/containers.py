# Containers: a map with int keys written and read, a list filled, indexed and sorted.


def maps(n):
    squares = {}
    i = 0
    while i < n:
        squares[i] = i * i % 1000
        i = i + 1
    total = 0
    i = 0
    while i < n:
        total = total + squares[i * 7 % n]
        i = i + 1
    return total


def lists(n):
    values = []
    i = 0
    while i < n:
        values.append(i * 7919 % n)
        i = i + 1
    total = 0
    i = 0
    while i < n:
        total = (total + values[i] * i) % 1000003
        i = i + 1
    values.sort()
    return total + values[n // 2]


print(maps(500000))
print(lists(1000000))
