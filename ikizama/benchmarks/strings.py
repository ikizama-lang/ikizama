# Strings: a number converted and concatenated (examples/benchmark.iki), interpolation and the methods of a string.


def concatenating(n):
    total = 0
    i = 0
    while i < n:
        text = "テスト文字列 " + str(i)
        total = total + len(text)
        i = i + 1
    return total


def interpolating(n):
    total = 0
    i = 0
    while i < n:
        text = f"item {i} of {n}: {i * 2}"
        if "99" in text:
            total = total + 1
        i = i + 1
    return total


print(concatenating(2000000))
print(interpolating(1000000))
