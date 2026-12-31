local function mix(n)
    local hash, x, i = 0, 12345, 0
    while i < n do
        x = (x * 1103515245 + 12345) % 2147483648
        hash = (hash ~ (x >> 3)) & 16777215
        hash = hash + i % 7
        i = i + 1
    end
    return hash
end
print(string.format("%d", mix(5000000)))
