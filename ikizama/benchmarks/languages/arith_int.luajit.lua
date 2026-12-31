-- LuaJIT: numbers are doubles, so x * 1103515245 (up to 2^62) is split to stay exact; bits through the bit library.
local bit = require("bit")
local bxor, band, rshift = bit.bxor, bit.band, bit.rshift
local function mix(n)
    local hash, x, i = 0, 12345, 0
    while i < n do
        -- 1103515245 = 16838 * 65536 + 20077
        x = (((x * 16838) % 32768) * 65536 + x * 20077 + 12345) % 2147483648
        hash = band(bxor(hash, rshift(x, 3)), 16777215)
        hash = hash + i % 7
        i = i + 1
    end
    return hash
end
print(string.format("%d", mix(5000000)))
