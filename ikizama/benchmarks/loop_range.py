# The idiomatic counting loop: `for` over `range`, which counts without making a list, and an addition per iteration.


def sum_to(n):
    total = 0
    for i in range(0, n):
        total = total + i
    return total


print(sum_to(20000000))
