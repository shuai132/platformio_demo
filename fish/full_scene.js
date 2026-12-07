"use strict";

const {width: W = 240, height: H = 135} = globalThis.aquariumFrameSize || {};
const sceneW = 280, sceneH = 240;
const {abs, ceil, cos, floor, fround, min, max, sin, sqrt, trunc, imul} = Math;
const pi = fround(Math.PI);
const origin = [0, 0];
const sides = [-1, 1];

const point = (a, x, y) => [fround(fround(a[0]) + fround(x)), fround(fround(a[1]) + fround(y))];
const lerp = (a, b, t) => a + (b - a) * t;
const mix = (a, b, t) => [lerp(a[0], b[0], t), lerp(a[1], b[1], t)];
const clamp = (x, lo = 0, hi = 1) => min(hi, max(lo, x));
const round = x => x < 0 ? -floor(0.5 - x) : floor(0.5 + x);
const ease = (x, a, b) => {
  const u = clamp((x - a) / (b - a));
  return u * u * (3 - 2 * u);
};
const gesture = (x, a, b, c, d) => ease(x, a, b) - ease(x, c, d);

function blink(time, offset, period, duration) {
  return fround(fround(time + fround(offset)) % fround(period)) < fround(duration);
}

function ink(r, g, b, brightness = 255) {
  return ((r * brightness / 255) >> 3) << 11 |
         ((g * brightness / 255) >> 2) << 5 |
         ((b * brightness / 255) >> 3);
}

const cyan = ink(105, 255, 248), purple = ink(218, 139, 255), gold = ink(255, 223, 99);
const pink = ink(255, 145, 187), green = ink(115, 250, 153), white = ink(222, 255, 245);
const current = ink(47, 147, 161), teal = ink(55, 203, 160), orange = ink(255, 165, 105);
const cobalt = ink(47, 123, 209), violet = ink(101, 76, 183), deepTeal = ink(37, 137, 159);
const vermilion = ink(239, 108, 51), darkEye = ink(21, 29, 55);
const faceLine = ink(65, 39, 53), coral = ink(245, 126, 148), iris = ink(46, 158, 218);
const pants = ink(175, 103, 54), pore = ink(202, 151, 49), plum = ink(121, 41, 118);
const hotPink = ink(255, 91, 181), ice = ink(100, 249, 255), midnight = ink(34, 28, 74);
const peach = ink(255, 149, 177), rose = ink(223, 84, 146), lemon = ink(255, 217, 67);
const butter = ink(255, 244, 141), ochre = ink(235, 152, 45);

class Viewport {
  constructor(scalePixels) {
    this.scalePixels = scalePixels;
    this.width = ceil(W * sceneH / scalePixels);
    this.height = ceil(H * sceneH / scalePixels);
    this.left = trunc((sceneW - this.width) / 2);
    this.right = this.left + this.width;
    this.top = sceneH - this.height;
  }

  scale(x) { return trunc(x * this.scalePixels / sceneH); }
  xPixel(x) { return this.scale(x - this.left); }
  yPixel(y) { return this.scale(y - this.top); }
  spreadX(x) { return x + this.left + x * (this.width - sceneW) / sceneW; }
  spreadY(y) { return y + this.top + y * (this.height - sceneH) / sceneH; }
}

const close = new Viewport(trunc(H * 5 / 4));
const wide = new Viewport(H);
const framebuffer = new Uint16Array(globalThis.aquariumFramebuffer);

class Canvas {
  constructor(pixels, view, axis = null) {
    this.pixels = pixels;
    this.view = view;
    this.axis = axis;
  }

  mirroredAt(x, mirror) {
    return new Canvas(this.pixels, this.view, mirror ? 2 * this.view.xPixel(round(x)) : null);
  }

  reflect(x) { return this.axis === null ? x : this.axis - x; }
  pixel(p) { return [this.reflect(this.view.xPixel(round(p[0]))), this.view.yPixel(round(p[1]))]; }

  span(left, right, y, color) {
    if (y < 0 || y >= H) return;
    if (this.axis !== null) [left, right] = [this.reflect(right - 1), this.reflect(left) + 1];
    left = max(left, 0);
    right = min(right, W);
    if (left < right) this.pixels.fill(color, y * W + left, y * W + right);
  }

  linePixels([x, y], [endX, endY], color) {
    const dx = abs(endX - x), dy = -abs(endY - y);
    const sx = x < endX ? 1 : -1, sy = y < endY ? 1 : -1;
    let error = dx + dy;
    for (;;) {
      if (x >= 0 && x < W && y >= 0 && y < H) this.pixels[y * W + x] = color;
      if (x === endX && y === endY) return;
      const twice = 2 * error;
      if (twice >= dy) { error += dy; x += sx; }
      if (twice <= dx) { error += dx; y += sy; }
    }
  }

  line(a, b, color) { this.linePixels(this.pixel(a), this.pixel(b), color); }

  dot(p, color) {
    const [x, y] = this.pixel(p);
    if (x >= 0 && x < W && y >= 0 && y < H) this.pixels[y * W + x] = color;
  }

  oval(p, rx, ry, color) { this.ovalAt(p, 0, 0, rx, ry, color); }

  ovalAt(p, offsetX, offsetY, rx, ry, color) {
    const {view} = this;
    const x = view.xPixel(round(p[0])) + view.scale(offsetX);
    const y = view.yPixel(round(p[1])) + view.scale(offsetY);
    rx = view.scale(rx);
    ry = view.scale(ry);
    for (let dy = -ry; dy <= ry; ++dy) {
      const t = ry ? fround(dy / ry) : 0;
      const dx = round(fround(rx * fround(sqrt(fround(1 - fround(t * t))))));
      this.span(x - dx, x + dx + 1, y + dy, color);
    }
  }

  fill(at, polygon, color) {
    const {view} = this;
    const crossings = [];
    const points = polygon.map(p => [fround(at[0] + p[0]), fround(at[1] + p[1])]);
    let top = sceneH, bottom = view.top;
    for (let i = 0; i < points.length; ++i) {
      const a = points[i], b = points[(i + 1) % points.length];
      const from = max(view.top, ceil(min(a[1], b[1])));
      const to = min(sceneH, ceil(max(a[1], b[1])));
      if (from >= to) continue;
      const dx = fround(b[0] - a[0]), dy = fround(b[1] - a[1]);
      top = min(top, from);
      bottom = max(bottom, to);
      // Store only the rows crossed by this edge.
      for (let y = from; y < to; ++y) {
        if (view.yPixel(y) === view.yPixel(y + 1)) continue;
        const x = fround(a[0] + fround(fround(fround(y - a[1]) * dx) / dy));
        if (crossings[y]) crossings[y].push(x);
        else crossings[y] = [x];
      }
    }
    for (let y = top; y < bottom; ++y) {
      const row = crossings[y];
      if (!row || row.length < 2) continue;
      if (row.length > 2) row.sort((a, b) => a - b);
      else if (row[0] > row[1]) {
        const first = row[0];
        row[0] = row[1];
        row[1] = first;
      }
      const from = view.yPixel(y), to = view.yPixel(y + 1);
      for (let i = 1; i < row.length; i += 2) {
        const left = view.xPixel(ceil(row[i - 1]));
        const right = view.xPixel(ceil(row[i]));
        for (let line = from; line < to; ++line) this.span(left, right, line, color);
      }
    }
  }

  stroke(segments, color, sample) {
    let previous = this.pixel(sample(0));
    for (let i = 1; i <= segments; ++i) {
      const next = this.pixel(sample(i));
      this.linePixels(previous, next, color);
      previous = next;
    }
  }

  path(at, polygon, color) {
    this.stroke(polygon.length - 1, color, i => point(at, ...polygon[i]));
  }

  curve(segments, color, sample) {
    this.stroke(segments, color, i => sample(fround(i / segments)));
  }

  arc(at, rx, ry, start, end, color, segments = 16) {
    this.curve(segments, color, t => {
      const angle = fround(start + fround(fround(end - start) * t));
      return point(at, fround(rx * fround(cos(angle))), fround(ry * fround(sin(angle))));
    });
  }

  ring(at, rx, ry, color, segments = 16) { this.arc(at, rx, ry, 0, 2 * pi, color, segments); }

