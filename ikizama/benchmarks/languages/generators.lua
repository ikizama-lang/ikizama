-- Generators as coroutines: the idiom of Lua.
local function naturals(n)
    return coroutine.wrap(function()
        local i = 0
        while i < n do coroutine.yield(i); i = i + 1 end
    end)
end
local function filtered(predicate, values)
    return coroutine.wrap(function()
        for x in values do if predicate(x) then coroutine.yield(x) end end
    end)
end
local function summing(n)
    local total = 0
    for x in naturals(n) do total = total + x % 3 end
    return total
end
local function filtering(n)
    local total = 0
    for x in filtered(function(x) return x % 5 == 0 end, naturals(n)) do total = total + x % 7 end
    return total
end
print(string.format("%d", summing(2000000)))
print(string.format("%d", filtering(1000000)))
