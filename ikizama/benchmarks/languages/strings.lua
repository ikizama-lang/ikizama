-- Characters, not bytes: utf8.len in Lua 5.4; LuaJIT has no utf8 library, so the bytes that start a character.
local length = utf8 and utf8.len or function(s) return select(2, s:gsub("[^\128-\191]", "")) end
local function concatenating(n)
    local total, i = 0, 0
    while i < n do
        local text = "テスト文字列 " .. i
        total = total + length(text)
        i = i + 1
    end
    return total
end
local function interpolating(n)
    local total, i = 0, 0
    while i < n do
        local text = string.format("item %d of %d: %d", i, n, i * 2)
        if string.find(text, "99", 1, true) then total = total + 1 end
        i = i + 1
    end
    return total
end
print(string.format("%d", concatenating(2000000)))
print(string.format("%d", interpolating(1000000)))
