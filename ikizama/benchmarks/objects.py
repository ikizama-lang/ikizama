# Classes: virtual methods through a base class, fields read and written by the methods.
from abc import ABC, abstractmethod


class Shape(ABC):
    @abstractmethod
    def area(self):
        pass


class Rectangle(Shape):
    def __init__(self, width, height):
        self.width = width
        self.height = height

    def area(self):
        return self.width * self.height


class Square(Shape):
    def __init__(self, side):
        self.side = side

    def area(self):
        return self.side * self.side


class Accumulator:
    def __init__(self):
        self.total = 0

    def add(self, value):
        self.total = (self.total + value) % 1000003

    def value(self):
        return self.total


def areas(n):
    shapes = [Rectangle(2, 3), Square(4), Rectangle(5, 1), Square(7)]
    sum = Accumulator()
    i = 0
    while i < n:
        sum.add(shapes[i % 4].area())
        i = i + 1
    return sum.value()


print(areas(2000000))
