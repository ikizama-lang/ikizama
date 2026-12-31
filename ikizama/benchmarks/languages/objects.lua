local Shape = {}
Shape.__index = Shape
function Shape:area() error("abstract") end
local Rectangle = setmetatable({}, Shape)
Rectangle.__index = Rectangle
function Rectangle.new(width, height) return setmetatable({width = width, height = height}, Rectangle) end
function Rectangle:area() return self.width * self.height end
local Square = setmetatable({}, Shape)
Square.__index = Square
function Square.new(side) return setmetatable({side = side}, Square) end
function Square:area() return self.side * self.side end
local Accumulator = {}
Accumulator.__index = Accumulator
function Accumulator.new() return setmetatable({total = 0}, Accumulator) end
function Accumulator:add(value) self.total = (self.total + value) % 1000003 end
function Accumulator:value() return self.total end
local function areas(n)
    local shapes = {Rectangle.new(2, 3), Square.new(4), Rectangle.new(5, 1), Square.new(7)}
    local sum, i = Accumulator.new(), 0
    while i < n do sum:add(shapes[i % 4 + 1]:area()); i = i + 1 end
    return sum:value()
end
print(string.format("%d", areas(2000000)))