  bubble(at, rx, ry) {
    const {view} = this;
    const left = max(view.left, ceil(at[0] - rx)), right = min(view.right - 1, floor(at[0] + rx));
    const top = max(view.top, ceil(at[1] - ry)), bottom = min(sceneH - 1, floor(at[1] + ry));
    for (let y = top; y <= bottom; ++y) {
      const ny = (y - at[1]) / ry;
      for (let x = left; x <= right; ++x) {
        const nx = (x - at[0]) / rx, r2 = nx * nx + ny * ny;
        if (r2 > 1) continue;
        const column = this.reflect(view.xPixel(x));
        if (column < 0 || column >= W) continue;
        const light = max(0, 0.7 * sqrt(1 - r2) - 0.42 * nx - 0.57 * ny);
        const tint = ink(56, 186, 225, 9 + trunc(48 * light * light));
        const index = view.yPixel(y) * W + column;
        const old = this.pixels[index];
        this.pixels[index] = max(old & 0xf800, tint & 0xf800) | max(old & 0x7e0, tint & 0x7e0) | max(old & 31, tint & 31);
      }
    }
  }
}

function drawWater(n, time) {
  const v = n.view;
  for (let i = 0; i < 13; ++i) {
    const drift = (time * (7 + i % 4) + i * 53) % (v.height + 16);
    const center = [v.spreadX(23 + i * 43 % 237) + 4 * sin(time + i), sceneH + 8 - drift];
    const r = 2.4 + i % 5 * 0.98, h = r * (1 + 0.11 * sin(time * 2 + i));
    n.bubble(center, r, h);
    n.ring(center, r, h, current, 12);
    n.arc(center, r, h, 0.08, 0.68 * pi, cyan, 6);
    if (r > 4) {
      n.arc(point(center, -0.7, -0.6), r * 0.58, h * 0.61, 1.04 * pi, 1.48 * pi, white, 5);
      n.dot(point(center, r * 0.42, h * 0.45), teal);
    } else {
      n.dot(point(center, -r * 0.56, -h * 0.61), cyan);
    }
  }
}

function drawKelp(n, time) {
  const deep = ink(17, 74, 83), jade = ink(28, 132, 109), blade = ink(51, 177, 132);
  const amber = ink(229, 164, 93), tipPink = ink(234, 131, 145);
  const bed = [[7, 49, 9, 5, false], [40, 39, -8, 6, false], [204, 47, 12, 5, false],
               [260, 60, -9, 6, false], [20, 61, 9, 6, true], [51, 32, 8, 5, true],
               [227, 82, 7, 7, false], [246, 54, 9, 6, true], [269, 35, -5, 5, false]];
  for (const [x, h, lean, width, leaves] of bed) {
    const phase = time * 1.4 + x * 0.17;
    const stem = t => [n.view.spreadX(x) + t * (lean + 7 * sin(phase + 4 * t)), 241 - h * t];
    const outline = new Array(22), ridge = [];
    for (let j = 0; j <= 10; ++j) {
      const t = j * 0.1, base = stem(t);
      const w = (leaves ? 2.3 : width) * (0.2 * (1 - t) + sin(pi * t)) * (0.86 + 0.14 * cos(phase + 7 * t));
      outline[j] = point(base, -w, 0);
      outline[21 - j] = point(base, w, 0);
      ridge.push(point(base, -0.25 * w, 0));
    }
    n.fill(origin, outline, x % 2 ? deep : jade);
    n.path(origin, ridge, leaves ? blade : teal);
    if (!leaves) continue;
    for (let j = 0; j < 5; ++j) {
      const root = stem(0.13 + j * 0.145), w = (j % 2 ? 1 : -1) * (14 - j + 2 * sin(phase + j));
      n.fill(root, [[0, 0], [0.2 * w, -7], [0.66 * w, -13], [w, -14], [w, -9], [0.76 * w, -4], [0.4 * w, -1]], j % 2 ? jade : blade);
      n.line(point(root, 0.18 * w, -2), point(root, 0.78 * w, -10), teal);
    }
  }
  for (const [x, y, height, leaves] of [[78, 241, 16, 3], [117, 240, 25, 5], [142, 241, 11, 3], [176, 240, 20, 4]]) {
    const root = [n.view.spreadX(x), y], sway = sin(time * 1.2 + x * 0.09);
    for (let j = 0; j < leaves; ++j) {
      const fan = 2 * j / (leaves - 1) - 1, h = height * (1 - 0.4 * abs(fan)), dx = fan * h * 0.68 + sway * 2;
      const tip = [dx, -h];
      n.fill(root, [[fan * 2, 0], [dx * 0.28 - 2, -h * 0.42], [dx * 0.72 - 1, -h * 0.78],
                    tip, [dx * 0.66 + 2, -h * 0.64], [dx * 0.28 + 1, -h * 0.23]], j % 2 ? deep : jade);
      if (height >= 20 && (j === 1 || j === leaves - 1)) n.oval(point(root, ...tip), 1, 1, j === 1 ? tipPink : amber);
    }
  }
}

function hash(seed) {
  seed = imul(seed ^ (seed >>> 16), 0x7feb352d);
  seed = imul(seed ^ (seed >>> 15), 0x846ca68b);
  return (seed ^ (seed >>> 16)) >>> 0;
}

function swimX(view, time, originX, velocity) {
  const start = view.spreadX(originX), margin = 42, right = velocity > 0;
  const base = right ? start - view.left + margin : view.right + margin - start;
  const travel = (base + time * abs(velocity)) % (view.width + 2 * margin);
  return right ? travel - margin + view.left : view.right + margin - travel;
}

function swimStroke(time, [period, pushTime, glideTime, coast, boostSpeed, offset]) {
  const elapsed = time + offset, cycles = floor(elapsed / period);
  const phase = elapsed - cycles * period;
  const push = min(1, phase / pushTime), glide = clamp((phase - pushTime) / glideTime);
  const swept = u => u * u * u * (1 - 0.5 * u);
  const boost = cycles * (pushTime + glideTime) * 0.5 + pushTime * swept(push) + glideTime * (glide - swept(glide));
  return [coast * elapsed + boostSpeed * boost, 0.45 * sin(elapsed * 3) + 16 * push * (1 - push) * sin(4 * pi * push)];
}

const anglerRhythm = [3.4, 0.55, 2.05, 27, 24, 0.4];
const clownRhythm = [1.45, 0.24, 0.46, 17, 36, 0.62];
const tangRhythm = [2.14, 0.32, 1.25, 29, 49, 1.07];
const fastRhythm = [1.65, 0.36, 0.96, 105, 115, 0.20];
const anglerRoute = [130, 117, 31, 0x9123, true];

function route(view, time, distance, [startX, depth, range, seed, startsRight]) {
  const margin = 42, crossing = view.width + 2 * margin, stride = crossing + 10 + seed % 23;
  const start = view.spreadX(startX);
  const travel = (startsRight ? start - view.left + margin : view.right + margin - start) + distance;
  const pass = floor(travel / stride), along = travel - pass * stride;
  const right = pass === 0 ? startsRight : (pass % 2 === 0) !== (hash(seed + floor((pass - 1) / 2)) % 2 !== 0);
  const x = right ? view.left - margin + along : view.right + margin - along;
  const bits = hash(seed ^ imul(pass, 0x9e3779b9)), u = min(1, along / crossing);
  const entry = (bits & 255) / 127.5 - 1, exit = ((bits >>> 8) & 255) / 127.5 - 1;
  const arc = ((bits >>> 16) & 255) / 127.5 - 1;
  const lane = depth + range * (entry + (exit - entry) * u + 1.6 * arc * u * (1 - u));
  return [[x, view.spreadY(lane) + 3 * sin(time * 1.4 + seed % 11)], right];
}

