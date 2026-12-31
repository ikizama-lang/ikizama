local function sum_to(n)
    local total = 0
    for i = 0, n - 1 do total = total + i end
    return total
end
print(string.format("%d", sum_to(20000000)))
