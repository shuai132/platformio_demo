"use strict";

const width = 240;
const height = 135;
const pixels = new Uint16Array(globalThis.aquariumFramebuffer);
const {abs, ceil, floor, min, max, sqrt} = Math;
const body = [0xfa32, 0xfe8c, 0x2b4e, 0x736e, 0x2c39];
const trim = [0xfd66, 0xfd28, 0x3276, 0xf63e, 0xff66];

function wave(tick, period) {
  const phase = tick % period;
  return min(phase, period - phase);
}

function span(y, left, right, color) {
  if (y < 0 || y >= height) return;
  left = max(left, 0);
  right = min(right, width);
  if (left < right) pixels.fill(color, y * width + left, y * width + right);
}

function dot(x, y, color) {
  if (x >= 0 && x < width && y >= 0 && y < height) pixels[y * width + x] = color;
}

function line(x, y, x1, y1, color) {
  const dx = abs(x1 - x), dy = -abs(y1 - y);
  const sx = x < x1 ? 1 : -1, sy = y < y1 ? 1 : -1;
  let error = dx + dy;
  while (true) {
    dot(x, y, color);
    if (x === x1 && y === y1) return;
    const twice = error * 2;
    if (twice >= dy) { error += dy; x += sx; }
    if (twice <= dx) { error += dx; y += sy; }
  }
}

function oval(x, y, rx, ry, color) {
  for (let dy = -ry; dy <= ry; ++dy) {
    const dx = floor(sqrt(rx * rx * (ry * ry - dy * dy)) / ry);
    span(y + dy, x - dx, x + dx + 1, color);
  }
}

function box(x, y, w, h, color) {
  for (let row = 0; row < h; ++row) span(y + row, x, x + w, color);
}

function triangle(ax, ay, bx, by, cx, cy, color) {
  const x = [ax, bx, cx], y = [ay, by, cy];
  const top = max(0, min(ay, by, cy)), bottom = min(height, max(ay, by, cy));
  for (let row = top; row < bottom; ++row) {
    let left = width, right = 0;
    for (let i = 0; i < 3; ++i) {
      const j = (i + 1) % 3;
      if (row < min(y[i], y[j]) || row >= max(y[i], y[j])) continue;
      const hit = x[i] + ceil((x[j] - x[i]) * (row - y[i]) / (y[j] - y[i]));
      left = min(left, hit);
      right = max(right, hit);
    }
    span(row, left, right, color);
  }
}

function fish(kind, x, y, side, tick) {
  const rx = 9 + (kind * 3) % 8, ry = 4 + kind % 4;
  const wag = floor(wave(tick + kind * 7, 28) / 4) - 2;
  const back = x - side * (rx + 7);
  triangle(x - side * (rx - 2), y, back, y - 5 + wag, back, y + 6 + wag, trim[kind]);
  if (kind === 3) {
    triangle(x - 6, y, x + 2, y - 13, x + 8, y + 2, trim[kind]);
    triangle(x - 6, y, x + 2, y + 13, x + 8, y - 2, body[kind]);
  }
  oval(x, y, rx, ry, body[kind]);
  switch (kind) {
    case 0:
      line(x - side * 3, y - 4, x - side * 4, y + 4, 0xff9e);
      line(x + side, y - 3, x, y + 4, 0xff9e);
      break;
    case 1:
      for (let i = -2; i <= 2; ++i) {
        line(x + i * 3, y - 4 - abs(i) % 2, x + i * 3, y - 7 + abs(i), trim[kind]);
        dot(x + i * 3, y - 2, trim[kind]);
      }
      break;
    case 2: {
      const lamp = x + side * (rx + 2);
      line(x + side * 2, y - 4, x + side * 6, y - 13, trim[kind]);
      line(x + side * 6, y - 13, lamp, y - 10, trim[kind]);
      oval(lamp, y - 10, 2 + floor(wave(tick, 108) / 22), 2, 0x9be0 + wave(tick, 108) * 16);
      line(x + side * 5, y + 2, x + side * 11, y + 2, 0x0861);
      dot(x + side * 8, y + 2, 0xff9e);
      break;
    }
    case 4:
      line(x - side * (rx - 2), y + 2, x + side * 3, y + 3, 0x442c);
      break;
  }
  oval(x + side * (rx - 4), y - 2, 2, 2, 0x0883);
  dot(x + side * (rx - 4), y - 3, 0xffff);
}

