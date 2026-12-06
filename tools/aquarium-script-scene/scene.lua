local width, height = 240, 135
local pixels = ... or {}
local rows = {}
local abs, ceil, floor, min, max, sqrt = math.abs, math.ceil, math.floor, math.min, math.max, math.sqrt
local body = {0xfa32, 0xfe8c, 0x2b4e, 0x736e, 0x2c39}
local trim = {0xfd66, 0xfd28, 0x3276, 0xf63e, 0xff66}
local rowFormat = "<" .. string.rep("I2", width)
local pack, unpack, concat = string.pack, table.unpack, table.concat

local function wave(tick, period)
    local phase = tick % period
    return min(phase, period - phase)
end

local function span(y, left, right, color)
    if y < 0 or y >= height then return end
    local base = y * width
    for x = max(left, 0), min(right, width) - 1 do
        pixels[base + x + 1] = color
    end
end

local function dot(x, y, color)
    if x >= 0 and x < width and y >= 0 and y < height then
        pixels[y * width + x + 1] = color
    end
end

local function line(x, y, x1, y1, color)
    local dx, dy = abs(x1 - x), -abs(y1 - y)
    local sx, sy = x < x1 and 1 or -1, y < y1 and 1 or -1
    local err = dx + dy
    while true do
        dot(x, y, color)
        if x == x1 and y == y1 then return end
        local twice = 2 * err
        if twice >= dy then err, x = err + dy, x + sx end
        if twice <= dx then err, y = err + dx, y + sy end
    end
end

local function oval(x, y, rx, ry, color)
    for dy = -ry, ry do
        local dx = floor(sqrt(rx * rx * (ry * ry - dy * dy)) / ry)
        span(y + dy, x - dx, x + dx + 1, color)
    end
end

local function box(x, y, w, h, color)
    for row = 0, h - 1 do span(y + row, x, x + w, color) end
end

local function triangle(ax, ay, bx, by, cx, cy, color)
    local x, y = {ax, bx, cx}, {ay, by, cy}
    local top, bottom = max(0, min(ay, by, cy)), min(height, max(ay, by, cy))
    for row = top, bottom - 1 do
        local left, right = width, 0
        for i = 1, 3 do
            local j = i % 3 + 1
            if row >= min(y[i], y[j]) and row < max(y[i], y[j]) then
                local hit = x[i] + ceil((x[j] - x[i]) * (row - y[i]) / (y[j] - y[i]))
                left, right = min(left, hit), max(right, hit)
            end
        end
        span(row, left, right, color)
    end
end

