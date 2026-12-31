local function maps(n)
    local squares, i = {}, 0
    while i < n do squares[i] = i * i % 1000; i = i + 1 end
    local total = 0; i = 0
    while i < n do total = total + squares[i * 7 % n]; i = i + 1 end
    return total
end
local function lists(n)
    local values, i = {}, 0
    while i < n do values[#values + 1] = i * 7919 % n; i = i + 1 end
    local total = 0; i = 0
    while i < n do total = (total + values[i + 1] * i) % 1000003; i = i + 1 end
    table.sort(values)
    return total + values[math.floor(n / 2) + 1]
end
print(string.format("%d", maps(500000)))
print(string.format("%d", lists(1000000)))