function drawAnglerfish(canvas, time) {
  const skin = ink(50, 57, 133), cheek = ink(74, 112, 178), outline = ink(139, 164, 241);
  const mouth = ink(13, 16, 44), teeth = ink(255, 236, 180);
  const [distance, wag] = swimStroke(time, anglerRhythm);
  const [c, right] = route(canvas.view, time, distance, anglerRoute);
  const n = canvas.mirroredAt(c[0], !right);
  const tail = [[-17, 0], [-33, -9 + wag], [-29, wag], [-33, 9 + wag], [-17, 2], [-17, 0]];
  const dorsal = [[-16, -6], [-14, -15], [-9, -12], [-6, -20], [0, -15], [3, -11]];
  const head = [[-22, 0], [-17, -8], [-9, -14], [2, -17], [12, -16], [19, -12], [23, -6], [24, 2],
                [21, 9], [15, 14], [6, 16], [-5, 13], [-15, 8], [-20, 4], [-22, 0]];
  const face = [[-15, -5], [-7, -12], [3, -15], [12, -14], [19, -10], [22, -5], [22, 4], [14, 9], [4, 9], [-7, 6], [-14, 1]];
  const grin = [[0, 3], [7, 1], [15, 0], [22, 3], [20, 8], [15, 12], [7, 12], [2, 9], [0, 3]];
  n.fill(c, tail, cheek);
  n.path(c, tail, outline);
  n.fill(c, dorsal, skin);
  n.path(c, dorsal, outline);
  n.fill(c, head, skin);
  n.fill(c, face, cheek);
  n.path(c, head, outline);
  n.fill(c, grin, mouth);
  n.path(c, grin, skin);
  for (const tooth of [[[4, 2], [8, 1], [7, 6]], [[10, 1], [15, 0], [14, 6]],
                       [[17, 1], [21, 2], [19, 7]], [[12, 11], [15, 7], [17, 10]]]) n.fill(c, tooth, teeth);

  const eye = point(c, 11, -8);
  n.ovalAt(eye, -2, 0, 6, 5, skin);
  n.oval(eye, 4, 4, white);
  n.ovalAt(eye, 2, 0, 2, 3, darkEye);
  n.ovalAt(eye, 2, -2, 0, 0, white);
  n.path(c, [[-7, -3], [-10, -1], [-10, 2], [-8, 5]], outline);
  n.dot(point(c, -14, -3), cyan);
  n.dot(point(c, -11, -6), outline);
  const lx = 25 + 2 * sin(time * 4), ly = -22 + 2 * sin(time * 4 + 0.8);
  n.curve(9, outline, t => {
    const u = 1 - t;
    return point(c, 6 * u * u + 29 * u * t + lx * t * t, -15 * u * u - 76 * u * t + ly * t * t);
  });
  const lamp = point(c, lx, ly), glow = fround(0.5 - 0.5 * fround(cos(fround(time * fround(2 * pi / fround(3.2))))));
  const radius = round(5 + 3 * glow);
  n.oval(lamp, radius, radius, ink(104, 64, 40, 40 + trunc(fround(215 * glow))));
  n.oval(lamp, 4, 4, ink(255, 223, 99, 85 + trunc(fround(170 * glow))));
  n.oval(point(lamp, -1, -1), 2, 2, ink(255, 249, 211, 100 + trunc(fround(155 * glow))));
}

function drawAngelfish(canvas, time) {
  const [c, right] = route(canvas.view, time, 21 * time, [55, 126, 28, 0x36f1, true]);
  const n = canvas.mirroredAt(c[0], !right), f = 2 * sin(time * 8);
  const outline = [[15, 0], [8, -6], [3, -17], [-5, -11], [-11, -3], [-20 + f, -7],
                   [-18 + f, 7], [-11, 3], [-4, 9], [-1, 15], [7, 6], [15, 0]];
  n.fill(c, outline, violet);
  n.path(c, outline, purple);
  n.path(c, [[4, -11], [-1, -4], [-2, 3], [2, 10]], cyan);
  n.dot(point(c, 8, -1), white);
}

function drawPufferfish(canvas, time) {
  const rim = ink(142, 73, 69), rust = ink(197, 105, 62), skin = ink(249, 175, 75);
  const cream = ink(255, 230, 169), glint = ink(255, 211, 117), blush = ink(238, 130, 111);
  const [c, right] = route(canvas.view, time, 23 * time, [220, 121, 21, 0x85a13, false]);
  const n = canvas.mirroredAt(c[0], !right), wag = 1.6 * sin(time * 6);
  const tail = [[-10, 0], [-20, -5 + wag], [-18, wag], [-20, 5 + wag], [-10, 2], [-10, 0]];
  const spines = [[-13, -2], [-15, -7], [-10, -7], [-10, -11], [-5, -10], [-3, -15], [0, -11],
                  [5, -14], [6, -10], [11, -10], [12, -5], [0, 0], [-13, -2]];
  n.fill(c, tail, rust);
  n.path(c, tail, glint);
  n.fill(c, spines, rust);
  n.path(c, spines, glint);
  n.oval(c, 13, 12, rim);
  n.oval(point(c, 0, -1), 12, 10, skin);
  n.oval(point(c, 1, 3), 10, 7, cream);
  for (const p of [[-8, -5], [-5, -7], [-3, -4], [0, -8]]) n.dot(point(c, ...p), rust);
  n.oval(point(c, -6, 3 + 0.35 * wag), 3, 2, rust);
  n.dot(point(c, -6, 2 + 0.35 * wag), glint);
  const eye = point(c, 4, -3);
  if (blink(time, 0.4, 4.8, 0.12)) {
    n.line(point(eye, -2, 0), point(eye, 2, 0), darkEye);
  } else {
    n.oval(eye, 4, 4, darkEye);
    n.dot(point(eye, 1, -1), white);
  }
  n.oval(point(c, 2, 2.8), 2, 1, blush);
  n.path(c, [[7, 3], [8.5, 4.4], [10, 3.3]], rim);
}

function drawClownfish(canvas, time) {
  const [distance, wag] = swimStroke(time, clownRhythm);
  const [c, right] = route(canvas.view, time, distance, [211, 51, 24, 0xa52d, false]);
  const n = canvas.mirroredAt(c[0], right);
  n.oval(c, 12, 7, vermilion);
  n.fill(c, [[11, 0], [20, -6 + wag], [20, 6 + wag], [11, 0]], orange);
  n.arc(point(c, 1, 0), 4, 7, 0.52 * pi, 1.48 * pi, white, 9);
  n.arc(point(c, 8, 0), 3, 5, 0.55 * pi, 1.45 * pi, gold, 7);
  n.dot(point(c, -7, -1), white);
}

function drawReefFish(canvas, time) {
  const [distance, wag] = swimStroke(time, tangRhythm);
  const [tang, right] = route(canvas.view, time, distance, [266, 84, 34, 0xc3a9, false]);
  let n = canvas.mirroredAt(tang[0], right);
  n.fill(tang, [[10, 0], [22, -6 + wag], [20, 0], [22, 6 + wag]], gold);
  n.oval(tang, 13, 8, cobalt);
  n.arc(point(tang, 3, -1), 8, 4, 0.8 * pi, 2.15 * pi, darkEye, 12);
  n.line(point(tang, 6, 2), point(tang, 11, 0), darkEye);
  n.dot(point(tang, -9, -2), white);
  const [c, butterflyRight] = route(canvas.view, time, 25 * time, [21, 76, 30, 0x512b, true]);
  n = canvas.mirroredAt(c[0], !butterflyRight);
  const flick = 2 * sin(time * 7);
  n.fill(c, [[-8, 0], [-16, -5 + flick], [-16, 5 + flick]], orange);
  n.fill(c, [[17, 2], [8, -3], [4, -9], [-4, -10], [-10, -4], [-10, 3], [-3, 9], [5, 7], [9, 3]], gold);
  n.line(point(c, 4, -7), point(c, 7, 4), darkEye);
  n.dot(point(c, 6, -2), white);
  n.oval(point(c, -6, -3), 2, 2, darkEye);
}

function drawFastFish(canvas, time) {
  const silver = ink(159, 205, 222);
  const [distance, wag] = swimStroke(time, fastRhythm);
  const [c, right] = route(canvas.view, time, distance, [106, 71, 53, 0x4a73, true]);
  const n = canvas.mirroredAt(c[0], !right), tip = wag + 0.8 * sin(time * 13);
  n.fill(c, [[-14, 0], [-25, -7 + tip], [-22, tip], [-25, 7 + tip]], cobalt);
  n.fill(c, [[-4, -3], [1, -8], [6, -4]], violet);
  n.fill(c, [[17, 0], [8, -4], [-2, -5], [-9, -3], [-16, 0], [-8, 3], [5, 4], [13, 2]], cobalt);
  n.path(c, [[-11, 1], [-3, 2], [5, 2], [13, 1]], silver);
  n.dot(point(c, 10, -1), white);
}

function drawSchool(canvas, time) {
  for (let i = 0; i < 5; ++i) {
    const [c, right] = route(canvas.view, time, time * (29 + (i * 5) % 7),
                            [45 + 31 * i, 37 + 8 * i, 18, 0x991d + 137 * i, i % 2 === 0]);
    const n = canvas.mirroredAt(c[0], !right), flick = 1.4 * sin(time * 9 + i);
    n.oval(c, 5, 2, deepTeal);
    n.line(point(c, -2, 0), point(c, 3, 0), cyan);
    n.path(c, [[-5, 0], [-10, -3 + flick], [-10, 3 + flick], [-5, 0]], teal);
  }
}