local function fish(kind, x, y, side, tick)
    local rx, ry = 9 + (kind * 3) % 8, 4 + kind % 4
    local wag = wave(tick + kind * 7, 28) // 4 - 2
    local back, bodyColor, trimColor = x - side * (rx + 7), body[kind + 1], trim[kind + 1]
    triangle(x - side * (rx - 2), y, back, y - 5 + wag, back, y + 6 + wag, trimColor)
    if kind == 3 then
        triangle(x - 6, y, x + 2, y - 13, x + 8, y + 2, trimColor)
        triangle(x - 6, y, x + 2, y + 13, x + 8, y - 2, bodyColor)
    end
    oval(x, y, rx, ry, bodyColor)
    if kind == 0 then
        line(x - side * 3, y - 4, x - side * 4, y + 4, 0xff9e)
        line(x + side, y - 3, x, y + 4, 0xff9e)
    elseif kind == 1 then
        for i = -2, 2 do
            line(x + i * 3, y - 4 - abs(i) % 2, x + i * 3, y - 7 + abs(i), trimColor)
            dot(x + i * 3, y - 2, trimColor)
        end
    elseif kind == 2 then
        local lamp = x + side * (rx + 2)
        line(x + side * 2, y - 4, x + side * 6, y - 13, trimColor)
        line(x + side * 6, y - 13, lamp, y - 10, trimColor)
        oval(lamp, y - 10, 2 + wave(tick, 108) // 22, 2, 0x9be0 + wave(tick, 108) * 16)
        line(x + side * 5, y + 2, x + side * 11, y + 2, 0x0861)
        dot(x + side * 8, y + 2, 0xff9e)
    elseif kind == 4 then
        line(x - side * (rx - 2), y + 2, x + side * 3, y + 3, 0x442c)
    end
    oval(x + side * (rx - 4), y - 2, 2, 2, 0x0883)
    dot(x + side * (rx - 4), y - 3, 0xffff)
end

local function jelly(x, y, tick)
    for i = -2, 2 do
        local sx = x + i * 4
        local sway = wave(tick + (i + 2) * 17, 76) // 8 - 2
        line(sx, y, sx + sway, y + 11, 0xa39d)
        line(sx + sway, y + 11, sx - 2 + sway, y + 20, 0x74de)
    end
    oval(x, y, 13, 6, 0x927c)
    oval(x, y - 3, 11, 4, 0xcc9e)
    oval(x - 4, y - 4, 3, 1, 0xd73f)
end

local function reef(tick)
    for plant = 0, 7 do
        local x, h = 9 + plant * 31, 16 + (plant * 17) % 27
        local sway = wave(tick + plant * 13, 92) // 7 - 3
        local color = plant % 2 == 1 and 0x254b or 0x33f2
        line(x, 134, x + sway, 134 - h, color)
        for i = 1, 3 do
            local y, side = 134 - h * i // 4, i % 2 == 1 and 1 or -1
            local root = x + sway * i // 4
            triangle(root, y, root + side * (13 - i), y - 7, root + side, y - 4, color)
        end
    end
end

local function characters(tick)
    local x = 103 + wave(tick, 212) // 6
    triangle(x - 12, 125, x, 100, x + 13, 125, 0xfb35)
    oval(x, 123, 9, 7, 0xfb35)
    line(x - 15, 114, x - 5, 120, 0xfb35)
    line(x + 5, 120, x + 14, 113, 0xfb35)
    box(x - 8, 125, 16, 5, 0x55a9)
    oval(x - 3, 113, 2, 3, 0xffff)
    oval(x + 3, 113, 2, 3, 0xffff)
    dot(x - 3, 114, 0x0861)
    dot(x + 3, 114, 0x0861)

    local sx = 149 + wave(tick + 44, 240) // 6
    box(sx - 11, 104, 22, 19, 0xff0b)
    box(sx - 11, 122, 22, 3, 0xffff)
    box(sx - 10, 125, 20, 4, 0x9214)
    line(sx - 6, 129, sx - 7, 133, 0xfe66)
    line(sx + 6, 129, sx + 7, 133, 0xfe66)
    oval(sx - 4, 111, 3, 4, 0xffff)
    oval(sx + 4, 111, 3, 4, 0xffff)
    dot(sx - 3, 112, 0x13bb)
    dot(sx + 5, 112, 0x13bb)
    line(sx - 3, 118, sx + 5, 117, 0x9aa0)
end

local function draw(tick)
    for i = 1, width * height do pixels[i] = 0 end
    for i = 0, 12 do
        local x = 9 + (i * 47) % 219 + wave(tick + i * 15, 84) // 8
        local y = 139 - (tick // (6 + i % 3) + i * 53) % 151
        local radius = 2 + i % 5
        for dy = -radius, radius do
            local dx = floor(sqrt(radius * radius - dy * dy))
            dot(x - dx, y + dy, 0x24b4)
            dot(x + dx, y + dy, 0x6fff)
        end
    end
    for i = 0, 9 do
        local move = (tick * (18 + i % 4 * 5) // 60 + i * 41) % (width + 70)
        local left = i % 3 == 1
        local x = left and (width + 28 - move) or (move - 28)
        local y = 14 + i * 8 + wave(tick + i * 31, 140) // 8
        fish(i % 5, x, y, left and -1 or 1, tick)
    end
    jelly(131 + wave(tick, 318) // 5, 38 + wave(tick + 25, 90) // 6, tick)
    characters(tick)
    reef(tick)
end

local function serialize()
    for y = 0, height - 1 do
        rows[y + 1] = pack(rowFormat, unpack(pixels, y * width + 1, (y + 1) * width))
    end
    return concat(rows)
end

return draw, serialize
