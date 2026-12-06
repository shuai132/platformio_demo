local pixels = ... or {}
local width, height, sceneWidth, sceneHeight = 240, 135, 280, 240
local abs, ceil, cos, floor, min, max, sin, sqrt = math.abs, math.ceil, math.cos, math.floor, math.min, math.max, math.sin, math.sqrt
local pack, unpack, unpackTable = string.pack, string.unpack, table.unpack
local function f32(x) return (unpack("f", pack("f", x))) end
local pi = f32(math.pi)
local zero, sides = {0, 0}, {-1, 1}

local function trunc(x) return x < 0 and ceil(x) or floor(x) end
local function round(x) return x < 0 and -floor(0.5 - x) or floor(0.5 + x) end
local function clamp(x, lo, hi) return min(hi or 1, max(lo or 0, x)) end
local function point(a, x, y)
    return {f32(f32(a[1]) + f32(x)), f32(f32(a[2]) + f32(y))}
end
local function lerp(a, b, t) return a + (b - a) * t end
local function mix(a, b, t) return {lerp(a[1], b[1], t), lerp(a[2], b[2], t)} end
local function ease(x, a, b)
    local u = clamp((x - a) / (b - a))
    return u * u * (3 - 2 * u)
end
local function gesture(x, a, b, c, d) return ease(x, a, b) - ease(x, c, d) end
local function blink(time, offset, period, duration)
    return f32(math.fmod(f32(time + f32(offset)), f32(period))) < f32(duration)
end