function drawVioletJelly(n, c, phase) {
  const shadow = ink(51, 34, 106), lavender = ink(122, 76, 180), fringe = ink(94, 69, 159);
  const shimmer = ink(179, 217, 255), softSpot = ink(212, 156, 249);
  const pulse = sin(phase), width = 16 * (1 + 0.12 * pulse), height = 13 * (1 - 0.08 * pulse);
  for (let strand = -2; strand <= 2; ++strand) {
    const reach = 32 - 4 * abs(strand) + 1.5 * pulse;
    n.curve(9, abs(strand) === 2 ? fringe : strand ? purple : shimmer,
            t => point(c, strand * width * 0.31 + 5 * t * sin(phase - 6 * t + strand * 0.8), reach * t));
  }
  const dome = [[-1, 0], [-0.95, -0.36], [-0.8, -0.67], [-0.58, -0.86], [-0.3, -0.97], [0, -1],
                [0.3, -0.97], [0.58, -0.86], [0.8, -0.67], [0.95, -0.36], [1, 0], [0.82, 0.14],
                [0.54, 0.09], [0.26, 0.18], [0, 0.1], [-0.26, 0.18], [-0.54, 0.09], [-0.82, 0.14], [-1, 0]];
  const bell = dome.map(([x, y]) => [width * x, height * y]);
  n.fill(c, bell, shadow);
  n.arc(point(c, 0, -1), width * 0.85, height * 0.68, 1.1 * pi, 1.86 * pi, lavender, 9);
  n.path(c, bell, purple);
  n.arc(point(c, 0, -1), width * 0.88, height * 0.86, 1.12 * pi, 1.53 * pi, shimmer, 7);
  for (const [x, y] of [[-0.48, -0.37], [-0.07, -0.64], [0.37, -0.42]]) {
    const p = point(c, width * x, height * y);
    n.oval(p, 2, 2, softSpot);
    n.dot(p, white);
  }
  for (const [x, y] of [[-0.66, -0.11], [-0.27, -0.18], [0.12, -0.24], [0.53, -0.65], [0.67, -0.18]])
    n.dot(point(c, width * x, height * y), shimmer);
}

function drawJelly(n, c, yellow, size, phase, squeeze = 0, wake = 0) {
  const rim = yellow ? gold : cyan, base = yellow ? vermilion : deepTeal;
  const width = size * (1 + 0.11 * sin(phase) - 0.24 * squeeze);
  const height = size * ((yellow ? 0.55 : 0.82) + 0.27 * squeeze);
  for (let i = -1; i <= 1; ++i) {
    n.curve(10, rim, t => point(c, i * width * 0.53 + t * size * 0.28 * sin(phase - 5 * t + i) - wake * t * t,
                                 size * t * (1.15 - 0.23 * abs(i))));
  }
  const bell = [];
  for (let i = 0; i < 17; ++i) {
    const a = pi + i * pi / 16;
    bell.push([width * cos(a), height * sin(a)]);
  }
  n.oval(c, round(width), max(1, round(size * 0.18)), base);
  n.fill(c, bell, base);
  n.path(c, bell, rim);
  for (const [x, y] of [[-0.55, -0.36], [-0.22, -0.7], [0.21, -0.55], [0.58, -0.32], [0, -0.21]])
    n.oval(point(c, width * x, height * y), size >= 8 ? 1 : 0, 1, white);
}

function drawSurfaceSwimmers(n, time) {
  const v = n.view;
  const ray = [swimX(v, time, 37, 18), v.spreadY(28) + 9 * sin(time * 0.83)];
  const flap = 5 * sin(time * 2.8);
  const wings = [[13, 0], [7, -4], [-9, -10 - flap], [-14, -9 - flap], [-10, -3], [-8, 0],
                 [-13, 8 + flap], [-10, 9 + flap], [6, 4], [13, 1], [13, 0]];
  n.fill(ray, wings, violet);
  n.path(ray, wings, purple);
  n.curve(10, purple, t => point(ray, -8 - 15 * t, 3 * t * sin(time * 3 - t * 4)));
  n.dot(point(ray, 7, -2), white);
  n.dot(point(ray, 7, 2), white);
  const turtle = [swimX(v, time, 238, -7), v.spreadY(21) + 6 * sin(time * 0.7)];
  const paddle = 5 * sin(time * 2);
  for (const side of sides) {
    n.fill(turtle, [[-5, side * 4], [-7 + paddle, side * 11], [-4 + paddle, side * 10], [0, side * 5]], teal);
    n.line(point(turtle, 7, side * 3), point(turtle, 10, side * 6), green);
  }
  n.oval(turtle, 10, 6, teal);
  n.ring(turtle, 9, 6, green);
  n.ring(turtle, 4, 3, green, 6);
  n.oval(point(turtle, -12, 0), 4, 3, green);
  n.dot(point(turtle, -14, -1), faceLine);
}

function depthPass(time) {
  const slot = trunc(time / 13.5), routeBits = hash(slot + 0x1985), camera = hash(slot + 0xb35a);
  const fromRight = (slot % 2 === 0) !== (hash(floor(slot / 2) + 0x31) % 2 !== 0);
  const offset = slot === 0 ? 0 : 0.4 + (routeBits & 255) * (2.6 / 255);
  const tempo = 1.18 + ((routeBits >>> 8) & 255) * (0.31 / 255);
  const order = hash(floor(slot / 3) + 0x62af);
  const motion = ((order & 1 ? slot % 3 : 2 - slot % 3) + (order >>> 1) % 3) % 3;
  const side = camera & 1 ? 1 : -1;
  return {
    phase: (time - slot * 13.5 - offset) * tempo,
    focus: [105 + ((camera >>> 1) & 127) * (74 / 127), 96 + ((camera >>> 8) & 255) * (32 / 255)],
    yaw: pi * (90 + side * (12 + ((camera >>> 16) & 31) * (22 / 31))) / 180,
    scale: 1.69 + (camera >>> 24) * (0.55 / 255), active: slot < 3 || ((routeBits >>> 16) & 7) !== 0,
    fromRight, exitsRight: motion === 0 ? !fromRight : (routeBits & 0x1000000) !== 0, motion
  };
}

function drawShark(n, pass) {
  const {phase, fromRight, exitsRight} = pass;
  const sweep = pass.motion === 0, dive = pass.motion === 2;
  const emerge = ease(phase, 0, 2.65), reach = dive ? 5.15 : 4.7;
  const leave = sweep ? 3.8 : dive ? 5.2 : 6.0;
  const approach = ease(phase, 2, reach), depart = ease(phase, leave, 8.5);
  const inYaw = fromRight ? pi : 0, outYaw = exitsRight ? 0 : pi;
  const nearYaw = sweep ? 0.5 * (inYaw + pass.yaw) : pass.yaw;
  const glance = sweep || dive ? 0 : 0.17 * sin((phase - 4.7) * 4) * gesture(phase, 4.5, 4.9, 5.8, 6.3);
  const yaw = inYaw + (nearYaw - inYaw) * ease(phase, 1.7, reach) + (outYaw - nearYaw) * ease(phase, leave, 7.45) + glance;
  const entry = fromRight ? mix([318, 200], [190, 154], emerge) : mix([-38, 228], [91, 185], emerge);
  const [x, y] = mix(mix(entry, pass.focus, approach), [exitsRight ? 354 : -74, dive ? 168 : 68], depart);
  const at = [n.view.spreadX(x), y + (dive ? 28 * gesture(phase, 2.9, 4.05, 4.2, 5.15) : 0) + 2 * sin(phase * 2.8)];
  const closest = sweep ? 1.17 : pass.scale;
  const scale = 0.64 + (closest - 0.64) * approach - (closest - 0.87) * depart;
  const tilt = (exitsRight ? 1 : -1) * (dive ? 0.27 * gesture(phase, 2.9, 3.4, 4.2, 5.15) : -0.12 * depart);
  const s = sin(yaw), c = cos(yaw), ts = sin(tilt), tc = cos(tilt);
  const project = (x, y, z) => {
    const near = s * x + c * z, perspective = scale / (1 - near * scale / 160);
    const across = c * x - s * z;
    return {p: [(across * tc - y * ts) * perspective, (across * ts + y * tc) * perspective], near};
  };

  const back = ink(69, 101, 143), flank = ink(96, 151, 184), belly = ink(182, 219, 224), throat = ink(214, 237, 231);
  const fin = ink(62, 111, 147), finLight = ink(107, 164, 194), gills = ink(49, 85, 119);
  const bands = [back, flank, belly, throat, throat, belly, flank, back];
  const sections = [[23, 0, 0], [14, 7, 7.3], [2, 8.5, 8.2], [-13, 4, 4], [-23, 1.5, 1.5]];
  const ring = [[-1, 0], [-0.71, 0.71], [0, 1], [0.71, 0.71], [1, 0], [0.71, -0.71], [0, -1], [-0.71, -0.71]];
  const body = sections.map(([x, y, z]) => ring.map(([a, b]) => project(x, y * a, z * b)));
  const faces = [];
  const face = (a, b, c, d, color) => faces.push({polygon: [a.p, b.p, c.p, d.p], z: (a.near + b.near + c.near + d.near) * 0.25, color});
  for (let i = 0; i < 4; ++i) {
    for (let j = 0; j < 8; ++j) {
      const k = (j + 1) % 8;
      face(body[i][j], body[i + 1][j], body[i + 1][k], body[i][k], bands[j]);
    }
  }
  const wag = 5 * sin(phase * 11);
  face(project(-22, 0, 0), project(-35, -15, wag), project(-29, -1, wag * 0.75), project(-33, 11, wag), fin);
  face(project(8, -6, 0), project(-6, -21, 0), project(-7, -11, 0), project(-12, -5, 0), finLight);
  for (const side of sides) {
    const tip = project(-15, 7 + sin(phase * 8), side * 17);
    face(project(7, 3, side * 6), tip, tip, project(-4, 5, side * 5), fin);
  }
  faces.sort((a, b) => a.z - b.z);
  for (const {polygon, color} of faces) n.fill(at, polygon, color);

  const tooth = ink(252, 247, 225), nearSide = c < 0 ? -1 : 1, open = 0.92 + 0.08 * sin(phase * 5);
  const upper = [[8.5, 1.1, 7.3], [12.8, 1, 6.9], [16.2, 1.15, 5.3], [19.9, 1.5, 0]];
  const lower = [[8.7, 2.1, 7], [12.5, 4.4, 5.7], [15.7, 4.9, 4.2], [18.6, 4.1, 0]];
  for (const side of [-nearSide, nearSide]) {
    if (side * c + 0.72 * s <= 0) continue;
    const top = upper.map(([x, y, z]) => project(x, y, side * z).p);
    const bottom = lower.map(([x, y, z], i) => project(x, lerp(upper[i][1], y, open), side * z).p);
    n.fill(at, top.concat([...bottom].reverse()), darkEye);
    for (let i = 0; i < 3; ++i) {
      const a = top[i], b = top[i + 1], gap = mix(bottom[i], bottom[i + 1], 0.5);
      n.fill(at, [mix(a, b, 0.12), mix(a, b, 0.83), mix(mix(a, b, 0.5), gap, 0.65)], tooth);
    }
    const lowerTip = mix(mix(bottom[1], bottom[2], 0.55), mix(top[1], top[2], 0.55), 0.40);
    n.fill(at, [mix(bottom[1], bottom[2], 0.27), mix(bottom[1], bottom[2], 0.77), lowerTip], tooth);
  }

  const eyeRadius = max(1, round(scale * 1.6));
  for (const side of sides) {
    if (side * c + 0.58 * s <= 0) continue;
    const eye = point(at, ...project(15, -2, side * 5.2).p);
    n.oval(eye, eyeRadius, eyeRadius, darkEye);
    n.dot(point(eye, 0, -0.15 * eyeRadius), white);
    n.line(point(at, ...project(12.4, -4.5, side * 5.6).p), point(at, ...project(17.5, -2.7, side * 4.4).p), darkEye);
    if (side * c <= 0.35) continue;
    for (let i = 0; i < 3; ++i) {
      const x = 4 - i * 2.5;
      n.line(point(at, ...project(x, -1, side * 8).p), point(at, ...project(x - 1, 3, side * 7.5).p), gills);
    }
  }
}

