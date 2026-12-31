local function make_counter(step)
    local count = 0
    return function()
        count = count + step
        return count
    end
end
local function apply(f, value) return f(value) end
local function counting(n)
    local next, last, i = make_counter(3), 0, 0
    while i < n do last = next(); i = i + 1 end
    return last
end
local function applying(n)
    local offset = 7
    local add = function(x) return x + offset end
    local total, i = 0, 0
    while i < n do total = apply(add, total) % 1000003; i = i + 1 end
    return total
end
print(string.format("%d", counting(3000000)))
print(string.format("%d", applying(2000000)))
