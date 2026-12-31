local function make(depth)
    if depth == 0 then return {left = nil, right = nil} end
    return {left = make(depth - 1), right = make(depth - 1)}
end
local function check(tree)
    if tree == nil then return 0 end
    return 1 + check(tree.left) + check(tree.right)
end
local function run(max_depth)
    local long_lived = make(max_depth)
    local total, depth = 0, 4
    while depth <= max_depth do
        local iterations = 2 ^ (max_depth - depth + 4)
        local i = 0
        while i < iterations do total = total + check(make(depth)); i = i + 1 end
        depth = depth + 2
    end
    return total + check(long_lived)
end
print(string.format("%d", run(13)))