const emptyPose = () => ({feet: [[0, 0], [0, 0]], body: [0, 0], swing: 0, held: 0, attention: 0,
                         bounce: 0, armSway: 0, airborne: 0, turn: 0});
const emptyEncounter = () => ({notice: 0, reach: 0, follow: 0, nod: 0, radius: 0, jet: 0, wake: 0,
                               patrickAlarm: 0, spongeAlarm: 0});
function rebound(time, start, duration) {
  const u = clamp((time - start) / duration);
  return 4 * u * (1 - u);
}

function chase(t, distance, miss) {
  const pose = emptyPose();
  for (let i = 0; i < 2; ++i) {
    const step = distance > 0 ? 1 - i : i;
    const out = ease(t, 0.45 + step * 0.50, 0.92 + step * 0.50);
    const retreat = miss ? 3.9 : 5.25;
    const back = ease(t, retreat + (1 - step) * 0.54, retreat + 0.53 + (1 - step) * 0.54);
    pose.feet[i] = [distance * (out - back), -4 * (sin(pi * out) + sin(pi * back))];
  }
  pose.body = [(pose.feet[0][0] + pose.feet[1][0]) * 0.5,
               (pose.feet[0][1] + pose.feet[1][1]) * 0.32 + 2 * gesture(t, 1.42, 1.76, 1.82, 2.05)];
  pose.swing = -0.24 * gesture(t, 1.46, 1.76, 1.77, 1.99) + gesture(t, 1.78, 2.13, miss ? 2.36 : 4.32, miss ? 3.48 : 5.18);
  pose.held = miss ? 0 : gesture(t, 2.04, 2.16, 4.35, 5.12);
  pose.bounce = miss ? 0 : 3.8 * rebound(t, 2.18, 0.48) + 2.4 * rebound(t, 2.72, 0.38);
  pose.attention = gesture(t, 0, 0.32, miss ? 3.7 : 4.9, miss ? 4.35 : 5.5);
  return pose;
}

function travelPhase(t) {
  const ramp = 0.10;
  t = clamp(t);
  if (t < ramp) return t * t / (2 * ramp * (1 - ramp));
  if (t > 1 - ramp) return 1 - (1 - t) * (1 - t) / (2 * ramp * (1 - ramp));
  return (t - ramp * 0.5) / (1 - ramp);
}

function softArc(t) {
  const h = sin(pi * clamp(t));
  return h * h;
}

function walkRoute(from, to, phase, cycles, height, seed) {
  const pose = emptyPose();
  const travel = travelPhase(phase), strides = travel * cycles;
  const cycle = min(cycles - 1, trunc(strides)), u = strides - cycle;
  const hop = hash(seed + cycle) % 100 < 38, stepEnd = hop ? 0.54 : 1;
  const flight = hop ? clamp((u - 0.60) / (0.94 - 0.60)) : 0;
  const leading = to[0] > from[0] ? 1 : 0, swing = [];
  pose.airborne = height * softArc(flight);
  for (let i = 0; i < 2; ++i) {
    const start = i === leading ? 0 : stepEnd / 2, step = clamp((u - start) / (stepEnd / 2));
    swing[i] = softArc(step);
    const advance = stepEnd * ease(step, 0, 1) + (1 - stepEnd) * ease(flight, 0, 1);
    pose.feet[i] = mix(from, to, (cycle + advance) / cycles);
    pose.feet[i][1] -= 3.8 * swing[i] + pose.airborne;
  }
  pose.body = mix(from, to, travel);
  const crouch = softArc((u - 0.49) / 0.13) + softArc((u - 0.91) / 0.09);
  pose.body[1] += (hop ? 1.5 * crouch : 0) - 1.15 * (swing[0] + swing[1]) - pose.airborne;
  pose.armSway = swing[0] - swing[1] - 0.8 * softArc(flight);
  return pose;
}

function waypoint(seed, i, count, patrick) {
  if (i === 0 || i === count) return origin;
  const bits = hash(seed + i);
  return [bits % 48 - (patrick ? 36 : 9), (bits >>> 12) % 9 - 4];
}

function roam(t, duration, seed, patrick) {
  if (duration <= 0 || t <= 0 || t >= duration) return emptyPose();
  const count = max(2, trunc(duration / (patrick ? 2.45 : 2.05))), position = t * count / duration;
  const leg = min(count - 1, trunc(position)), phase = position - leg;
  const from = waypoint(seed, leg, count, patrick), to = waypoint(seed, leg + 1, count, patrick);
  const dx = to[0] - from[0], bits = hash(seed + leg + 0x63d83595);
  const pose = walkRoute(from, to, phase, abs(dx) > 31 ? 2 : 1, (patrick ? 4.2 : 5.4) + 0.45 * (bits % 5), bits);
  const previous = leg ? clamp((from[0] - waypoint(seed, leg - 1, count, patrick)[0]) / 9, -1, 1) : 0;
  pose.turn = lerp(previous, clamp(dx / 9, -1, 1), ease(phase, 0, 0.22));
  if (leg === count - 1) pose.turn *= 1 - ease(phase, 0.78, 1);
  return pose;
}

function actorMotion(t, start, distance, miss, seed, patrick) {
  const finish = start + (miss ? 5 : 6.35);
  if (t < start) return roam(t, start, seed, patrick);
  if (t < finish) return chase(t - start, distance, miss);
  return roam(t - finish, 34 - finish, seed ^ 0x97b3, patrick);
}

function gaze(eyes, target) {
  const dx = target[0] - eyes[0], dy = target[1] - eyes[1];
  const scale = 1 / sqrt(dx * dx + dy * dy + 81);
  return [2 * dx * scale, 2.3 * dy * scale];
}