function jelly(x, y, tick) {
  for (let i = -2; i <= 2; ++i) {
    const sx = x + i * 4;
    const sway = floor(wave(tick + (i + 2) * 17, 76) / 8) - 2;
    line(sx, y, sx + sway, y + 11, 0xa39d);
    line(sx + sway, y + 11, sx - 2 + sway, y + 20, 0x74de);
  }
  oval(x, y, 13, 6, 0x927c);
  oval(x, y - 3, 11, 4, 0xcc9e);
  oval(x - 4, y - 4, 3, 1, 0xd73f);
}

function reef(tick) {
  for (let plant = 0; plant < 8; ++plant) {
    const x = 9 + plant * 31, h = 16 + (plant * 17) % 27;
    const sway = floor(wave(tick + plant * 13, 92) / 7) - 3;
    const color = plant % 2 ? 0x254b : 0x33f2;
    line(x, 134, x + sway, 134 - h, color);
    for (let i = 1; i <= 3; ++i) {
      const y = 134 - floor(h * i / 4), side = i % 2 ? 1 : -1;
      const root = x + floor(sway * i / 4);
      triangle(root, y, root + side * (13 - i), y - 7, root + side, y - 4, color);
    }
  }
}

function characters(tick) {
  const x = 103 + floor(wave(tick, 212) / 6);
  triangle(x - 12, 125, x, 100, x + 13, 125, 0xfb35);
  oval(x, 123, 9, 7, 0xfb35);
  line(x - 15, 114, x - 5, 120, 0xfb35);
  line(x + 5, 120, x + 14, 113, 0xfb35);
  box(x - 8, 125, 16, 5, 0x55a9);
  oval(x - 3, 113, 2, 3, 0xffff);
  oval(x + 3, 113, 2, 3, 0xffff);
  dot(x - 3, 114, 0x0861);
  dot(x + 3, 114, 0x0861);

  const sx = 149 + floor(wave(tick + 44, 240) / 6);
  box(sx - 11, 104, 22, 19, 0xff0b);
  box(sx - 11, 122, 22, 3, 0xffff);
  box(sx - 10, 125, 20, 4, 0x9214);
  line(sx - 6, 129, sx - 7, 133, 0xfe66);
  line(sx + 6, 129, sx + 7, 133, 0xfe66);
  oval(sx - 4, 111, 3, 4, 0xffff);
  oval(sx + 4, 111, 3, 4, 0xffff);
  dot(sx - 3, 112, 0x13bb);
  dot(sx + 5, 112, 0x13bb);
  line(sx - 3, 118, sx + 5, 117, 0x9aa0);
}

globalThis.aquariumDraw = function draw(tick) {
  pixels.fill(0);
  for (let i = 0; i < 13; ++i) {
    const x = 9 + (i * 47) % 219 + floor(wave(tick + i * 15, 84) / 8);
    const y = 139 - (floor(tick / (6 + i % 3)) + i * 53) % 151;
    const radius = 2 + i % 5;
    for (let dy = -radius; dy <= radius; ++dy) {
      const dx = floor(sqrt(radius * radius - dy * dy));
      dot(x - dx, y + dy, 0x24b4);
      dot(x + dx, y + dy, 0x6fff);
    }
  }
  for (let i = 0; i < 10; ++i) {
    const move = (floor(tick * (18 + i % 4 * 5) / 60) + i * 41) % (width + 70);
    const left = i % 3 === 1;
    const x = left ? width + 28 - move : move - 28;
    const y = 14 + i * 8 + floor(wave(tick + i * 31, 140) / 8);
    fish(i % 5, x, y, left ? -1 : 1, tick);
  }
  jelly(131 + floor(wave(tick, 318) / 5), 38 + floor(wave(tick + 25, 90) / 6), tick);
  characters(tick);
  reef(tick);
};
