# Allocation and garbage collection: binary trees made and walked, many short-lived and one long-lived.


class Tree:
    def __init__(self, left, right):
        self.left = left
        self.right = right


def make(depth):
    if depth == 0:
        return Tree(None, None)
    return Tree(make(depth - 1), make(depth - 1))


def check(tree):
    if tree is None:
        return 0
    return 1 + check(tree.left) + check(tree.right)


def run(max_depth):
    long_lived = make(max_depth)
    total = 0
    depth = 4
    while depth <= max_depth:
        iterations = 1 << (max_depth - depth + 4)
        i = 0
        while i < iterations:
            total = total + check(make(depth))
            i = i + 1
        depth = depth + 2
    return total + check(long_lived)


print(run(13))