function followRoute(t, distance, leader, seed) {
  const run = (t, duration, dx, seed) => {
    const p = walkRoute(origin, [dx, 0], t / duration, max(2, ceil(abs(dx) / 32)), 6.5, seed);
    p.turn = (dx > 0 ? 1 : -1) * gesture(t, 0, 0.25, duration - 0.35, duration);
    return p;
  };
  const delay = leader ? 0.45 : 1.45, outward = leader ? 3.6 : 4.3, back = leader ? 6.6 : 7.1;
  if (t < back) return run(t - delay, outward, distance, seed);
  const p = run(t - back, 4.2, -distance, seed ^ 0x3975);
  p.body[0] += distance;
  for (const foot of p.feet) foot[0] += distance;
  return p;
}

function pursuit(time, t, right) {
  const e = emptyEncounter(), seed = hash(trunc(time / 80));
  e.patrick = followRoute(t, right ? 98 : -55, !right, seed);
  e.sponge = followRoute(t, right ? 78 : -85, right, seed ^ 0x75a3);
  const p = point(e.patrick.body, 91, 174), s = point(e.sponge.body, 154, 171);
  const free = [164 + 37 * sin(time * 0.32), 142 + 13 * sin(time * 0.85)];
  const run = ease(t, 0.6, 4.55), coast = ease(t, 4.55, 7.2);
  const x = right ? 167 + 80 * run + 13 * coast : 83 - 48 * run - 12 * coast;
  e.swimming = mix(free, [x, 141 + 6 * sin(3 * t)], ease(t, 0, 0.75) * (1 - ease(t, 7.25, 11.6)));
  const look = gesture(t, 3.7, 4.2, 5.1, 5.65);
  e.patrickGaze = mix(gaze(p, e.swimming), gaze(p, s), right ? look * 0.55 : look);
  e.spongeGaze = mix(gaze(s, e.swimming), gaze(s, p), right ? look : look * 0.55);
  (right ? e.sponge : e.patrick).turn += (right ? -1 : 1) * look;
  return e;
}

function encounter(view, time) {
  const sequence = trunc(time / 80), phase = time % 80;
  if (phase < 12) return pursuit(time, phase, sequence % 2 === 0);
  const t = (phase - 12) % 34, round = sequence * 2 + trunc((phase - 12) / 34);
  const choice = imul(round + 1, 2654435761) ^ (imul(round + 3, 2246822519) >>> 11);
  const pFirst = ((choice >>> 13) & 1) !== 0, miss = round === 0 || (choice >>> 22) % 3 === 0;
  const start = 8 + 0.25 * ((choice >>> 8) & 3), local = t - start, next = miss ? 2.9 : 6.6;
  const pd = pFirst ? 18 : 14, sd = pFirst ? -9 : 16;
  const patrick = actorMotion(t, start + (pFirst ? 0 : next), pd, pFirst && miss, choice ^ 0xbeef, true);
  const sponge = actorMotion(t, start + (pFirst ? next : 0), sd, !pFirst && miss, choice ^ 0x7215, false);
  const pContact = [130 + pd, 158], sContact = [196 + sd, 168];
  const first = pFirst ? pContact : sContact, second = pFirst ? sContact : pContact;
  const free = [164 + 37 * sin(time * 0.32), 142 + 13 * sin(time * 0.85)];
  let swimming = mix(free, point(first, -16, -5), ease(local, -1.3, 0.38));
  swimming = mix(swimming, first, ease(local, 0.38, 2.1));
  const direction = pFirst ? 1 : -1;
  const jet = miss ? gesture(local, 1.76, 1.91, 2.06, 2.45) : 0;
  if (miss) {
    swimming = mix(swimming, point(first, direction * 24, -8), ease(local, 1.92, 2.15));
    swimming[1] -= 5 * ease(local, 2.15, 2.65);
  } else {
    swimming = mix(swimming, point(first, direction * 15, -21), ease(local, 4.35, 5.18));
  }
  swimming = mix(swimming, point(second, -15, -6), ease(local, next - 0.72, next + 0.38));
  swimming = mix(swimming, second, ease(local, next + 0.38, next + 2.1));
  swimming = mix(swimming, point(second, -direction * 14, -22), ease(local, next + 4.35, next + 5.18));
  swimming = mix(swimming, free, ease(local, next + 5.18, next + 6.4));
  const witness = miss ? gesture(local, 2.18, 2.5, 2.83, 3.16) : 0;
  const b = t - 23, drift = ease(b, 2.2, 8.7), notice = gesture(b, 0.65, 1.15, 6.5, 7.1);
  const [fish] = route(view, time, swimStroke(time, anglerRhythm)[0], anglerRoute);
  const pEyes = point(patrick.body, 91, 174), sEyes = point(sponge.body, 154, 171);
  const [ax, ay] = actorMotion(min(t, 25.2), start + (pFirst ? next : 0), sd, !pFirst && miss, choice ^ 0x7215, false).body;
  const bubble = [134 + ax * (1 - drift) - 30 * drift + 8 * sin(drift * 2 * pi), 178 + ay * (1 - drift) - (210 - view.top) * drift];
  let pLook = mix([patrick.turn, 0], gaze(pEyes, fish), gesture(t, 1.1, 1.8, 4.7, 5.3));
  let sLook = mix([sponge.turn, 0], gaze(sEyes, fish), gesture(t, 0.4, 0.9, 4.0, 4.6));
  pLook = mix(pLook, gaze(pEyes, sEyes), gesture(t, 4.9, 5.4, 6.9, 7.4));
  sLook = mix(sLook, gaze(sEyes, pEyes), gesture(t, 4.2, 4.7, 7.3, 7.9));
  pLook = mix(pLook, gaze(pEyes, first), pFirst ? 0 : witness);
  sLook = mix(sLook, gaze(sEyes, first), pFirst ? witness : 0);
  pLook = mix(pLook, gaze(pEyes, swimming), patrick.attention);
  sLook = mix(sLook, gaze(sEyes, swimming), sponge.attention);
  return {
    patrick, sponge, swimming, jet, notice, bubble, wake: direction * jet * 7,
    reach: gesture(b, 1.3, 2.2, 2.7, 3.55), follow: gesture(b, 2.3, 4.5, 6.3, 7.3),
    nod: gesture(t, 6.1, 6.45, 6.55, 7), radius: ease(b, 1.7, 2.55) * (4.5 + drift),
    patrickGaze: mix(pLook, gaze(pEyes, bubble), notice), spongeGaze: mix(sLook, gaze(sEyes, bubble), notice),
    patrickAlarm: 0, spongeAlarm: 0
  };
}

const hookDuration = 10.5;
const patrickCenter = (s, time) => point(s.patrick.body, 89 + 2 * s.notice, 185 + sin(time * 1.6) - 1.5 * s.follow);

function hookSequence(scene, view, now, start) {
  const t = now - start, anchor = encounter(view, start);
  const weight = gesture(t, 0, 0.65, 9.65, hookDuration), rest = 1 - weight;
  const lift = ease(t, 2.65, 3.85) * (1 - ease(t, 4.5, 9.15));
  const lean = gesture(t, 1.25, 2.5, 4.5, 8.6), phase = t * 11;
  scene.patrickAlarm = gesture(t, 2.6, 2.88, 8.8, 9.6);
  scene.spongeAlarm = gesture(t, 2.78, 3.03, 8.5, 9.6);
  const p = [anchor.patrick.body[0] + 10 * lean + 3 * lift * sin(3 * t), (view.top - 147) * lift];
  const s = [anchor.sponge.body[0] + 3 * scene.spongeAlarm, -12 * rebound(t, 2.76, 0.62) - 5 * rebound(t, 3.5, 0.48)];
  const stage = (pose, at, alarm, phase) => {
    pose.body = mix(pose.body, at, weight);
    for (let i = 0; i < 2; ++i) {
      const side = sides[i], kick = sin(phase + side * 1.4);
      pose.feet[i] = mix(pose.feet[i], point(at, side * alarm * (3 + 5 * kick), alarm * (3 * kick - 2)), weight);
    }
    pose.swing *= rest;
    pose.turn *= rest;
    pose.held *= rest;
    pose.bounce *= rest;
    pose.armSway = pose.armSway * rest + alarm * 2 * sin(phase);
  };
  stage(scene.patrick, p, scene.patrickAlarm, phase);
  stage(scene.sponge, s, scene.spongeAlarm, phase + 1.4);
  for (const key of ["notice", "follow", "nod", "reach", "radius"]) scene[key] *= rest;
  const mouth = point(patrickCenter(scene, now), 3, -3), bite = [anchor.patrick.body[0] + 102, 182];
  let tip = mix([bite[0], view.top - 22], bite, ease(t, 0, 1.55));
  tip = mix(tip, mouth, ease(t, 2.25, 2.6));
  tip = mix(tip, [bite[0] + 5, view.top - 24], ease(t, 4.4, 5.12));
  scene.patrickGaze = mix(scene.patrickGaze, gaze(point(mouth, 0, -9), tip), weight);
  scene.spongeGaze = mix(scene.spongeGaze, gaze(point(s, 154, 171), mouth), weight);
  return tip;
}

