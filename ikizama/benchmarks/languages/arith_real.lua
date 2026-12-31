local function leibniz(n)
    local sum, sign, denominator, i = 0.0, 1.0, 1.0, 0
    while i < n do
        sum = sum + sign / denominator
        sign = -sign
        denominator = denominator + 2.0
        i = i + 1
    end
    return 4.0 * sum
end
local function oscillator(n)
    local position, velocity, dt, i = 1.0, 0.0, 0.001, 0
    while i < n do
        local force = -position * 4.0 - velocity * 0.1
        velocity = velocity + force * dt
        position = position + velocity * dt
        i = i + 1
    end
    return position
end
print(string.format("%.9f", leibniz(4000000)))
print(string.format("%.9f", oscillator(2000000)))
