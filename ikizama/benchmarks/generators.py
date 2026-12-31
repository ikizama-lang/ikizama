# Generators: values made by a suspended function and read by a for loop, through a lazy filter.


def naturals(n):
    i = 0
    while i < n:
        yield i
        i = i + 1


def summing(n):
    total = 0
    for x in naturals(n):
        total = total + x % 3
    return total


def filtering(n):
    total = 0
    for x in filter(lambda x: x % 5 == 0, naturals(n)):
        total = total + x % 7
    return total


print(summing(2000000))
print(filtering(1000000))
