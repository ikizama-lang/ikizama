local function fibonacci(n)
    if n < 2 then return n end
    return fibonacci(n - 1) + fibonacci(n - 2)
end
local function clamp(value, low, high)
    if value < low then return low end
    if value > high then return high end
    return value
end
local function clamped(n)
    local total, i = 0, 0
    while i < n do
        total = total + clamp(i % 100, 10, 90)
        i = i + 1
    end
    return total
end
print(string.format("%d", fibonacci(30)))
print(string.format("%d", clamped(2000000)))