function drawHook(n, tip, foreground) {
  if (tip[1] < n.view.top - 8) return;
  const steel = ink(143, 190, 203);
  if (!foreground) {
    const eye = point(tip, 9, -12);
    n.line([eye[0], n.view.top], point(eye, 0, -2), current);
    n.fill(tip, [[8, -11], [11, -11], [11, 2], [8, 2]], steel);
    n.line(point(tip, 9, -10), point(tip, 9, 1), white);
    n.ring(eye, 2, 2, white, 10);
  } else {
    n.fill(tip, [[0, 0], [4, 2], [2, 2], [3, 4], [5, 4], [7, 3], [8, 1], [8, 0],
                 [11, 0], [11, 2], [9, 5], [6, 7], [3, 7], [0, 5], [-1, 2]], steel);
    n.path(tip, [[0, 0], [0, 3], [2, 5], [5, 6], [8, 4], [9, 1]], white);
  }
}

function drawNet(n, hand, pose) {
  const angle = 0.68 + 1.32 * min(0, pose.turn) + 0.43 * pose.swing + 0.12 * pose.armSway;
  const s = sin(angle), c = cos(angle);
  const at = (h, w) => point(hand, h * s + w * c, -h * c + w * s);
  n.line(at(-3, 0), at(24, 0), orange);
  n.curve(20, ice, t => at(24 + 3 * sin(2 * pi * t), 8 + 8 * cos(2 * pi * t)));
  const depth = 12 + 3 * pose.held - pose.bounce * 0.6, drag = 2 - 2.5 * pose.swing - 1.5 * pose.armSway;
  const mesh = (t, strand) => {
    const a = t * pi / 2;
    return at(24 - depth * sin(a) * (1 - 0.18 * strand * strand), 8 + strand * 8 * (0.60 + 0.40 * cos(a)) + drag * t * t);
  };
  for (const strand of [-1, 0, 1]) n.curve(8, current, t => mesh(t, strand));
  n.curve(12, teal, t => mesh(1, 2 * t - 1));
  for (const t of [0.4, 0.7]) n.curve(6, teal, u => mesh(t, 2 * u - 1));
  return mesh(0.36, 0);
}

function silhouette(n, at, start, curves, color, rim) {
  const points = [start];
  for (const [first, second, end] of curves) {
    for (let i = 1; i <= 6; ++i) {
      const t = i / 6, u = 1 - t;
      const a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
      points.push([
        a * start[0] + b * first[0] + c * second[0] + d * end[0],
        a * start[1] + b * first[1] + c * second[1] + d * end[1]
      ]);
    }
    start = end;
  }
  n.fill(at, points, color);
  n.path(at, points, rim);
}

function drawPatrick(n, time, scene) {
  const {patrick: p} = scene, c = patrickCenter(scene, time);
  const flail = scene.patrickAlarm * (2 + 8 * sin(11 * time));
  const wave = 6 - 10 * scene.follow + sin(time * 1.6) - 9 * p.swing + 3 * p.armSway;
  for (const side of sides) {
    const foot = point(p.feet[(side + 1) / 2], 89 + side * 10, 203);
    n.oval(foot, 5, 7, rose);
    n.arc(foot, 5, 7, 0, pi, pink);
  }
  const net = drawNet(n, point(c, 26, -11 + wave), p);
  silhouette(n, c, [-14, -6], [
    [[-14, -4], [-18, -3], [-23, -7 - 0.5 * flail]], [[-30, -14 - flail], [-29, -7 - flail], [-25, -1]],
    [[-23, 3], [-19, 5], [-16, 6]], [[-19, 16], [-11, 20], [0, 19]], [[13, 19], [20, 14], [17, 4]],
    [[22, 2], [28, -6 + wave], [27, -11 + wave]], [[26, -14 + wave], [21, -7], [15, -6]],
    [[11, -7], [9, -16], [7, -21]], [[5, -28], [8, -34], [5, -33]],
    [[-3, -32], [-10, -23], [-12, -13]], [[-13, -10], [-13, -8], [-14, -6]]
  ], peach, pink);
  silhouette(n, c, [-17, 7], [
    [[-7, 12], [9, 13], [17, 7]], [[18, 11], [16, 16], [14, 19]], [[10, 21], [5, 20], [1, 18]],
    [[-4, 22], [-11, 22], [-15, 18]], [[-17, 15], [-18, 10], [-17, 7]]
  ], teal, green);
  for (const side of sides) {
    const flower = point(c, side * 10, 15);
    n.oval(flower, 4, 1, purple);
    n.oval(flower, 1, 3, purple);
    n.dot(flower, white);
    const eye = point(c, side * 4.6 + 2 + 1.5 * p.turn, -11);
    if (blink(time, 1, 3.9, 0.17)) {
      n.arc(eye, 4, 2, pi, 2 * pi, faceLine, 8);
    } else {
      n.oval(eye, 4, 6, white);
      const pupil = point(eye, ...scene.patrickGaze);
      n.oval(pupil, 2, 3, midnight);
      n.dot(point(pupil, 0, -1), white);
    }
    n.line(point(eye, -2, -9), point(eye, 1, -10), plum);
  }
  if (scene.patrickAlarm > 0.25) n.oval(point(c, 3, -3), 3, 4, midnight);
  else n.arc(point(c, 3 + p.turn, -3), 6, 3 + scene.notice, 0.05 * pi, 0.91 * pi, plum, 12);
  n.arc(point(c, 3, 7), 2, 1, 0, pi, rose, 5);
  return net;
}

function drawSpongeBob(n, time, scene) {
  const {sponge: p} = scene, breathe = sin(time * 1.85 + 0.8);
  const c = point(p.body, 157 - 2 * scene.reach, 184 + breathe + 2 * scene.nod);
  let net = origin;
  for (const side of sides) {
    const x = side * 9, shoe = point(p.feet[(side + 1) / 2], 157 + x, 209);
    n.line(point(c, x, 13), shoe, gold);
    n.oval(point(shoe, 0, -3), 2, 3, white);
    n.line(point(shoe, -1, -4), point(shoe, 1, -4), iris);
    n.oval(point(shoe, side * 2, 1), 5, 3, midnight);
    n.line(point(shoe, -3, 3), point(shoe, 4, 3), ice);
    const lift = (side < 0 ? scene.reach : p.swing) + scene.spongeAlarm * (1 + 0.55 * sin(11 * time + side * 1.4));
    const elbow = point(c, side * (21 + 2 * lift), 8 - 5 * lift);
    const hand = point(c, side * (21 + 3 * lift), 11 - 16 * lift + breathe + side * 2.5 * p.armSway);
    if (side > 0) net = drawNet(n, hand, p);
    n.line(point(c, side * 17, 1), elbow, gold);
    n.line(elbow, hand, gold);
    n.oval(hand, 2, 2, gold);
    n.line(hand, point(hand, side * 2, -3), butter);
    n.oval(point(c, side * 18, 2), 3, 3, white);
  }
  silhouette(n, c, [-21, -20], [
    [[-23, -20], [-23, -24], [-19, -25]], [[-15, -28], [-13, -24], [-9, -26]], [[-5, -29], [-2, -25], [2, -27]],
    [[7, -30], [10, -26], [14, -27]], [[20, -28], [23, -24], [22, -19]], [[20, -15], [23, -13], [21, -9]],
    [[19, -5], [22, -3], [20, 2]], [[20, 5], [16, 7], [12, 6]], [[4, 5], [-4, 8], [-15, 6]],
    [[-20, 7], [-22, 4], [-21, 0]], [[-19, -5], [-23, -6], [-21, -11]], [[-19, -15], [-23, -17], [-21, -20]]
  ], lemon, butter);
  silhouette(n, c, [15, -25], [
    [[16, -22], [13, -19], [15, -16]], [[17, -12], [13, -10], [15, -6]], [[17, -3], [13, 1], [14, 5]],
    [[19, 6], [21, 3], [20, 0]], [[19, -4], [22, -8], [21, -11]], [[20, -15], [23, -20], [21, -23]],
    [[20, -25], [17, -26], [15, -25]]
  ], ochre, gold);
  for (const side of sides) {
    const eye = point(c, -3 + side * 5.5 + 1.6 * p.turn, -13);
    for (const lash of [-1, 0, 1]) n.line(point(eye, lash * 3, -5), point(eye, lash * 4, -8), pants);
    if (blink(time, 0.8, 4.7, 0.15)) {
      n.arc(eye, 5, 3, pi, 2 * pi, faceLine, 9);
    } else {
      n.oval(eye, 6, 7, white);
      const pupil = point(eye, ...scene.spongeGaze);
      n.oval(pupil, 3, 4, iris);
      n.oval(pupil, 2, 3, midnight);
      n.dot(point(pupil, -1, -2), white);
    }
    n.oval(point(c, -3 + side * 11, -4), 3, 2, coral);
  }
  n.oval(point(c, -17, -21), 2, 1, pore);
  n.oval(point(c, 18, -16), 1, 2, pore);
  n.oval(point(c, 17, -3), 2, 1, pore);
  n.dot(point(c, -17, 1), pore);
  const face = point(c, p.turn, 0);
  if (scene.spongeAlarm > 0.25) n.oval(point(face, -3, -1), 4, 4, midnight);
  else silhouette(n, face, [-12, -4], [[[-6, -1], [1, 0], [8, -5]], [[4, 4], [-6, 5], [-12, -4]]], midnight, pants);
  for (const x of [-5, -1]) n.oval(point(face, x, 0), 1, 2, white);
  n.arc(point(face, -5, -8), 4, 2, 0, 1.1 * pi, pants, 8);
  const shorts = [[-17, 12], [17, 10], [16, 16], [-15, 18]];
  n.fill(c, [[-18, 6], [18, 5], [17, 10], [-17, 12]], white);
  n.fill(c, shorts, midnight);
  n.path(c, shorts, purple);
  n.fill(c, [[-5, 7], [-1, 7], [-2, 10], [0, 13], [-3, 16], [-6, 13], [-4, 10]], hotPink);
  n.line(point(c, 3, 12), point(c, 12, 11), ice);
  return net;
}