local function ink(r, g, b, brightness)
    local amount = brightness or 255
    return (r * amount // 255 >> 3) << 11 | (g * amount // 255 >> 2) << 5 | (b * amount // 255 >> 3)
end

local cyan, purple, gold = ink(105, 255, 248), ink(218, 139, 255), ink(255, 223, 99)
local pink, green, white = ink(255, 145, 187), ink(115, 250, 153), ink(222, 255, 245)
local current, teal, orange = ink(47, 147, 161), ink(55, 203, 160), ink(255, 165, 105)
local cobalt, violet, deepTeal = ink(47, 123, 209), ink(101, 76, 183), ink(37, 137, 159)
local vermilion, darkEye = ink(239, 108, 51), ink(21, 29, 55)
local faceLine, coral, iris = ink(65, 39, 53), ink(245, 126, 148), ink(46, 158, 218)
local pants, pore, plum = ink(175, 103, 54), ink(202, 151, 49), ink(121, 41, 118)
local hotPink, ice, midnight = ink(255, 91, 181), ink(100, 249, 255), ink(34, 28, 74)
local peach, rose, lemon = ink(255, 149, 177), ink(223, 84, 146), ink(255, 217, 67)
local butter, ochre = ink(255, 244, 141), ink(235, 152, 45)

local View = {}
View.__index = View
function View:scale(x) return trunc(x * self.scalePixels / sceneHeight) end
function View:xPixel(x) return self:scale(x - self.left) end
function View:yPixel(y) return self:scale(y - self.top) end
function View:spreadX(x) return x + self.left + x * (self.width - sceneWidth) / sceneWidth end
function View:spreadY(y) return y + self.top + y * (self.height - sceneHeight) / sceneHeight end
local function viewport(scale)
    local w, h = ceil(width * sceneHeight / scale), ceil(height * sceneHeight / scale)
    local left = trunc((sceneWidth - w) / 2)
    return setmetatable({scalePixels = scale, width = w, height = h, left = left, right = left + w, top = sceneHeight - h}, View)
end
local close, wide = viewport(height * 5 // 4), viewport(height)

local Canvas = {}
Canvas.__index = Canvas
function Canvas:reflect(x)
    return self.axis and self.axis - x or x
end
function Canvas:mirror(x, mirror)
    return setmetatable({view = self.view, axis = mirror and 2 * self.view:xPixel(round(x)) or nil}, Canvas)
end
function Canvas:pixel(p)
    return self:reflect(self.view:xPixel(round(p[1]))), self.view:yPixel(round(p[2]))
end
function Canvas:span(left, right, row, color)
    if row < 0 or row >= height then return end
    if self.axis then left, right = self:reflect(right - 1), self:reflect(left) + 1 end
    local base = row * width + 1
    for x = max(0, left), min(width, right) - 1 do pixels[base + x] = color end
end
function Canvas:linePixels(x, y, endX, endY, color)
    local dx, dy = abs(endX - x), -abs(endY - y)
    local sx, sy = x < endX and 1 or -1, y < endY and 1 or -1
    local error = dx + dy
    repeat
        if x >= 0 and x < width and y >= 0 and y < height then pixels[y * width + x + 1] = color end
        if x == endX and y == endY then return end
        local both = 2 * error
        if both >= dy then error, x = error + dy, x + sx end
        if both <= dx then error, y = error + dx, y + sy end
    until false
end
function Canvas:line(a, b, color)
    local x, y = self:pixel(a)
    local endX, endY = self:pixel(b)
    self:linePixels(x, y, endX, endY, color)
end
function Canvas:dot(p, color)
    local x, y = self:pixel(p)
    if x >= 0 and x < width and y >= 0 and y < height then pixels[y * width + x + 1] = color end
end
function Canvas:ovalAt(p, ox, oy, rx, ry, color)
    local v = self.view
    local x, y = v:xPixel(round(p[1])) + v:scale(ox), v:yPixel(round(p[2])) + v:scale(oy)
    rx, ry = v:scale(rx), v:scale(ry)
    for dy = -ry, ry do
        local t = ry ~= 0 and f32(dy / ry) or 0
        local dx = round(f32(rx * f32(sqrt(f32(1 - f32(t * t))))))
        self:span(x - dx, x + dx + 1, y + dy, color)
    end
end
function Canvas:oval(p, rx, ry, color) self:ovalAt(p, 0, 0, rx, ry, color) end
function Canvas:fill(at, polygon, color)
    local v, crossings, points = self.view, {}, {}
    local top, bottom = sceneHeight, self.view.top
    for i, p in ipairs(polygon) do points[i] = {f32(at[1] + p[1]), f32(at[2] + p[2])} end
    for i, a in ipairs(points) do
        local b = points[i % #points + 1]
        local first, last = max(v.top, ceil(min(a[2], b[2]))), min(sceneHeight, ceil(max(a[2], b[2])))
        if first < last then
            local dx, dy = f32(b[1] - a[1]), f32(b[2] - a[2])
            top, bottom = min(top, first), max(bottom, last)
            -- Store only the rows crossed by this edge.
            for y = first, last - 1 do
                if v:yPixel(y) ~= v:yPixel(y + 1) then
                    local x = f32(a[1] + f32(f32(f32(y - a[2]) * dx) / dy))
                    local row = crossings[y]
                    if row then row[#row + 1] = x else crossings[y] = {x} end
                end
            end
        end
    end
    for y = top, bottom - 1 do
        local row = crossings[y]
        if row and #row > 1 then
            if #row > 2 then table.sort(row)
            elseif row[1] > row[2] then row[1], row[2] = row[2], row[1] end
            local first, last = v:yPixel(y), v:yPixel(y + 1)
            for i = 2, #row, 2 do
                local left, right = v:xPixel(ceil(row[i - 1])), v:xPixel(ceil(row[i]))
                for line = first, last - 1 do self:span(left, right, line, color) end
            end
        end
    end
end
function Canvas:stroke(segments, color, sample)
    local x, y = self:pixel(sample(0))
    for i = 1, segments do
        local nx, ny = self:pixel(sample(i))
        self:linePixels(x, y, nx, ny, color)
        x, y = nx, ny
    end
end
function Canvas:path(at, polygon, color)
    self:stroke(#polygon - 1, color, function(i)
        return point(at, polygon[i + 1][1], polygon[i + 1][2])
    end)
end
function Canvas:curve(segments, color, sample)
    self:stroke(segments, color, function(i) return sample(f32(i / segments)) end)
end
function Canvas:arc(at, rx, ry, start, finish, color, segments)
    self:curve(segments or 16, color, function(t)
        local angle = f32(start + f32(f32(finish - start) * t))
        return point(at, f32(rx * f32(cos(angle))), f32(ry * f32(sin(angle))))
    end)
end
function Canvas:ring(at, rx, ry, color, segments) self:arc(at, rx, ry, 0, 2 * pi, color, segments) end
function Canvas:bubble(at, rx, ry)
    local v = self.view
    local left, right = max(v.left, ceil(at[1] - rx)), min(v.right - 1, floor(at[1] + rx))
    local top, bottom = max(v.top, ceil(at[2] - ry)), min(sceneHeight - 1, floor(at[2] + ry))
    for y = top, bottom do
        local ny = (y - at[2]) / ry
        for x = left, right do
            local nx = (x - at[1]) / rx
            local r2 = nx * nx + ny * ny
            if r2 <= 1 then
                local column = self:reflect(v:xPixel(x))
                if column >= 0 and column < width then
                    local light = max(0, 0.7 * sqrt(1 - r2) - 0.42 * nx - 0.57 * ny)
                    local tint = ink(56, 186, 225, 9 + trunc(48 * light * light))
                    local i = v:yPixel(y) * width + column + 1
                    local old = pixels[i]
                    pixels[i] = max(old & 0xf800, tint & 0xf800) | max(old & 0x7e0, tint & 0x7e0) | max(old & 31, tint & 31)
                end
            end
        end
    end
end

local function drawWater(n, time)
    local v = n.view
    for i = 0, 12 do
        local drift = (time * (7 + i % 4) + i * 53) % (v.height + 16)
        local c = {v:spreadX(23 + i * 43 % 237) + 4 * sin(time + i), sceneHeight + 8 - drift}
        local r = 2.4 + i % 5 * 0.98
        local h = r * (1 + 0.11 * sin(time * 2 + i))
        n:bubble(c, r, h)
        n:ring(c, r, h, current, 12)
        n:arc(c, r, h, 0.08, 0.68 * pi, cyan, 6)
        if r > 4 then
            n:arc(point(c, -0.7, -0.6), r * 0.58, h * 0.61, 1.04 * pi, 1.48 * pi, white, 5)
            n:dot(point(c, r * 0.42, h * 0.45), teal)
        else
            n:dot(point(c, -r * 0.56, -h * 0.61), cyan)
        end
    end
end

local function drawKelp(n, time)
    local deep, jade, blade = ink(17, 74, 83), ink(28, 132, 109), ink(51, 177, 132)
    local amber, tipPink = ink(229, 164, 93), ink(234, 131, 145)
    local bed = {{7, 49, 9, 5, false}, {40, 39, -8, 6, false}, {204, 47, 12, 5, false},
                 {260, 60, -9, 6, false}, {20, 61, 9, 6, true}, {51, 32, 8, 5, true},
                 {227, 82, 7, 7, false}, {246, 54, 9, 6, true}, {269, 35, -5, 5, false}}
    for _, plant in ipairs(bed) do
        local x, h, lean, width, leaves = unpackTable(plant)
        local phase = time * 1.4 + x * 0.17
        local function stem(t) return {n.view:spreadX(x) + t * (lean + 7 * sin(phase + 4 * t)), 241 - h * t} end
        local outline, ridge = {}, {}
        for j = 0, 10 do
            local t = j * 0.1
            local base = stem(t)
            local w = (leaves and 2.3 or width) * (0.2 * (1 - t) + sin(pi * t)) * (0.86 + 0.14 * cos(phase + 7 * t))
            outline[j + 1], outline[22 - j] = point(base, -w, 0), point(base, w, 0)
            ridge[j + 1] = point(base, -0.25 * w, 0)
        end
        n:fill(zero, outline, x % 2 == 1 and deep or jade)
        n:path(zero, ridge, leaves and blade or teal)
        if leaves then
            for j = 0, 4 do
                local root = stem(0.13 + j * 0.145)
                local w = (j % 2 == 1 and 1 or -1) * (14 - j + 2 * sin(phase + j))
                n:fill(root, {{0, 0}, {0.2 * w, -7}, {0.66 * w, -13}, {w, -14}, {w, -9}, {0.76 * w, -4}, {0.4 * w, -1}},
                       j % 2 == 1 and jade or blade)
                n:line(point(root, 0.18 * w, -2), point(root, 0.78 * w, -10), teal)
            end
        end
    end
    for _, tuft in ipairs({{78, 241, 16, 3}, {117, 240, 25, 5}, {142, 241, 11, 3}, {176, 240, 20, 4}}) do
        local x, y, height, leaves = unpackTable(tuft)
        local root, sway = {n.view:spreadX(x), y}, sin(time * 1.2 + x * 0.09)
        for j = 0, leaves - 1 do
            local fan = 2 * j / (leaves - 1) - 1
            local h = height * (1 - 0.4 * abs(fan))
            local dx = fan * h * 0.68 + sway * 2
            n:fill(root, {{fan * 2, 0}, {dx * 0.28 - 2, -h * 0.42}, {dx * 0.72 - 1, -h * 0.78},
                          {dx, -h}, {dx * 0.66 + 2, -h * 0.64}, {dx * 0.28 + 1, -h * 0.23}}, j % 2 == 1 and deep or jade)
            if height >= 20 and (j == 1 or j == leaves - 1) then n:oval(point(root, dx, -h), 1, 1, j == 1 and tipPink or amber) end
        end
    end
end

local function hash(seed)
    seed = seed & 0xffffffff
    seed = ((seed ~ (seed >> 16)) * 0x7feb352d) & 0xffffffff
    seed = ((seed ~ (seed >> 15)) * 0x846ca68b) & 0xffffffff
    return seed ~ (seed >> 16)
end

local function swimX(view, time, origin, velocity)
    local start, margin, right = view:spreadX(origin), 42, velocity > 0
    local base = right and start - view.left + margin or view.right + margin - start
    local travel = (base + time * abs(velocity)) % (view.width + 2 * margin)
    return right and travel - margin + view.left or view.right + margin - travel
end

local function swimStroke(time, period, pushTime, glideTime, coast, boostSpeed, offset)
    local elapsed = time + offset
    local cycles = floor(elapsed / period)
    local phase = elapsed - cycles * period
    local push, glide = min(1, phase / pushTime), clamp((phase - pushTime) / glideTime)
    local function swept(u) return u * u * u * (1 - 0.5 * u) end
    local boost = cycles * (pushTime + glideTime) * 0.5 + pushTime * swept(push) + glideTime * (glide - swept(glide))
    return coast * elapsed + boostSpeed * boost, 0.45 * sin(elapsed * 3) + 16 * push * (1 - push) * sin(4 * pi * push)
end

local function route(view, time, distance, startX, depth, range, seed, startsRight)
    local margin, crossing = 42, view.width + 84
    local stride, start = crossing + 10 + seed % 23, view:spreadX(startX)
    local offset = startsRight and start - view.left + margin or view.right + margin - start
    local travel = offset + distance
    local pass = floor(travel / stride)
    local along = travel - pass * stride
    local right = startsRight
    if pass > 0 then right = (pass % 2 == 0) ~= (hash(seed + (pass - 1) // 2) % 2 ~= 0) end
    local x = right and view.left - margin + along or view.right + margin - along
    local bits, u = hash(seed ~ (pass * 0x9e3779b9)), min(1, along / crossing)
    local entry, exit = (bits & 255) / 127.5 - 1, ((bits >> 8) & 255) / 127.5 - 1
    local arc = ((bits >> 16) & 255) / 127.5 - 1
    local lane = depth + range * (entry + (exit - entry) * u + 1.6 * arc * u * (1 - u))
    return {x, view:spreadY(lane) + 3 * sin(time * 1.4 + seed % 11)}, right
end

local function anglerPose(view, time, distance) return route(view, time, distance, 130, 117, 31, 0x9123, true) end

local function drawAnglerfish(canvas, time)
    local skin, cheek, outline = ink(50, 57, 133), ink(74, 112, 178), ink(139, 164, 241)
    local mouth, teeth = ink(13, 16, 44), ink(255, 236, 180)
    local distance, wag = swimStroke(time, 3.4, 0.55, 2.05, 27, 24, 0.4)
    local c, right = anglerPose(canvas.view, time, distance)
    local n = canvas:mirror(c[1], not right)
    local tail = {{-17, 0}, {-33, -9 + wag}, {-29, wag}, {-33, 9 + wag}, {-17, 2}, {-17, 0}}
    local dorsal = {{-16, -6}, {-14, -15}, {-9, -12}, {-6, -20}, {0, -15}, {3, -11}}
    local head = {{-22, 0}, {-17, -8}, {-9, -14}, {2, -17}, {12, -16}, {19, -12}, {23, -6}, {24, 2},
                  {21, 9}, {15, 14}, {6, 16}, {-5, 13}, {-15, 8}, {-20, 4}, {-22, 0}}
    local face = {{-15, -5}, {-7, -12}, {3, -15}, {12, -14}, {19, -10}, {22, -5}, {22, 4}, {14, 9}, {4, 9}, {-7, 6}, {-14, 1}}
    local grin = {{0, 3}, {7, 1}, {15, 0}, {22, 3}, {20, 8}, {15, 12}, {7, 12}, {2, 9}, {0, 3}}
    n:fill(c, tail, cheek)
    n:path(c, tail, outline)
    n:fill(c, dorsal, skin)
    n:path(c, dorsal, outline)
    n:fill(c, head, skin)
    n:fill(c, face, cheek)
    n:path(c, head, outline)
    n:fill(c, grin, mouth)
    n:path(c, grin, skin)
    for _, tooth in ipairs({{{4, 2}, {8, 1}, {7, 6}}, {{10, 1}, {15, 0}, {14, 6}},
                            {{17, 1}, {21, 2}, {19, 7}}, {{12, 11}, {15, 7}, {17, 10}}}) do n:fill(c, tooth, teeth) end
    local eye = point(c, 11, -8)
    n:ovalAt(eye, -2, 0, 6, 5, skin)
    n:oval(eye, 4, 4, white)
    n:ovalAt(eye, 2, 0, 2, 3, darkEye)
    n:ovalAt(eye, 2, -2, 0, 0, white)
    n:path(c, {{-7, -3}, {-10, -1}, {-10, 2}, {-8, 5}}, outline)
    n:dot(point(c, -14, -3), cyan)
    n:dot(point(c, -11, -6), outline)
    local lx, ly = 25 + 2 * sin(time * 4), -22 + 2 * sin(time * 4 + 0.8)
    n:curve(9, outline, function(t)
        local u = 1 - t
        return point(c, 6 * u * u + 29 * u * t + lx * t * t, -15 * u * u - 76 * u * t + ly * t * t)
    end)
    local lamp = point(c, lx, ly)
    local glow = f32(0.5 - 0.5 * f32(cos(f32(time * f32(2 * pi / f32(3.2))))))
    local radius = round(5 + 3 * glow)
    n:oval(lamp, radius, radius, ink(104, 64, 40, 40 + trunc(f32(215 * glow))))
    n:oval(lamp, 4, 4, ink(255, 223, 99, 85 + trunc(f32(170 * glow))))
    n:oval(point(lamp, -1, -1), 2, 2, ink(255, 249, 211, 100 + trunc(f32(155 * glow))))
end

local function drawAngelfish(canvas, time)
    local c, right = route(canvas.view, time, 21 * time, 55, 126, 28, 0x36f1, true)
    local n, f = canvas:mirror(c[1], not right), 2 * sin(time * 8)
    local outline = {{15, 0}, {8, -6}, {3, -17}, {-5, -11}, {-11, -3}, {-20 + f, -7},
                     {-18 + f, 7}, {-11, 3}, {-4, 9}, {-1, 15}, {7, 6}, {15, 0}}
    n:fill(c, outline, violet)
    n:path(c, outline, purple)
    n:path(c, {{4, -11}, {-1, -4}, {-2, 3}, {2, 10}}, cyan)
    n:dot(point(c, 8, -1), white)
end

local function drawPufferfish(canvas, time)
    local rim, rust, skin = ink(142, 73, 69), ink(197, 105, 62), ink(249, 175, 75)
    local cream, glint, blush = ink(255, 230, 169), ink(255, 211, 117), ink(238, 130, 111)
    local c, right = route(canvas.view, time, 23 * time, 220, 121, 21, 0x85a13, false)
    local n, wag = canvas:mirror(c[1], not right), 1.6 * sin(time * 6)
    local tail = {{-10, 0}, {-20, -5 + wag}, {-18, wag}, {-20, 5 + wag}, {-10, 2}, {-10, 0}}
    local spines = {{-13, -2}, {-15, -7}, {-10, -7}, {-10, -11}, {-5, -10}, {-3, -15}, {0, -11},
                    {5, -14}, {6, -10}, {11, -10}, {12, -5}, {0, 0}, {-13, -2}}
    n:fill(c, tail, rust)
    n:path(c, tail, glint)
    n:fill(c, spines, rust)
    n:path(c, spines, glint)
    n:oval(c, 13, 12, rim)
    n:oval(point(c, 0, -1), 12, 10, skin)
    n:oval(point(c, 1, 3), 10, 7, cream)
    for _, p in ipairs({{-8, -5}, {-5, -7}, {-3, -4}, {0, -8}}) do n:dot(point(c, unpackTable(p)), rust) end
    n:oval(point(c, -6, 3 + 0.35 * wag), 3, 2, rust)
    n:dot(point(c, -6, 2 + 0.35 * wag), glint)
    local eye = point(c, 4, -3)
    if blink(time, 0.4, 4.8, 0.12) then
        n:line(point(eye, -2, 0), point(eye, 2, 0), darkEye)
    else
        n:oval(eye, 4, 4, darkEye)
        n:dot(point(eye, 1, -1), white)
    end
    n:oval(point(c, 2, 2.8), 2, 1, blush)
    n:path(c, {{7, 3}, {8.5, 4.4}, {10, 3.3}}, rim)
end

local function drawClownfish(canvas, time)
    local distance, wag = swimStroke(time, 1.45, 0.24, 0.46, 17, 36, 0.62)
    local c, right = route(canvas.view, time, distance, 211, 51, 24, 0xa52d, false)
    local n = canvas:mirror(c[1], right)
    n:oval(c, 12, 7, vermilion)
    n:fill(c, {{11, 0}, {20, -6 + wag}, {20, 6 + wag}, {11, 0}}, orange)
    n:arc(point(c, 1, 0), 4, 7, 0.52 * pi, 1.48 * pi, white, 9)
    n:arc(point(c, 8, 0), 3, 5, 0.55 * pi, 1.45 * pi, gold, 7)
    n:dot(point(c, -7, -1), white)
end

local function drawReefFish(canvas, time)
    local distance, wag = swimStroke(time, 2.14, 0.32, 1.25, 29, 49, 1.07)
    local tang, right = route(canvas.view, time, distance, 266, 84, 34, 0xc3a9, false)
    local n = canvas:mirror(tang[1], right)
    n:fill(tang, {{10, 0}, {22, -6 + wag}, {20, 0}, {22, 6 + wag}}, gold)
    n:oval(tang, 13, 8, cobalt)
    n:arc(point(tang, 3, -1), 8, 4, 0.8 * pi, 2.15 * pi, darkEye, 12)
    n:line(point(tang, 6, 2), point(tang, 11, 0), darkEye)
    n:dot(point(tang, -9, -2), white)
    local c, butterflyRight = route(canvas.view, time, 25 * time, 21, 76, 30, 0x512b, true)
    n = canvas:mirror(c[1], not butterflyRight)
    local flick = 2 * sin(time * 7)
    n:fill(c, {{-8, 0}, {-16, -5 + flick}, {-16, 5 + flick}}, orange)
    n:fill(c, {{17, 2}, {8, -3}, {4, -9}, {-4, -10}, {-10, -4}, {-10, 3}, {-3, 9}, {5, 7}, {9, 3}}, gold)
    n:line(point(c, 4, -7), point(c, 7, 4), darkEye)
    n:dot(point(c, 6, -2), white)
    n:oval(point(c, -6, -3), 2, 2, darkEye)
end

local function drawFastFish(canvas, time)
    local silver = ink(159, 205, 222)
    local distance, wag = swimStroke(time, 1.65, 0.36, 0.96, 105, 115, 0.20)
    local c, right = route(canvas.view, time, distance, 106, 71, 53, 0x4a73, true)
    local n, tip = canvas:mirror(c[1], not right), wag + 0.8 * sin(time * 13)
    n:fill(c, {{-14, 0}, {-25, -7 + tip}, {-22, tip}, {-25, 7 + tip}}, cobalt)
    n:fill(c, {{-4, -3}, {1, -8}, {6, -4}}, violet)
    n:fill(c, {{17, 0}, {8, -4}, {-2, -5}, {-9, -3}, {-16, 0}, {-8, 3}, {5, 4}, {13, 2}}, cobalt)
    n:path(c, {{-11, 1}, {-3, 2}, {5, 2}, {13, 1}}, silver)
    n:dot(point(c, 10, -1), white)
end

local function drawSchool(canvas, time)
    for i = 0, 4 do
        local c, right = route(canvas.view, time, time * (29 + i * 5 % 7), 45 + 31 * i, 37 + 8 * i, 18, 0x991d + 137 * i, i % 2 == 0)
        local n, flick = canvas:mirror(c[1], not right), 1.4 * sin(time * 9 + i)
        n:oval(c, 5, 2, deepTeal)
        n:line(point(c, -2, 0), point(c, 3, 0), cyan)
        n:path(c, {{-5, 0}, {-10, -3 + flick}, {-10, 3 + flick}, {-5, 0}}, teal)
    end
end

local function drawVioletJelly(n, c, phase)
    local shadow, lavender, fringe = ink(51, 34, 106), ink(122, 76, 180), ink(94, 69, 159)
    local shimmer, softSpot = ink(179, 217, 255), ink(212, 156, 249)
    local pulse = sin(phase)
    local w, h = 16 * (1 + 0.12 * pulse), 13 * (1 - 0.08 * pulse)
    for strand = -2, 2 do
        local reach = 32 - 4 * abs(strand) + 1.5 * pulse
        n:curve(9, abs(strand) == 2 and fringe or (strand ~= 0 and purple or shimmer), function(t)
            return point(c, strand * w * 0.31 + 5 * t * sin(phase - 6 * t + strand * 0.8), reach * t)
        end)
    end
    local dome = {{-1, 0}, {-0.95, -0.36}, {-0.8, -0.67}, {-0.58, -0.86}, {-0.3, -0.97}, {0, -1},
                  {0.3, -0.97}, {0.58, -0.86}, {0.8, -0.67}, {0.95, -0.36}, {1, 0}, {0.82, 0.14},
                  {0.54, 0.09}, {0.26, 0.18}, {0, 0.1}, {-0.26, 0.18}, {-0.54, 0.09}, {-0.82, 0.14}, {-1, 0}}
    local bell = {}
    for i, p in ipairs(dome) do bell[i] = {w * p[1], h * p[2]} end
    n:fill(c, bell, shadow)
    n:arc(point(c, 0, -1), w * 0.85, h * 0.68, 1.1 * pi, 1.86 * pi, lavender, 9)
    n:path(c, bell, purple)
    n:arc(point(c, 0, -1), w * 0.88, h * 0.86, 1.12 * pi, 1.53 * pi, shimmer, 7)
    for _, p in ipairs({{-0.48, -0.37}, {-0.07, -0.64}, {0.37, -0.42}}) do
        local spot = point(c, w * p[1], h * p[2])
        n:oval(spot, 2, 2, softSpot)
        n:dot(spot, white)
    end
    for _, p in ipairs({{-0.66, -0.11}, {-0.27, -0.18}, {0.12, -0.24}, {0.53, -0.65}, {0.67, -0.18}}) do
        n:dot(point(c, w * p[1], h * p[2]), shimmer)
    end
end

local function drawJelly(n, c, yellow, size, phase, squeeze, wake)
    squeeze, wake = squeeze or 0, wake or 0
    local rim, base = yellow and gold or cyan, yellow and vermilion or deepTeal
    local w, h = size * (1 + 0.11 * sin(phase) - 0.24 * squeeze), size * ((yellow and 0.55 or 0.82) + 0.27 * squeeze)
    for i = -1, 1 do
        n:curve(10, rim, function(t)
            return point(c, i * w * 0.53 + t * size * 0.28 * sin(phase - 5 * t + i) - wake * t * t,
                         size * t * (1.15 - 0.23 * abs(i)))
        end)
    end
    local bell = {}
    for i = 0, 16 do
        local a = pi + i * pi / 16
        bell[i + 1] = {w * cos(a), h * sin(a)}
    end
    n:oval(c, round(w), max(1, round(size * 0.18)), base)
    n:fill(c, bell, base)
    n:path(c, bell, rim)
    for _, p in ipairs({{-0.55, -0.36}, {-0.22, -0.7}, {0.21, -0.55}, {0.58, -0.32}, {0, -0.21}}) do
        n:oval(point(c, w * p[1], h * p[2]), size >= 8 and 1 or 0, 1, white)
    end
end

local function drawSurfaceSwimmers(n, time)
    local v = n.view
    local ray = {swimX(v, time, 37, 18), v:spreadY(28) + 9 * sin(time * 0.83)}
    local flap = 5 * sin(time * 2.8)
    local wings = {{13, 0}, {7, -4}, {-9, -10 - flap}, {-14, -9 - flap}, {-10, -3}, {-8, 0},
                   {-13, 8 + flap}, {-10, 9 + flap}, {6, 4}, {13, 1}, {13, 0}}
    n:fill(ray, wings, violet)
    n:path(ray, wings, purple)
    n:curve(10, purple, function(t) return point(ray, -8 - 15 * t, 3 * t * sin(time * 3 - t * 4)) end)
    n:dot(point(ray, 7, -2), white)
    n:dot(point(ray, 7, 2), white)
    local turtle = {swimX(v, time, 238, -7), v:spreadY(21) + 6 * sin(time * 0.7)}
    local paddle = 5 * sin(time * 2)
    for _, side in ipairs(sides) do
        n:fill(turtle, {{-5, side * 4}, {-7 + paddle, side * 11}, {-4 + paddle, side * 10}, {0, side * 5}}, teal)
        n:line(point(turtle, 7, side * 3), point(turtle, 10, side * 6), green)
    end
    n:oval(turtle, 10, 6, teal)
    n:ring(turtle, 9, 6, green)
    n:ring(turtle, 4, 3, green, 6)
    n:oval(point(turtle, -12, 0), 4, 3, green)
    n:dot(point(turtle, -14, -1), faceLine)
end

local function depthPass(time)
    local slot = trunc(time / 13.5)
    local routeBits, camera = hash(slot + 0x1985), hash(slot + 0xb35a)
    local fromRight = (slot % 2 == 0) ~= (hash(slot // 2 + 0x31) % 2 ~= 0)
    local offset = slot == 0 and 0 or 0.4 + (routeBits & 255) * (2.6 / 255)
    local tempo = 1.18 + ((routeBits >> 8) & 255) * (0.31 / 255)
    local order = hash(slot // 3 + 0x62af)
    local motion = (((order & 1) ~= 0 and slot % 3 or 2 - slot % 3) + (order >> 1) % 3) % 3
    local side = (camera & 1) ~= 0 and 1 or -1
    local exitsRight
    if motion == 0 then exitsRight = not fromRight else exitsRight = (routeBits & 0x1000000) ~= 0 end
    return {
        phase = (time - slot * 13.5 - offset) * tempo,
        focus = {105 + ((camera >> 1) & 127) * (74 / 127), 96 + ((camera >> 8) & 255) * (32 / 255)},
        yaw = pi * (90 + side * (12 + ((camera >> 16) & 31) * (22 / 31))) / 180,
        scale = 1.69 + (camera >> 24) * (0.55 / 255), active = slot < 3 or ((routeBits >> 16) & 7) ~= 0,
        fromRight = fromRight, exitsRight = exitsRight, motion = motion,
    }
end

local function drawShark(n, pass)
    local phase, fromRight, exitsRight = pass.phase, pass.fromRight, pass.exitsRight
    local sweep, dive = pass.motion == 0, pass.motion == 2
    local emerge, reach = ease(phase, 0, 2.65), dive and 5.15 or 4.7
    local leave = sweep and 3.8 or (dive and 5.2 or 6.0)
    local approach, depart = ease(phase, 2, reach), ease(phase, leave, 8.5)
    local inYaw, outYaw = fromRight and pi or 0, exitsRight and 0 or pi
    local nearYaw = sweep and 0.5 * (inYaw + pass.yaw) or pass.yaw
    local glance = (sweep or dive) and 0 or 0.17 * sin((phase - 4.7) * 4) * gesture(phase, 4.5, 4.9, 5.8, 6.3)
    local yaw = inYaw + (nearYaw - inYaw) * ease(phase, 1.7, reach) + (outYaw - nearYaw) * ease(phase, leave, 7.45) + glance
    local entry = fromRight and mix({318, 200}, {190, 154}, emerge) or mix({-38, 228}, {91, 185}, emerge)
    local p = mix(mix(entry, pass.focus, approach), {exitsRight and 354 or -74, dive and 168 or 68}, depart)
    local at = {n.view:spreadX(p[1]), p[2] + (dive and 28 * gesture(phase, 2.9, 4.05, 4.2, 5.15) or 0) + 2 * sin(phase * 2.8)}
    local closest = sweep and 1.17 or pass.scale
    local scale = 0.64 + (closest - 0.64) * approach - (closest - 0.87) * depart
    local tilt = (exitsRight and 1 or -1) * (dive and 0.27 * gesture(phase, 2.9, 3.4, 4.2, 5.15) or -0.12 * depart)
    local s, c, ts, tc = sin(yaw), cos(yaw), sin(tilt), cos(tilt)
    local function project(x, y, z)
        local near = s * x + c * z
        local perspective, across = scale / (1 - near * scale / 160), c * x - s * z
        return {p = {(across * tc - y * ts) * perspective, (across * ts + y * tc) * perspective}, near = near}
    end

    local back, flank, belly, throat = ink(69, 101, 143), ink(96, 151, 184), ink(182, 219, 224), ink(214, 237, 231)
    local fin, finLight, gills = ink(62, 111, 147), ink(107, 164, 194), ink(49, 85, 119)
    local bands = {back, flank, belly, throat, throat, belly, flank, back}
    local sections = {{23, 0, 0}, {14, 7, 7.3}, {2, 8.5, 8.2}, {-13, 4, 4}, {-23, 1.5, 1.5}}
    local ring = {{-1, 0}, {-0.71, 0.71}, {0, 1}, {0.71, 0.71}, {1, 0}, {0.71, -0.71}, {0, -1}, {-0.71, -0.71}}
    local body, faces = {}, {}
    local function face(a, b, c, d, color)
        faces[#faces + 1] = {polygon = {a.p, b.p, c.p, d.p}, z = (a.near + b.near + c.near + d.near) * 0.25, color = color, order = #faces}
    end
    for i, section in ipairs(sections) do
        body[i] = {}
        for j, vertex in ipairs(ring) do
            body[i][j] = project(section[1], section[2] * vertex[1], section[3] * vertex[2])
        end
    end
    for i = 1, 4 do
        for j = 1, 8 do
            local k = j % 8 + 1
            face(body[i][j], body[i + 1][j], body[i + 1][k], body[i][k], bands[j])
        end
    end
    local wag = 5 * sin(phase * 11)
    face(project(-22, 0, 0), project(-35, -15, wag), project(-29, -1, wag * 0.75), project(-33, 11, wag), fin)
    face(project(8, -6, 0), project(-6, -21, 0), project(-7, -11, 0), project(-12, -5, 0), finLight)
    for _, side in ipairs(sides) do
        local tip = project(-15, 7 + sin(phase * 8), side * 17)
        face(project(7, 3, side * 6), tip, tip, project(-4, 5, side * 5), fin)
    end
    table.sort(faces, function(a, b)
        if a.z == b.z then return a.order < b.order end
        return a.z < b.z
    end)
    for _, polygon in ipairs(faces) do n:fill(at, polygon.polygon, polygon.color) end

    local tooth, nearSide, open = ink(252, 247, 225), c < 0 and -1 or 1, 0.92 + 0.08 * sin(phase * 5)
    local upper = {{8.5, 1.1, 7.3}, {12.8, 1, 6.9}, {16.2, 1.15, 5.3}, {19.9, 1.5, 0}}
    local lower = {{8.7, 2.1, 7}, {12.5, 4.4, 5.7}, {15.7, 4.9, 4.2}, {18.6, 4.1, 0}}
    for _, side in ipairs({-nearSide, nearSide}) do
        if side * c + 0.72 * s > 0 then
            local top, bottom, mouth = {}, {}, {}
            for i = 1, 4 do
                local a, b = upper[i], lower[i]
                top[i] = project(a[1], a[2], side * a[3]).p
                bottom[i] = project(b[1], lerp(a[2], b[2], open), side * b[3]).p
                mouth[i], mouth[9 - i] = top[i], bottom[i]
            end
            n:fill(at, mouth, darkEye)
            for i = 1, 3 do
                local a, b = top[i], top[i + 1]
                local gap = mix(bottom[i], bottom[i + 1], 0.5)
                n:fill(at, {mix(a, b, 0.12), mix(a, b, 0.83), mix(mix(a, b, 0.5), gap, 0.65)}, tooth)
            end
            local tip = mix(mix(bottom[2], bottom[3], 0.55), mix(top[2], top[3], 0.55), 0.40)
            n:fill(at, {mix(bottom[2], bottom[3], 0.27), mix(bottom[2], bottom[3], 0.77), tip}, tooth)
        end
    end
    local eyeRadius = max(1, round(scale * 1.6))
    local function projected(x, y, z) return point(at, unpackTable(project(x, y, z).p)) end
    for _, side in ipairs(sides) do
        if side * c + 0.58 * s > 0 then
            local eye = projected(15, -2, side * 5.2)
            n:oval(eye, eyeRadius, eyeRadius, darkEye)
            n:dot(point(eye, 0, -0.15 * eyeRadius), white)
            n:line(projected(12.4, -4.5, side * 5.6), projected(17.5, -2.7, side * 4.4), darkEye)
            if side * c > 0.35 then
                for i = 0, 2 do
                    local x = 4 - i * 2.5
                    n:line(projected(x, -1, side * 8), projected(x - 1, 3, side * 7.5), gills)
                end
            end
        end
    end
end

local function pose()
    return {feet = {{0, 0}, {0, 0}}, body = {0, 0}, swing = 0, held = 0, attention = 0, bounce = 0, armSway = 0, turn = 0}
end
local function rebound(t, start, duration)
    local u = clamp((t - start) / duration)
    return 4 * u * (1 - u)
end
local function chase(t, distance, miss)
    local p = pose()
    for i = 0, 1 do
        local step = distance > 0 and 1 - i or i
        local out = ease(t, 0.45 + step * 0.50, 0.92 + step * 0.50)
        local retreat = miss and 3.9 or 5.25
        local back = ease(t, retreat + (1 - step) * 0.54, retreat + 0.53 + (1 - step) * 0.54)
        p.feet[i + 1] = {distance * (out - back), -4 * (sin(pi * out) + sin(pi * back))}
    end
    p.body = {(p.feet[1][1] + p.feet[2][1]) * 0.5,
              (p.feet[1][2] + p.feet[2][2]) * 0.32 + 2 * gesture(t, 1.42, 1.76, 1.82, 2.05)}
    p.swing = -0.24 * gesture(t, 1.46, 1.76, 1.77, 1.99) + gesture(t, 1.78, 2.13, miss and 2.36 or 4.32, miss and 3.48 or 5.18)
    p.held = miss and 0 or gesture(t, 2.04, 2.16, 4.35, 5.12)
    p.bounce = miss and 0 or 3.8 * rebound(t, 2.18, 0.48) + 2.4 * rebound(t, 2.72, 0.38)
    p.attention = gesture(t, 0, 0.32, miss and 3.7 or 4.9, miss and 4.35 or 5.5)
    return p
end
local function travelPhase(t)
    local ramp = 0.10
    t = clamp(t)
    if t < ramp then return t * t / (2 * ramp * (1 - ramp)) end
    if t > 1 - ramp then return 1 - (1 - t) * (1 - t) / (2 * ramp * (1 - ramp)) end
    return (t - ramp * 0.5) / (1 - ramp)
end
local function softArc(t)
    local h = sin(pi * clamp(t))
    return h * h
end
local function walkRoute(from, to, phase, cycles, height, seed)
    local p, travel = pose(), travelPhase(phase)
    local strides = travel * cycles
    local cycle = min(cycles - 1, trunc(strides))
    local u, hop = strides - cycle, hash(seed + cycle) % 100 < 38
    local stepEnd = hop and 0.54 or 1
    local flight = hop and clamp((u - 0.60) / (0.94 - 0.60)) or 0
    local leading, swing = to[1] > from[1] and 2 or 1, {}
    local airborne = height * softArc(flight)
    for i = 1, 2 do
        local start = i == leading and 0 or stepEnd / 2
        local step = clamp((u - start) / (stepEnd / 2))
        swing[i] = softArc(step)
        local advance = stepEnd * ease(step, 0, 1) + (1 - stepEnd) * ease(flight, 0, 1)
        local foot = mix(from, to, (cycle + advance) / cycles)
        foot[2] = foot[2] - 3.8 * swing[i] - airborne
        p.feet[i] = foot
    end
    p.body = mix(from, to, travel)
    local crouch = softArc((u - 0.49) / 0.13) + softArc((u - 0.91) / 0.09)
    p.body[2] = p.body[2] + (hop and 1.5 * crouch or 0) - 1.15 * (swing[1] + swing[2]) - airborne
    p.armSway = swing[1] - swing[2] - 0.8 * softArc(flight)
    return p
end
local function waypoint(seed, i, count, patrick)
    if i == 0 or i == count then return zero end
    local bits = hash(seed + i)
    return {bits % 48 - (patrick and 36 or 9), (bits >> 12) % 9 - 4}
end
local function roam(t, duration, seed, patrick)
    if duration <= 0 or t <= 0 or t >= duration then return pose() end
    local count = max(2, trunc(duration / (patrick and 2.45 or 2.05)))
    local position = t * count / duration
    local leg = min(count - 1, trunc(position))
    local phase = position - leg
    local from, to = waypoint(seed, leg, count, patrick), waypoint(seed, leg + 1, count, patrick)
    local dx, bits = to[1] - from[1], hash(seed + leg + 0x63d83595)
    local p = walkRoute(from, to, phase, abs(dx) > 31 and 2 or 1, (patrick and 4.2 or 5.4) + 0.45 * (bits % 5), bits)
    local previous = leg > 0 and clamp((from[1] - waypoint(seed, leg - 1, count, patrick)[1]) / 9, -1, 1) or 0
    p.turn = lerp(previous, clamp(dx / 9, -1, 1), ease(phase, 0, 0.22))
    if leg == count - 1 then p.turn = p.turn * (1 - ease(phase, 0.78, 1)) end
    return p
end
local function actorMotion(t, start, distance, miss, seed, patrick)
    local finish = start + (miss and 5 or 6.35)
    if t < start then return roam(t, start, seed, patrick) end
    if t < finish then return chase(t - start, distance, miss) end
    return roam(t - finish, 34 - finish, seed ~ 0x97b3, patrick)
end
local function gaze(eyes, target)
    local dx, dy = target[1] - eyes[1], target[2] - eyes[2]
    local scale = 1 / sqrt(dx * dx + dy * dy + 81)
    return {2 * dx * scale, 2.3 * dy * scale}
end
local function run(t, duration, dx, seed)
    local p = walkRoute(zero, {dx, 0}, t / duration, max(2, ceil(abs(dx) / 32)), 6.5, seed)
    p.turn = (dx > 0 and 1 or -1) * gesture(t, 0, 0.25, duration - 0.35, duration)
    return p
end
local function followRoute(t, distance, leader, seed)
    local delay, outward, back = leader and 0.45 or 1.45, leader and 3.6 or 4.3, leader and 6.6 or 7.1
    if t < back then return run(t - delay, outward, distance, seed) end
    local p = run(t - back, 4.2, -distance, seed ~ 0x3975)
    p.body[1] = p.body[1] + distance
    for _, foot in ipairs(p.feet) do foot[1] = foot[1] + distance end
    return p
end
local function pursuit(time, t, right)
    local e = {notice = 0, reach = 0, follow = 0, nod = 0, radius = 0, jet = 0, wake = 0, patrickAlarm = 0, spongeAlarm = 0}
    local seed = hash(trunc(time / 80))
    e.patrick = followRoute(t, right and 98 or -55, not right, seed)
    e.sponge = followRoute(t, right and 78 or -85, right, seed ~ 0x75a3)
    local p, s = point(e.patrick.body, 91, 174), point(e.sponge.body, 154, 171)
    local free = {164 + 37 * sin(time * 0.32), 142 + 13 * sin(time * 0.85)}
    local run, coast = ease(t, 0.6, 4.55), ease(t, 4.55, 7.2)
    local x = right and 167 + 80 * run + 13 * coast or 83 - 48 * run - 12 * coast
    e.swimming = mix(free, {x, 141 + 6 * sin(3 * t)}, ease(t, 0, 0.75) * (1 - ease(t, 7.25, 11.6)))
    local look = gesture(t, 3.7, 4.2, 5.1, 5.65)
    e.patrickGaze = mix(gaze(p, e.swimming), gaze(p, s), right and look * 0.55 or look)
    e.spongeGaze = mix(gaze(s, e.swimming), gaze(s, p), right and look or look * 0.55)
    if right then e.sponge.turn = e.sponge.turn - look else e.patrick.turn = e.patrick.turn + look end
    return e
end
local function encounter(view, time)
    local sequence, phase = trunc(time / 80), time % 80
    if phase < 12 then return pursuit(time, phase, sequence % 2 == 0) end
    local t, round = (phase - 12) % 34, sequence * 2 + trunc((phase - 12) / 34)
    local choice = ((round + 1) * 2654435761 & 0xffffffff) ~ (((round + 3) * 2246822519 & 0xffffffff) >> 11)
    local pFirst, miss = ((choice >> 13) & 1) ~= 0, round == 0 or (choice >> 22) % 3 == 0
    local start = 8 + 0.25 * ((choice >> 8) & 3)
    local localTime, next = t - start, miss and 2.9 or 6.6
    local pd, sd = pFirst and 18 or 14, pFirst and -9 or 16
    local patrick = actorMotion(t, start + (pFirst and 0 or next), pd, pFirst and miss, choice ~ 0xbeef, true)
    local sponge = actorMotion(t, start + (pFirst and next or 0), sd, not pFirst and miss, choice ~ 0x7215, false)
    local pContact, sContact = {130 + pd, 158}, {196 + sd, 168}
    local first, second = pFirst and pContact or sContact, pFirst and sContact or pContact
    local free = {164 + 37 * sin(time * 0.32), 142 + 13 * sin(time * 0.85)}
    local swimming = mix(free, point(first, -16, -5), ease(localTime, -1.3, 0.38))
    swimming = mix(swimming, first, ease(localTime, 0.38, 2.1))
    local direction = pFirst and 1 or -1
    local jet = miss and gesture(localTime, 1.76, 1.91, 2.06, 2.45) or 0
    if miss then
        swimming = mix(swimming, point(first, 24 * direction, -8), ease(localTime, 1.92, 2.15))
        swimming[2] = swimming[2] - 5 * ease(localTime, 2.15, 2.65)
    else
        swimming = mix(swimming, point(first, 15 * direction, -21), ease(localTime, 4.35, 5.18))
    end
    swimming = mix(swimming, point(second, -15, -6), ease(localTime, next - 0.72, next + 0.38))
    swimming = mix(swimming, second, ease(localTime, next + 0.38, next + 2.1))
    swimming = mix(swimming, point(second, -14 * direction, -22), ease(localTime, next + 4.35, next + 5.18))
    swimming = mix(swimming, free, ease(localTime, next + 5.18, next + 6.4))
    local witness = miss and gesture(localTime, 2.18, 2.5, 2.83, 3.16) or 0
    local b = t - 23
    local drift, notice = ease(b, 2.2, 8.7), gesture(b, 0.65, 1.15, 6.5, 7.1)
    local distance = swimStroke(time, 3.4, 0.55, 2.05, 27, 24, 0.4)
    local fish = anglerPose(view, time, distance)
    local pEyes, sEyes = point(patrick.body, 91, 174), point(sponge.body, 154, 171)
    local anchor = actorMotion(min(t, 25.2), start + (pFirst and next or 0), sd, not pFirst and miss, choice ~ 0x7215, false).body
    local bubble = {134 + anchor[1] * (1 - drift) - 30 * drift + 8 * sin(drift * 2 * pi),
                    178 + anchor[2] * (1 - drift) - (210 - view.top) * drift}
    local pLook = mix({patrick.turn, 0}, gaze(pEyes, fish), gesture(t, 1.1, 1.8, 4.7, 5.3))
    local sLook = mix({sponge.turn, 0}, gaze(sEyes, fish), gesture(t, 0.4, 0.9, 4.0, 4.6))
    pLook = mix(pLook, gaze(pEyes, sEyes), gesture(t, 4.9, 5.4, 6.9, 7.4))
    sLook = mix(sLook, gaze(sEyes, pEyes), gesture(t, 4.2, 4.7, 7.3, 7.9))
    pLook = mix(pLook, gaze(pEyes, first), pFirst and 0 or witness)
    sLook = mix(sLook, gaze(sEyes, first), pFirst and witness or 0)
    pLook = mix(pLook, gaze(pEyes, swimming), patrick.attention)
    sLook = mix(sLook, gaze(sEyes, swimming), sponge.attention)
    return {
        patrick = patrick, sponge = sponge, swimming = swimming, jet = jet, notice = notice, bubble = bubble, wake = direction * jet * 7,
        reach = gesture(b, 1.3, 2.2, 2.7, 3.55), follow = gesture(b, 2.3, 4.5, 6.3, 7.3),
        nod = gesture(t, 6.1, 6.45, 6.55, 7), radius = ease(b, 1.7, 2.55) * (4.5 + drift),
        patrickGaze = mix(pLook, gaze(pEyes, bubble), notice), spongeGaze = mix(sLook, gaze(sEyes, bubble), notice),
        patrickAlarm = 0, spongeAlarm = 0,
    }
end

local hookDuration = 10.5
local function patrickCenter(s, time)
    return point(s.patrick.body, 89 + 2 * s.notice, 185 + sin(time * 1.6) - 1.5 * s.follow)
end

local function hookSequence(s, view, now, start)
    local t, anchor = now - start, encounter(view, start)
    local weight = gesture(t, 0, 0.65, 9.65, hookDuration)
    local rest = 1 - weight
    local lift = ease(t, 2.65, 3.85) * (1 - ease(t, 4.5, 9.15))
    local lean, phase = gesture(t, 1.25, 2.5, 4.5, 8.6), t * 11
    s.patrickAlarm = gesture(t, 2.6, 2.88, 8.8, 9.6)
    s.spongeAlarm = gesture(t, 2.78, 3.03, 8.5, 9.6)
    local p = {anchor.patrick.body[1] + 10 * lean + 3 * lift * sin(3 * t), (view.top - 147) * lift}
    local b = {anchor.sponge.body[1] + 3 * s.spongeAlarm, -12 * rebound(t, 2.76, 0.62) - 5 * rebound(t, 3.5, 0.48)}
    local function stage(pose, at, alarm, phase)
        pose.body = mix(pose.body, at, weight)
        for i, side in ipairs(sides) do
            local kick = sin(phase + side * 1.4)
            pose.feet[i] = mix(pose.feet[i], point(at, side * alarm * (3 + 5 * kick), alarm * (3 * kick - 2)), weight)
        end
        pose.swing, pose.turn, pose.held, pose.bounce = pose.swing * rest, pose.turn * rest, pose.held * rest, pose.bounce * rest
        pose.armSway = pose.armSway * rest + alarm * 2 * sin(phase)
    end
    stage(s.patrick, p, s.patrickAlarm, phase)
    stage(s.sponge, b, s.spongeAlarm, phase + 1.4)
    for _, key in ipairs({"notice", "follow", "nod", "reach", "radius"}) do s[key] = s[key] * rest end
    local mouth, bite = point(patrickCenter(s, now), 3, -3), {anchor.patrick.body[1] + 102, 182}
    local tip = mix({bite[1], view.top - 22}, bite, ease(t, 0, 1.55))
    tip = mix(tip, mouth, ease(t, 2.25, 2.6))
    tip = mix(tip, {bite[1] + 5, view.top - 24}, ease(t, 4.4, 5.12))
    s.patrickGaze = mix(s.patrickGaze, gaze(point(mouth, 0, -9), tip), weight)
    s.spongeGaze = mix(s.spongeGaze, gaze(point(b, 154, 171), mouth), weight)
    return tip
end

local function drawHook(n, tip, foreground)
    if tip[2] < n.view.top - 8 then return end
    local steel = ink(143, 190, 203)
    if not foreground then
        local eye = point(tip, 9, -12)
        n:line({eye[1], n.view.top}, point(eye, 0, -2), current)
        n:fill(tip, {{8, -11}, {11, -11}, {11, 2}, {8, 2}}, steel)
        n:line(point(tip, 9, -10), point(tip, 9, 1), white)
        n:ring(eye, 2, 2, white, 10)
    else
        n:fill(tip, {{0, 0}, {4, 2}, {2, 2}, {3, 4}, {5, 4}, {7, 3}, {8, 1}, {8, 0},
                     {11, 0}, {11, 2}, {9, 5}, {6, 7}, {3, 7}, {0, 5}, {-1, 2}}, steel)
        n:path(tip, {{0, 0}, {0, 3}, {2, 5}, {5, 6}, {8, 4}, {9, 1}}, white)
    end
end

local function drawNet(n, hand, pose)
    local angle = 0.68 + 1.32 * min(0, pose.turn) + 0.43 * pose.swing + 0.12 * pose.armSway
    local s, c = sin(angle), cos(angle)
    local function at(h, w) return point(hand, h * s + w * c, -h * c + w * s) end
    n:line(at(-3, 0), at(24, 0), orange)
    n:curve(20, ice, function(t) return at(24 + 3 * sin(2 * pi * t), 8 + 8 * cos(2 * pi * t)) end)
    local depth, drag = 12 + 3 * pose.held - pose.bounce * 0.6, 2 - 2.5 * pose.swing - 1.5 * pose.armSway
    local function mesh(t, strand)
        local a = t * pi / 2
        return at(24 - depth * sin(a) * (1 - 0.18 * strand * strand), 8 + strand * 8 * (0.60 + 0.40 * cos(a)) + drag * t * t)
    end
    for strand = -1, 1 do n:curve(8, current, function(t) return mesh(t, strand) end) end
    n:curve(12, teal, function(t) return mesh(1, 2 * t - 1) end)
    for _, t in ipairs({0.4, 0.7}) do n:curve(6, teal, function(u) return mesh(t, 2 * u - 1) end) end
    return mesh(0.36, 0)
end

local function silhouette(n, at, start, curves, color, rim)
    local points = {start}
    for _, curve in ipairs(curves) do
        local first, second, ending = unpackTable(curve)
        for i = 1, 6 do
            local t = i / 6
            local u = 1 - t
            local a, b, c, d = u * u * u, 3 * u * u * t, 3 * u * t * t, t * t * t
            points[#points + 1] = {
                a * start[1] + b * first[1] + c * second[1] + d * ending[1],
                a * start[2] + b * first[2] + c * second[2] + d * ending[2],
            }
        end
        start = ending
    end
    n:fill(at, points, color)
    n:path(at, points, rim)
end

local function drawPatrick(n, time, scene)
    local p, c = scene.patrick, patrickCenter(scene, time)
    local flail = scene.patrickAlarm * (2 + 8 * sin(11 * time))
    local wave = 6 - 10 * scene.follow + sin(time * 1.6) - 9 * p.swing + 3 * p.armSway
    for i, side in ipairs(sides) do
        local foot = point(p.feet[i], 89 + side * 10, 203)
        n:oval(foot, 5, 7, rose)
        n:arc(foot, 5, 7, 0, pi, pink)
    end
    local net = drawNet(n, point(c, 26, -11 + wave), p)
    silhouette(n, c, {-14, -6}, {
        {{-14, -4}, {-18, -3}, {-23, -7 - 0.5 * flail}}, {{-30, -14 - flail}, {-29, -7 - flail}, {-25, -1}},
        {{-23, 3}, {-19, 5}, {-16, 6}}, {{-19, 16}, {-11, 20}, {0, 19}}, {{13, 19}, {20, 14}, {17, 4}},
        {{22, 2}, {28, -6 + wave}, {27, -11 + wave}}, {{26, -14 + wave}, {21, -7}, {15, -6}},
        {{11, -7}, {9, -16}, {7, -21}}, {{5, -28}, {8, -34}, {5, -33}},
        {{-3, -32}, {-10, -23}, {-12, -13}}, {{-13, -10}, {-13, -8}, {-14, -6}},
    }, peach, pink)
    silhouette(n, c, {-17, 7}, {
        {{-7, 12}, {9, 13}, {17, 7}}, {{18, 11}, {16, 16}, {14, 19}}, {{10, 21}, {5, 20}, {1, 18}},
        {{-4, 22}, {-11, 22}, {-15, 18}}, {{-17, 15}, {-18, 10}, {-17, 7}},
    }, teal, green)
    for _, side in ipairs(sides) do
        local flower = point(c, side * 10, 15)
        n:oval(flower, 4, 1, purple)
        n:oval(flower, 1, 3, purple)
        n:dot(flower, white)
        local eye = point(c, side * 4.6 + 2 + 1.5 * p.turn, -11)
        if blink(time, 1, 3.9, 0.17) then
            n:arc(eye, 4, 2, pi, 2 * pi, faceLine, 8)
        else
            n:oval(eye, 4, 6, white)
            local pupil = point(eye, unpackTable(scene.patrickGaze))
            n:oval(pupil, 2, 3, midnight)
            n:dot(point(pupil, 0, -1), white)
        end
        n:line(point(eye, -2, -9), point(eye, 1, -10), plum)
    end
    if scene.patrickAlarm > 0.25 then n:oval(point(c, 3, -3), 3, 4, midnight)
    else n:arc(point(c, 3 + p.turn, -3), 6, 3 + scene.notice, 0.05 * pi, 0.91 * pi, plum, 12) end
    n:arc(point(c, 3, 7), 2, 1, 0, pi, rose, 5)
    return net
end

local function drawSpongeBob(n, time, scene)
    local p, breathe = scene.sponge, sin(time * 1.85 + 0.8)
    local c = point(p.body, 157 - 2 * scene.reach, 184 + breathe + 2 * scene.nod)
    local net = zero
    for i, side in ipairs(sides) do
        local x = side * 9
        local shoe = point(p.feet[i], 157 + x, 209)
        n:line(point(c, x, 13), shoe, gold)
        n:oval(point(shoe, 0, -3), 2, 3, white)
        n:line(point(shoe, -1, -4), point(shoe, 1, -4), iris)
        n:oval(point(shoe, side * 2, 1), 5, 3, midnight)
        n:line(point(shoe, -3, 3), point(shoe, 4, 3), ice)
        local lift = (side < 0 and scene.reach or p.swing) + scene.spongeAlarm * (1 + 0.55 * sin(11 * time + side * 1.4))
        local elbow = point(c, side * (21 + 2 * lift), 8 - 5 * lift)
        local hand = point(c, side * (21 + 3 * lift), 11 - 16 * lift + breathe + side * 2.5 * p.armSway)
        if side > 0 then net = drawNet(n, hand, p) end
        n:line(point(c, side * 17, 1), elbow, gold)
        n:line(elbow, hand, gold)
        n:oval(hand, 2, 2, gold)
        n:line(hand, point(hand, side * 2, -3), butter)
        n:oval(point(c, side * 18, 2), 3, 3, white)
    end
    silhouette(n, c, {-21, -20}, {
        {{-23, -20}, {-23, -24}, {-19, -25}}, {{-15, -28}, {-13, -24}, {-9, -26}}, {{-5, -29}, {-2, -25}, {2, -27}},
        {{7, -30}, {10, -26}, {14, -27}}, {{20, -28}, {23, -24}, {22, -19}}, {{20, -15}, {23, -13}, {21, -9}},
        {{19, -5}, {22, -3}, {20, 2}}, {{20, 5}, {16, 7}, {12, 6}}, {{4, 5}, {-4, 8}, {-15, 6}},
        {{-20, 7}, {-22, 4}, {-21, 0}}, {{-19, -5}, {-23, -6}, {-21, -11}}, {{-19, -15}, {-23, -17}, {-21, -20}},
    }, lemon, butter)
    silhouette(n, c, {15, -25}, {
        {{16, -22}, {13, -19}, {15, -16}}, {{17, -12}, {13, -10}, {15, -6}}, {{17, -3}, {13, 1}, {14, 5}},
        {{19, 6}, {21, 3}, {20, 0}}, {{19, -4}, {22, -8}, {21, -11}}, {{20, -15}, {23, -20}, {21, -23}},
        {{20, -25}, {17, -26}, {15, -25}},
    }, ochre, gold)
    for _, side in ipairs(sides) do
        local eye = point(c, -3 + side * 5.5 + 1.6 * p.turn, -13)
        for lash = -1, 1 do n:line(point(eye, lash * 3, -5), point(eye, lash * 4, -8), pants) end
        if blink(time, 0.8, 4.7, 0.15) then
            n:arc(eye, 5, 3, pi, 2 * pi, faceLine, 9)
        else
            n:oval(eye, 6, 7, white)
            local pupil = point(eye, unpackTable(scene.spongeGaze))
            n:oval(pupil, 3, 4, iris)
            n:oval(pupil, 2, 3, midnight)
            n:dot(point(pupil, -1, -2), white)
        end
        n:oval(point(c, -3 + side * 11, -4), 3, 2, coral)
    end
    n:oval(point(c, -17, -21), 2, 1, pore)
    n:oval(point(c, 18, -16), 1, 2, pore)
    n:oval(point(c, 17, -3), 2, 1, pore)
    n:dot(point(c, -17, 1), pore)
    local face = point(c, p.turn, 0)
    if scene.spongeAlarm > 0.25 then n:oval(point(face, -3, -1), 4, 4, midnight)
    else silhouette(n, face, {-12, -4}, {{{-6, -1}, {1, 0}, {8, -5}}, {{4, 4}, {-6, 5}, {-12, -4}}}, midnight, pants) end
    for _, x in ipairs({-5, -1}) do n:oval(point(face, x, 0), 1, 2, white) end
    n:arc(point(face, -5, -8), 4, 2, 0, 1.1 * pi, pants, 8)
    local shorts = {{-17, 12}, {17, 10}, {16, 16}, {-15, 18}}
    n:fill(c, {{-18, 6}, {18, 5}, {17, 10}, {-17, 12}}, white)
    n:fill(c, shorts, midnight)
    n:path(c, shorts, purple)
    n:fill(c, {{-5, 7}, {-1, 7}, {-2, 10}, {0, 13}, {-3, 16}, {-6, 13}, {-4, 10}}, hotPink)
    n:line(point(c, 3, 12), point(c, 12, 11), ice)
    return net
end

local function drawGary(canvas, time)
    local shell, shellLight, spiral = ink(230, 110, 153), ink(255, 163, 186), ink(132, 55, 126)
    local crawl = time * 0.42
    local c = {canvas.view:spreadX(45) + 7 * sin(crawl), 233}
    local n = canvas:mirror(c[1], cos(crawl) < 0)
    n:oval(c, 15, 4, deepTeal)
    n:oval(point(c, 0, 1), 14, 2, teal)
    n:oval(point(c, -4, -8), 9, 9, spiral)
    n:oval(point(c, -4, -9), 8, 8, shell)
    n:arc(point(c, -4, -9), 7, 7, pi, 1.6 * pi, shellLight, 7)
    n:path(c, {{-8, -12}, {-5, -14}, {-1, -12}, {0, -9}, {-2, -6}, {-5, -6}, {-7, -8}, {-6, -10}, {-4, -10}}, spiral)
    n:oval(point(c, 9, -3), 5, 4, teal)
    for _, side in ipairs(sides) do
        local eye = point(c, 11 + side * 4, -14 + side * sin(time * 2))
        n:line(point(c, 9 + side * 2, -3), eye, green)
        n:oval(eye, 3, 3, green)
        n:oval(point(eye, 1, 0), 1, 2, faceLine)
        n:dot(point(eye, 0, -1), white)
    end
end

local function drawMrKrabs(n, time)
    local red, clawLight, shirt, belt = ink(210, 55, 79), ink(255, 115, 110), ink(89, 172, 223), ink(60, 47, 123)
    local feet = {n.view:spreadX(222) + 4 * sin(time * 0.85), 237}
    local c = point(feet, 0, -10 + 0.8 * sin(time * 3.5))
    for _, side in ipairs(sides) do
        local foot = point(feet, side * 7, 0)
        n:line(point(c, side * 5, 4), foot, red)
        n:oval(foot, 3, 2, clawLight)
        local claw = point(c, side * 15, -7 + 2 * sin(time * 2.8 + side))
        n:line(point(c, side * 7, -2), claw, red)
        local pincer = {{-4, 2}, {-5, -1}, {-3, -6}, {0, -7}, {2, -3}, {5, -5}, {6, -1}, {3, 3}, {0, 4}, {-4, 2}}
        for _, p in ipairs(pincer) do p[1] = p[1] * side end
        n:fill(claw, pincer, red)
        n:path(claw, pincer, clawLight)
    end
    n:oval(point(c, 0, 2), 10, 5, belt)
    n:oval(point(c, 0, -1), 10, 5, shirt)
    n:oval(point(c, 0, -6), 8, 6, red)
    n:arc(point(c, 1, -5), 4, 2, 0, pi, clawLight, 6)
    for _, side in ipairs(sides) do
        local eye = point(c, side * 3.5, -16 + side * 0.55)
        n:line(point(c, side * 3, -7), eye, red)
        n:oval(eye, 2, 5, white)
        n:oval(point(eye, 0, 1), 1, 2, midnight)
    end
    n:dot(point(c, 0, 1), gold)
end

local function drawSquidward(n, time)
    local skin, shade, polo, collar = ink(115, 199, 179), ink(67, 138, 139), ink(179, 116, 71), ink(227, 162, 96)
    local sway, feet = 2 * sin(time * 1.2), {n.view:spreadX(264), 237}
    local c = point(feet, sway, -13)
    for i = 0, 3 do
        local x = (i - 1.5) * 4.2
        local toe, ankle = point(feet, x + 1.4 * sin(time * 2.1 + i), -(i % 2)), point(c, x * 0.65, 8)
        n:line(point(c, x * 0.48, 2), ankle, shade)
        n:line(ankle, toe, skin)
        n:oval(toe, 2, 1, skin)
    end
    for _, side in ipairs(sides) do
        local hand = point(c, side * 9, 6 + side * sway)
        n:line(point(c, side * 4, -2), hand, shade)
        n:oval(hand, 2, 1, skin)
    end
    n:fill(c, {{-5, -4}, {5, -4}, {7, 4}, {-7, 4}}, polo)
    n:line(point(c, -4, -3), point(c, 4, -3), collar)
    n:oval(point(c, 0, -13), 8, 9, shade)
    n:oval(point(c, 0, -15), 8, 8, skin)
    for _, side in ipairs(sides) do
        local eye = point(c, side * 3, -12)
        n:oval(eye, 3, 4, lemon)
        n:oval(point(eye, 0, 1), 1, 2, rose)
        n:line(point(eye, -2, -2), point(eye, 2, -2), shade)
    end
    n:arc(point(c, 1, -5), 3, 2, pi, 2 * pi, shade, 6)
    n:oval(point(c, 1, -8), 3, 5, shade)
    n:oval(point(c, 1, -9), 2, 4, skin)
    n:dot(point(c, -3, -19), shade)
    n:dot(point(c, 2, -20), shade)
end

local function draw(tick, isClose)
    local time, view = f32(tick / 60), isClose == false and wide or close
    local n = setmetatable({view = view}, Canvas)
    for i = 1, width * height do pixels[i] = 0 end
    drawWater(n, time)
    drawSchool(n, time)
    drawSurfaceSwimmers(n, time)
    local pass = depthPass(time)
    local showShark = pass.active and pass.phase >= 0 and pass.phase < 8.5
    if showShark and pass.phase < 3.15 then drawShark(n, pass) end
    drawPufferfish(n, time)
    drawKelp(n, time)
    drawAngelfish(n, time)
    drawClownfish(n, time)
    drawReefFish(n, time)
    drawFastFish(n, time)
    drawAnglerfish(n, time)
    drawVioletJelly(n, {view:spreadX(183) + 13 * sin(time * 0.55), view:spreadY(104) + 7 * sin(time * 1.4)}, time * 3)
    drawJelly(n, {swimX(view, time, 23, 6), view:spreadY(92) + 12 * sin(time * 0.72)}, true, 8, time * 2)
    local scene = encounter(view, time)
    local start = time < 18 and -1 or 18 + floor((time - 18) / 57) * 57
    local hook = {0, view.top - 24}
    if start >= 0 and time - start < hookDuration then
        hook = hookSequence(scene, view, time, start)
        drawHook(n, hook, false)
    end
    local patrickNet, spongeNet = drawPatrick(n, time, scene), drawSpongeBob(n, time, scene)
    drawGary(n, time)
    drawMrKrabs(n, time)
    drawSquidward(n, time)
    drawHook(n, hook, true)
    local heldP, heldS = scene.patrick.held, scene.sponge.held
    local caught, bounce = heldP + heldS, scene.patrick.bounce + scene.sponge.bounce
    local jelly = {
        scene.swimming[1] * (1 - caught) + patrickNet[1] * heldP + spongeNet[1] * heldS,
        scene.swimming[2] * (1 - caught) + patrickNet[2] * heldP + spongeNet[2] * heldS - bounce,
    }
    drawJelly(n, jelly, false, 8 - 4 * caught, time * 3 + 1, scene.jet + 0.13 * bounce, scene.wake)
    if scene.radius >= 1 then
        n:bubble(scene.bubble, scene.radius, scene.radius)
        n:ring(scene.bubble, scene.radius, scene.radius, current)
        n:arc(scene.bubble, scene.radius, scene.radius, 1.12 * pi, 1.48 * pi, white, 6)
    end
    if showShark and pass.phase >= 3.15 then drawShark(n, pass) end
end

local rows, rowFormat = {}, "<" .. string.rep("I2", width)
local function serialize()
    for y = 0, height - 1 do
        rows[y + 1] = pack(rowFormat, unpackTable(pixels, y * width + 1, (y + 1) * width))
    end
    return table.concat(rows)
end

return draw, serialize
