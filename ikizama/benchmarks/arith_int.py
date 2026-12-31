# Integer arithmetic: a linear congruential generator mixed into a hash (*, %, +, >>, ^, &).


def mix(n):
    hash = 0
    x = 12345
    i = 0
    while i < n:
        x = (x * 1103515245 + 12345) % 2147483648
        hash = (hash ^ (x >> 3)) & 16777215
        hash = hash + i % 7
        i = i + 1
    return hash


print(mix(5000000))