function drawGary(canvas, time) {
  const shell = ink(230, 110, 153), shellLight = ink(255, 163, 186), spiral = ink(132, 55, 126);
  const crawl = time * 0.42, c = [canvas.view.spreadX(45) + 7 * sin(crawl), 233];
  const n = canvas.mirroredAt(c[0], cos(crawl) < 0);
  n.oval(c, 15, 4, deepTeal);
  n.oval(point(c, 0, 1), 14, 2, teal);
  n.oval(point(c, -4, -8), 9, 9, spiral);
  n.oval(point(c, -4, -9), 8, 8, shell);
  n.arc(point(c, -4, -9), 7, 7, pi, 1.6 * pi, shellLight, 7);
  n.path(c, [[-8, -12], [-5, -14], [-1, -12], [0, -9], [-2, -6], [-5, -6], [-7, -8], [-6, -10], [-4, -10]], spiral);
  n.oval(point(c, 9, -3), 5, 4, teal);
  for (const side of sides) {
    const eye = point(c, 11 + side * 4, -14 + side * sin(time * 2));
    n.line(point(c, 9 + side * 2, -3), eye, green);
    n.oval(eye, 3, 3, green);
    n.oval(point(eye, 1, 0), 1, 2, faceLine);
    n.dot(point(eye, 0, -1), white);
  }
}

function drawMrKrabs(n, time) {
  const red = ink(210, 55, 79), clawLight = ink(255, 115, 110), shirt = ink(89, 172, 223), belt = ink(60, 47, 123);
  const feet = [n.view.spreadX(222) + 4 * sin(time * 0.85), 237], c = point(feet, 0, -10 + 0.8 * sin(time * 3.5));
  for (const side of sides) {
    const foot = point(feet, side * 7, 0);
    n.line(point(c, side * 5, 4), foot, red);
    n.oval(foot, 3, 2, clawLight);
    const claw = point(c, side * 15, -7 + 2 * sin(time * 2.8 + side));
    n.line(point(c, side * 7, -2), claw, red);
    const pincer = [[-4, 2], [-5, -1], [-3, -6], [0, -7], [2, -3], [5, -5], [6, -1], [3, 3], [0, 4], [-4, 2]]
      .map(([x, y]) => [x * side, y]);
    n.fill(claw, pincer, red);
    n.path(claw, pincer, clawLight);
  }
  n.oval(point(c, 0, 2), 10, 5, belt);
  n.oval(point(c, 0, -1), 10, 5, shirt);
  n.oval(point(c, 0, -6), 8, 6, red);
  n.arc(point(c, 1, -5), 4, 2, 0, pi, clawLight, 6);
  for (const side of sides) {
    const eye = point(c, side * 3.5, -16 + side * 0.55);
    n.line(point(c, side * 3, -7), eye, red);
    n.oval(eye, 2, 5, white);
    n.oval(point(eye, 0, 1), 1, 2, midnight);
  }
  n.dot(point(c, 0, 1), gold);
}

function drawSquidward(n, time) {
  const skin = ink(115, 199, 179), shade = ink(67, 138, 139), polo = ink(179, 116, 71), collar = ink(227, 162, 96);
  const sway = 2 * sin(time * 1.2), feet = [n.view.spreadX(264), 237], c = point(feet, sway, -13);
  for (let i = 0; i < 4; ++i) {
    const x = (i - 1.5) * 4.2, toe = point(feet, x + 1.4 * sin(time * 2.1 + i), -(i % 2));
    const ankle = point(c, x * 0.65, 8);
    n.line(point(c, x * 0.48, 2), ankle, shade);
    n.line(ankle, toe, skin);
    n.oval(toe, 2, 1, skin);
  }
  for (const side of sides) {
    const hand = point(c, side * 9, 6 + side * sway);
    n.line(point(c, side * 4, -2), hand, shade);
    n.oval(hand, 2, 1, skin);
  }
  n.fill(c, [[-5, -4], [5, -4], [7, 4], [-7, 4]], polo);
  n.line(point(c, -4, -3), point(c, 4, -3), collar);
  n.oval(point(c, 0, -13), 8, 9, shade);
  n.oval(point(c, 0, -15), 8, 8, skin);
  for (const side of sides) {
    const eye = point(c, side * 3, -12);
    n.oval(eye, 3, 4, lemon);
    n.oval(point(eye, 0, 1), 1, 2, rose);
    n.line(point(eye, -2, -2), point(eye, 2, -2), shade);
  }
  n.arc(point(c, 1, -5), 3, 2, pi, 2 * pi, shade, 6);
  n.oval(point(c, 1, -8), 3, 5, shade);
  n.oval(point(c, 1, -9), 2, 4, skin);
  n.dot(point(c, -3, -19), shade);
  n.dot(point(c, 2, -20), shade);
}

globalThis.aquariumDraw = (tick, isClose = true) => {
  const time = fround(tick / 60), view = isClose ? close : wide;
  const n = new Canvas(framebuffer, view);
  framebuffer.fill(0);
  drawWater(n, time);
  drawSchool(n, time);
  drawSurfaceSwimmers(n, time);
  const pass = depthPass(time), showShark = pass.active && pass.phase >= 0 && pass.phase < 8.5;
  if (showShark && pass.phase < 3.15) drawShark(n, pass);
  drawPufferfish(n, time);
  drawKelp(n, time);
  drawAngelfish(n, time);
  drawClownfish(n, time);
  drawReefFish(n, time);
  drawFastFish(n, time);
  drawAnglerfish(n, time);
  drawVioletJelly(n, [view.spreadX(183) + 13 * sin(time * 0.55), view.spreadY(104) + 7 * sin(time * 1.4)], time * 3);
  drawJelly(n, [swimX(view, time, 23, 6), view.spreadY(92) + 12 * sin(time * 0.72)], true, 8, time * 2);
  const scene = encounter(view, time);
  const start = time < 18 ? -1 : 18 + floor((time - 18) / 57) * 57;
  let hook = [0, view.top - 24];
  if (start >= 0 && time - start < hookDuration) {
    hook = hookSequence(scene, view, time, start);
    drawHook(n, hook, false);
  }
  const patrickNet = drawPatrick(n, time, scene), spongeNet = drawSpongeBob(n, time, scene);
  drawGary(n, time);
  drawMrKrabs(n, time);
  drawSquidward(n, time);
  drawHook(n, hook, true);
  const heldP = scene.patrick.held, heldS = scene.sponge.held, caught = heldP + heldS;
  const bounce = scene.patrick.bounce + scene.sponge.bounce;
  const jelly = [scene.swimming[0] * (1 - caught) + patrickNet[0] * heldP + spongeNet[0] * heldS,
                 scene.swimming[1] * (1 - caught) + patrickNet[1] * heldP + spongeNet[1] * heldS - bounce];
  drawJelly(n, jelly, false, 8 - 4 * caught, time * 3 + 1, scene.jet + 0.13 * bounce, scene.wake);
  if (scene.radius >= 1) {
    n.bubble(scene.bubble, scene.radius, scene.radius);
    n.ring(scene.bubble, scene.radius, scene.radius, current, 16);
    n.arc(scene.bubble, scene.radius, scene.radius, 1.12 * pi, 1.48 * pi, white, 6);
  }
  if (showShark && pass.phase >= 3.15) drawShark(n, pass);
};
