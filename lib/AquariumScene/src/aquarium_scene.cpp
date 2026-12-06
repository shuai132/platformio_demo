#include "aquarium_scene.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <initializer_list>

namespace {

constexpr int kSceneWidth = 280, kSceneHeight = 240;
constexpr int kScaleBase = kSceneWidth * aquarium::kHeight <= kSceneHeight * aquarium::kWidth ? kSceneHeight : kSceneWidth;
constexpr int kAvailablePixels = kScaleBase == kSceneHeight ? aquarium::kHeight : aquarium::kWidth;
constexpr int kScalePixels = kAvailablePixels < kScaleBase ? kAvailablePixels : kScaleBase;

struct Viewport {
  int scalePixels, width, height, left, right, top;

  // Keep the seabed at the lower edge in both views.
  constexpr explicit Viewport(int pixels)
      : scalePixels(pixels),
        width((aquarium::kWidth * kScaleBase + pixels - 1) / pixels),
        height((aquarium::kHeight * kScaleBase + pixels - 1) / pixels),
        left((kSceneWidth - width) / 2), right(left + width), top(kSceneHeight - height) {}

  int scale(int value) const { return value * scalePixels / kScaleBase; }
  int xPixel(int x) const { return scale(x - left); }
  int yPixel(int y) const { return scale(y - top); }

  // Reposition anchors in the visible water while keeping object shapes proportional.
  float spreadX(float x) const { return x + left + x * (float(width - kSceneWidth) / kSceneWidth); }
  float spreadY(float y) const { return y + top + y * (float(height - kSceneHeight) / kSceneHeight); }
};

constexpr Viewport kWideView(kScalePixels);
constexpr Viewport kCloseView(kScalePixels * 5 / 4);

inline int min(int a, int b) {
  return std::min(a, b);
}
inline int max(int a, int b) {
  return std::max(a, b);
}
inline float constrain(float x, float low, float high) {
  return fminf(high, fmaxf(low, x));
}
constexpr float kPi = 3.14159265f;

struct Point {
  float x;
  float y;

  Point operator+(Point offset) const {
    return {x + offset.x, y + offset.y};
  }
};

template <int Segments>
struct Arc {
  Point samples[Segments + 1];

  Arc(float start, float end) {
    for (int i = 0; i <= Segments; ++i) {
      const float angle = start + (end - start) * (float(i) / Segments);
      samples[i] = {cosf(angle), sinf(angle)};
    }
  }
};

struct Rgb {
  int red;
  int green;
  int blue;
};

constexpr uint16_t rgb565(Rgb color, int brightness) {
  return ((color.red * brightness / 255) >> 3) << 11 | ((color.green * brightness / 255) >> 2) << 5 | ((color.blue * brightness / 255) >> 3);
}

struct Ink {
  uint16_t pixel;
  constexpr explicit Ink(Rgb color, int brightness = 255) : pixel(rgb565(color, brightness)) {}
};

constexpr Ink kCyan({105, 255, 248});
constexpr Ink kPurple({218, 139, 255});
constexpr Ink kGold({255, 223, 99});
constexpr Ink kPink({255, 145, 187});
constexpr Ink kGreen({115, 250, 153});
constexpr Ink kWhite({222, 255, 245});
constexpr Ink kCurrent({47, 147, 161});
constexpr Ink kTeal({55, 203, 160});
constexpr Ink kOrange({255, 165, 105});

class Neon {
 public:
  Neon(uint16_t* pixels, const Viewport& view) : pixels_(pixels), view_(&view) {
    std::fill_n(pixels_, aquarium::kWidth * aquarium::kHeight, uint16_t{0});
  }

  const Viewport& view() const { return *view_; }

  Neon mirroredAt(float x, bool mirror) const {
    Neon view = *this;
    view.mirrored_ = mirror;
    view.mirrorAxis_ = 2 * view_->xPixel(lroundf(x));
    return view;
  }

  void line(Point from, Point to, const Ink& ink) {
    linePixels(pixelPoint(from), pixelPoint(to), ink);
  }

  void oval(Point center, int rx, int ry, const Ink& ink) {
    ovalAt(center, 0, 0, rx, ry, ink);
  }

  // Anchor small adjoining details to the same pixel before applying offsets.
  void ovalAt(Point anchor, int offsetX, int offsetY, int rx, int ry, const Ink& ink) {
    const int x = view_->xPixel(lroundf(anchor.x)) + view_->scale(offsetX);
    const int y = view_->yPixel(lroundf(anchor.y)) + view_->scale(offsetY);
    rx = view_->scale(rx);
    ry = view_->scale(ry);
    for (int dy = -ry; dy <= ry; ++dy) {
      const float t = ry ? float(dy) / ry : 0;
      const int dx = lroundf(rx * sqrtf(1 - t * t));
      span(x - dx, x + dx + 1, y + dy, ink.pixel);
    }
  }

  template <size_t N>
  void fill(Point origin, const Point (&points)[N], const Ink& ink) {
    struct Edge {
      Point start, delta;
      int firstRow, endRow;
    };
    Edge edges[N];
    size_t edgeCount = 0;
    int top = kSceneHeight;
    int bottom = view_->top;
    for (size_t i = 0; i < N; ++i) {
      const Point a = origin + points[i], b = origin + points[(i + 1) % N];
      // Include the lower-y endpoint and exclude the upper-y endpoint.
      const int aRow = ceilf(a.y), bRow = ceilf(b.y);
      if (aRow == bRow) continue;
      const int firstRow = min(aRow, bRow), endRow = max(aRow, bRow);
      edges[edgeCount++] = {a, {b.x - a.x, b.y - a.y}, firstRow, endRow};
      top = min(top, firstRow);
      bottom = max(bottom, endRow);
    }
    for (int y = top; y < bottom; ++y) {
      const int firstPixelRow = view_->yPixel(y), endPixelRow = view_->yPixel(y + 1);
      if (firstPixelRow == endPixelRow || endPixelRow <= 0 || firstPixelRow >= aquarium::kHeight) continue;
      float crossings[N];
      int count = 0;
      for (size_t i = 0; i < edgeCount; ++i) {
        const Edge& edge = edges[i];
        if (y >= edge.firstRow && y < edge.endRow) {
          crossings[count++] = edge.start.x + (y - edge.start.y) * edge.delta.x / edge.delta.y;
        }
      }
      std::sort(crossings, crossings + count);
      for (int i = 1; i < count; i += 2) {
        const int left = view_->xPixel(ceilf(crossings[i - 1])), right = view_->xPixel(ceilf(crossings[i]));
        for (int row = firstPixelRow; row < endPixelRow; ++row) span(left, right, row, ink.pixel);
      }
    }
  }

  template <size_t N>
  void path(Point origin, const Point (&points)[N], const Ink& ink) {
    stroke(N - 1, ink, [&](int i) { return origin + points[i]; });
  }

  template <typename Sample>
  void curve(int segments, const Ink& ink, Sample sample) {
    stroke(segments, ink, [&](int i) { return sample(i == 0 ? 0 : float(i) / segments); });
  }

  void arc(Point center, float rx, float ry, float start, float end, const Ink& ink, int segments = 16) {
    curve(segments, ink, [&](float t) {
      const float angle = start + (end - start) * t;
      return center + Point{rx * cosf(angle), ry * sinf(angle)};
    });
  }

  template <int Segments>
  void arc(Point center, float rx, float ry, const Arc<Segments>& shape, const Ink& ink) {
    stroke(Segments, ink, [&](int i) {
      return center + Point{rx * shape.samples[i].x, ry * shape.samples[i].y};
    });
  }

  void ring(Point center, float rx, float ry, const Ink& ink, int segments = 16) {
    arc(center, rx, ry, 0, 2 * kPi, ink, segments);
  }

  void dot(Point center, const Ink& ink) {
    const PixelPoint point = pixelPoint(center);
    linePixels(point, point, ink);
  }

  void bubbleBody(Point center, float radius, float height) {
    const int left = max(view_->left, ceilf(center.x - radius));
    const int right = min(view_->right - 1, floorf(center.x + radius));
    const int top = max(view_->top, ceilf(center.y - height));
    const int bottom = min(kSceneHeight - 1, floorf(center.y + height));
    for (int y = top; y <= bottom; ++y) {
      const float ny = (y - center.y) / height;
      for (int x = left; x <= right; ++x) {
        const float nx = (x - center.x) / radius;
        const float distance = nx * nx + ny * ny;
        if (distance <= 1) {
          const float nz = sqrtf(1 - distance);
          const float light = fmaxf(0, 0.7f * nz - 0.42f * nx - 0.57f * ny);
          addLight(x, y, rgb565({56, 186, 225}, 9 + int(48 * light * light)));
        }
      }
    }
  }

 private:
  struct PixelPoint {
    int x, y;
  };

  PixelPoint pixelPoint(Point point) const {
    return {reflectX(view_->xPixel(lroundf(point.x))), view_->yPixel(lroundf(point.y))};
  }

  template <typename Sample>
  void stroke(int segments, const Ink& ink, Sample sample) {
    PixelPoint previous = pixelPoint(sample(0));
    for (int i = 1; i <= segments; ++i) {
      const PixelPoint next = pixelPoint(sample(i));
      linePixels(previous, next, ink);
      previous = next;
    }
  }

  void linePixels(PixelPoint from, PixelPoint to, const Ink& ink) {
    int x = from.x, y = from.y;
    const int dx = abs(to.x - x), dy = -abs(to.y - y), sx = x < to.x ? 1 : -1, sy = y < to.y ? 1 : -1;
    int error = dx + dy;
    for (;;) {
      if (unsigned(x) < unsigned(aquarium::kWidth) && unsigned(y) < unsigned(aquarium::kHeight))
        pixels_[y * aquarium::kWidth + x] = ink.pixel;
      if (x == to.x && y == to.y) break;
      const int twice = 2 * error;
      if (twice >= dy) {
        error += dy;
        x += sx;
      }
      if (twice <= dx) {
        error += dx;
        y += sy;
      }
    }
  }

  int reflectX(int x) const {
    return mirrored_ ? mirrorAxis_ - x : x;
  }

  void span(int left, int right, int row, uint16_t color) {
    if (unsigned(row) >= unsigned(aquarium::kHeight)) return;
    if (mirrored_) {
      // The right boundary is exclusive, so reflect the last covered pixel first.
      const int reflectedLeft = reflectX(right - 1);
      right = reflectX(left) + 1;
      left = reflectedLeft;
    }
    left = max(0, left);
    right = min(aquarium::kWidth, right);
    if (left < right) std::fill(pixels_ + row * aquarium::kWidth + left, pixels_ + row * aquarium::kWidth + right, color);
  }

  void addLight(int x, int y, uint16_t light) {
    // Keep joints as bright as the rest of the stroke and let colors overlap.
    const int column = reflectX(view_->xPixel(x));
    if (unsigned(column) >= unsigned(aquarium::kWidth)) return;
    auto& pixel = pixels_[view_->yPixel(y) * aquarium::kWidth + column];
    pixel = max(pixel & 0xf800, light & 0xf800) | max(pixel & 0x07e0, light & 0x07e0) | max(pixel & 0x001f, light & 0x001f);
  }

  uint16_t* pixels_;
  const Viewport* view_;
  bool mirrored_ = false;
  int mirrorAxis_ = 0;
};

void drawWater(Neon& neon, float time) {
  const Viewport& view = neon.view();
  const Arc<12> outline(0, 2 * kPi);
  const Arc<6> highlight(0.08f, 0.68f * kPi);
  const Arc<5> innerHighlight(1.04f * kPi, 1.48f * kPi);
  for (int i = 0; i < 13; ++i) {
    const float drift = fmodf(time * (7 + i % 4) + i * 53, view.height + 16);
    const Point center{view.spreadX(23 + float(i * 43 % 237)) + 4 * sinf(time + i), kSceneHeight + 8 - drift};
    const float radius = 2.4f + (i % 5) * 0.98f;
    const float height = radius * (1.0f + 0.11f * sinf(time * 2 + i));
    neon.bubbleBody(center, radius, height);
    neon.arc(center, radius, height, outline, kCurrent);
    neon.arc(center, radius, height, highlight, kCyan);
    if (radius > 4) {
      neon.arc(center + Point{-0.7f, -0.6f}, radius * 0.58f, height * 0.61f, innerHighlight, kWhite);
      neon.dot(center + Point{radius * 0.42f, height * 0.45f}, kTeal);
    } else {
      neon.dot(center + Point{-radius * 0.56f, -height * 0.61f}, kCyan);
    }
  }
  for (int i = 0; i < 9; ++i) {
    const Point point{view.spreadX(20 + float(i * 47 % 244)), view.spreadY(24 + float(i * 37 % 182))};
    neon.dot(point, sinf(time * 1.4f + i) > 0.75f ? kGold : kCurrent);
  }
}

void drawKelp(Neon& n, float time) {
  constexpr Ink deep({17, 74, 83}), jade({28, 132, 109}), blade({51, 177, 132});
  struct Plant {
    int x, height, lean, width;
    bool leaves;
  };
  constexpr Plant bed[] = {{7, 49, 9, 5, false}, {40, 39, -8, 6, false}, {204, 47, 12, 5, false}, {260, 60, -9, 6, false}, {20, 61, 9, 6, true},
                           {51, 32, 8, 5, true}, {227, 82, 7, 7, false}, {246, 54, 9, 6, true},   {269, 35, -5, 5, false}};
  for (const auto& p : bed) {
    const float phase = time * 1.4f + p.x * 0.17f;
    const auto stem = [&](float t) {
      return Point{n.view().spreadX(p.x) + t * (p.lean + 7 * sinf(phase + 4 * t)), 241 - p.height * t};
    };
    Point outline[22], ridge[11];
    for (int j = 0; j <= 10; ++j) {
      const float t = j * 0.1f;
      const Point axis = stem(t);
      const float width = (p.leaves ? 2.3f : p.width) * (0.2f * (1 - t) + sinf(kPi * t)) * (0.86f + 0.14f * cosf(phase + 7 * t));
      outline[j] = axis + Point{-width, 0};
      outline[21 - j] = axis + Point{width, 0};
      ridge[j] = axis + Point{-0.25f * width, 0};
    }
    n.fill({}, outline, p.x % 2 ? deep : jade);
    n.path({}, ridge, p.leaves ? blade : kTeal);
    if (p.leaves)
      for (int j = 0; j < 5; ++j) {
        const Point root = stem(0.13f + j * 0.145f);
        const float side = j % 2 ? 1 : -1, width = side * (14 - j + 2 * sinf(phase + j));
        const Point leaf[] = {{0, 0}, {0.2f * width, -7}, {0.66f * width, -13}, {width, -14}, {width, -9}, {width * 0.76f, -4}, {width * 0.4f, -1}};
        n.fill(root, leaf, j % 2 ? jade : blade);
        n.line(root + Point{0.18f * width, -2}, root + Point{0.78f * width, -10}, kTeal);
      }
  }

  constexpr Ink amber({229, 164, 93}), coral({234, 131, 145});
  struct Tuft {
    Point root;
    float height;
    int leaves;
  };
  constexpr Tuft tufts[] = {{{78, 241}, 16, 3}, {{117, 240}, 25, 5}, {{142, 241}, 11, 3}, {{176, 240}, 20, 4}};
  for (const auto& tuft : tufts) {
    const float current = sinf(time * 1.2f + tuft.root.x * 0.09f);
    const Point root{n.view().spreadX(tuft.root.x), tuft.root.y};
    for (int j = 0; j < tuft.leaves; ++j) {
      const float fan = 2.0f * j / (tuft.leaves - 1) - 1;
      const float h = tuft.height * (1 - 0.4f * fabsf(fan));
      const float x = fan * h * 0.68f + current * 2;
      const Point tip{x, -h};
      const Point leaf[] = {{fan * 2, 0}, {x * 0.28f - 2, -h * 0.42f},
                            {x * 0.72f - 1, -h * 0.78f}, tip,
                            {x * 0.66f + 2, -h * 0.64f}, {x * 0.28f + 1, -h * 0.23f}};
      n.fill(root, leaf, j % 2 ? deep : jade);
      if (tuft.height >= 20 && (j == 1 || j == tuft.leaves - 1)) {
        n.oval(root + tip, 1, 1, j == 1 ? coral : amber);
      }
    }
  }
}

// Wrap only after the tail has cleared the panel.
float swimAlong(const Viewport& view, float origin, float direction, float distance) {
  constexpr float margin = 42;
  const float span = view.width + 2 * margin;
  const float start = view.spreadX(origin);
  const float along = direction > 0 ? start - view.left + margin : view.right + margin - start;
  const float travel = fmodf(along + distance, span);
  return direction > 0 ? travel - margin + view.left : view.right + margin - travel;
}

float swimX(const Viewport& view, float time, float origin, float velocity) {
  return swimAlong(view, origin, velocity, time * fabsf(velocity));
}

struct SwimRhythm {
  float period, push, glide, coastSpeed, boostSpeed, offset;
};

struct SwimStroke {
  float distance, tail;
};

// Integral of smoothstep on [0, u]. Integrating the speed makes position depend only on time.
float sweptDistance(float u) {
  return u * u * u * (1 - 0.5f * u);
}

SwimStroke sampleSwim(float time, const SwimRhythm& rhythm) {
  const float elapsed = time + rhythm.offset;
  const float cycles = floorf(elapsed / rhythm.period);
  const float phase = elapsed - cycles * rhythm.period;
  const float push = fminf(phase / rhythm.push, 1);
  const float glide = constrain((phase - rhythm.push) / rhythm.glide, 0, 1);
  const float boost = cycles * (rhythm.push + rhythm.glide) * 0.5f +
                      rhythm.push * sweptDistance(push) + rhythm.glide * (glide - sweptDistance(glide));
  // Two quick tail beats for the push. During the glide the tail barely moves.
  const float tail = 0.45f * sinf(elapsed * 3) + 16 * push * (1 - push) * sinf(4 * kPi * push);
  return {rhythm.coastSpeed * elapsed + rhythm.boostSpeed * boost, tail};
}

constexpr SwimRhythm kAnglerfishRhythm{3.4f, 0.55f, 2.05f, 27, 24, 0.40f};
constexpr SwimRhythm kClownfishRhythm{1.45f, 0.24f, 0.46f, 17, 36, 0.62f};
constexpr SwimRhythm kBlueTangRhythm{2.14f, 0.32f, 1.25f, 29, 49, 1.07f};
constexpr SwimRhythm kFastFishRhythm{1.65f, 0.36f, 0.96f, 105, 115, 0.20f};

unsigned routeHash(unsigned seed) {
  seed ^= seed >> 16;
  seed *= 0x7feb352du;
  seed ^= seed >> 15;
  seed *= 0x846ca68bu;
  return seed ^ (seed >> 16);
}

struct FishRoute {
  float startX, depth, range;
  unsigned seed;
  bool startsRight;
};

struct FishPose {
  Point center;
  bool right;
};

FishPose followFishRoute(const Viewport& view, const FishRoute& route, float time, float distance) {
  constexpr float margin = 42;
  const float crossing = view.width + 2 * margin;
  const float stride = crossing + 10 + (route.seed % 23);
  const float start = view.spreadX(route.startX);
  const float offset = route.startsRight ? start - view.left + margin : view.right + margin - start;
  const float travel = offset + distance;
  const unsigned pass = static_cast<unsigned>(travel / stride);
  const float along = travel - pass * stride;
  // Each pair of completed passes covers both directions. The order differs by fish and pair.
  const bool right = pass == 0 ? route.startsRight : (pass % 2 == 0) != (routeHash(route.seed + (pass - 1) / 2) % 2 != 0);
  const float x = right ? view.left - margin + along : view.right + margin - along;
  const unsigned depth = routeHash(route.seed ^ (pass * 0x9e3779b9u));
  const float u = fminf(1, along / crossing);
  const float entry = float(depth & 255) / 127.5f - 1;
  const float exit = float((depth >> 8) & 255) / 127.5f - 1;
  const float arc = float((depth >> 16) & 255) / 127.5f - 1;
  const float lane = route.depth + route.range * (entry + (exit - entry) * u + 1.6f * arc * u * (1 - u));
  return {{x, view.spreadY(lane) + 3 * sinf(time * 1.4f + (route.seed % 11))}, right};
}

constexpr Ink kOceanBlue({47, 123, 209});
constexpr Ink kFinViolet({101, 76, 183});
constexpr Ink kDeepTeal({37, 137, 159});
constexpr Ink kVermilion({239, 108, 51});
constexpr Ink kDarkEye({21, 29, 55});

FishPose anglerfishPose(const Viewport& view, float time, float distance) {
  return followFishRoute(view, {130, 117, 31, 0x9123u, true}, time, distance);
}

void drawAnglerfish(Neon& canvas, float time) {
  constexpr Ink skin({50, 57, 133}), cheek({74, 112, 178}), outline({139, 164, 241});
  constexpr Ink mouth({13, 16, 44}), teeth({255, 236, 180});
  const SwimStroke swim = sampleSwim(time, kAnglerfishRhythm);
  const FishPose pose = anglerfishPose(canvas.view(), time, swim.distance);
  const Point c = pose.center;
  Neon n = canvas.mirroredAt(c.x, !pose.right);

  const Point tail[] = {{-17, 0}, {-33, -9 + swim.tail}, {-29, swim.tail}, {-33, 9 + swim.tail}, {-17, 2}, {-17, 0}};
  constexpr Point dorsal[] = {{-16, -6}, {-14, -15}, {-9, -12}, {-6, -20}, {0, -15}, {3, -11}};
  n.fill(c, tail, cheek);
  n.path(c, tail, outline);
  n.fill(c, dorsal, skin);
  n.path(c, dorsal, outline);

  constexpr Point head[] = {{-22, 0}, {-17, -8}, {-9, -14}, {2, -17}, {12, -16}, {19, -12}, {23, -6}, {24, 2},
                            {21, 9}, {15, 14}, {6, 16}, {-5, 13}, {-15, 8}, {-20, 4}, {-22, 0}};
  constexpr Point face[] = {{-15, -5}, {-7, -12}, {3, -15}, {12, -14}, {19, -10}, {22, -5}, {22, 4}, {14, 9},
                            {4, 9}, {-7, 6}, {-14, 1}};
  n.fill(c, head, skin);
  n.fill(c, face, cheek);
  n.path(c, head, outline);

  constexpr Point grin[] = {{0, 3}, {7, 1}, {15, 0}, {22, 3}, {20, 8}, {15, 12}, {7, 12}, {2, 9}, {0, 3}};
  n.fill(c, grin, mouth);
  n.path(c, grin, skin);
  constexpr Point leftTooth[] = {{4, 2}, {8, 1}, {7, 6}};
  constexpr Point middleTooth[] = {{10, 1}, {15, 0}, {14, 6}};
  constexpr Point rightTooth[] = {{17, 1}, {21, 2}, {19, 7}};
  constexpr Point lowerTooth[] = {{12, 11}, {15, 7}, {17, 10}};
  n.fill(c, leftTooth, teeth);
  n.fill(c, middleTooth, teeth);
  n.fill(c, rightTooth, teeth);
  n.fill(c, lowerTooth, teeth);

  const Point eye = c + Point{11, -8};
  n.ovalAt(eye, -2, 0, 6, 5, skin);
  n.oval(eye, 4, 4, kWhite);
  n.ovalAt(eye, 2, 0, 2, 3, kDarkEye);
  n.ovalAt(eye, 2, -2, 0, 0, kWhite);
  constexpr Point gill[] = {{-7, -3}, {-10, -1}, {-10, 2}, {-8, 5}};
  n.path(c, gill, outline);
  n.dot(c + Point{-14, -3}, kCyan);
  n.dot(c + Point{-11, -6}, outline);

  const Point lamp{25 + 2 * sinf(time * 4), -22 + 2 * sinf(time * 4 + 0.8f)};
  n.curve(9, outline, [&](float t) {
    const float u = 1 - t;
    return c + Point{6 * u * u + 29 * u * t + lamp.x * t * t, -15 * u * u - 76 * u * t + lamp.y * t * t};
  });
  constexpr float breathSeconds = 3.2f;
  const float glow = 0.5f - 0.5f * cosf(time * (2 * kPi / breathSeconds));
  const int haloRadius = lroundf(5 + 3 * glow);
  n.oval(c + lamp, haloRadius, haloRadius, Ink({104, 64, 40}, 40 + int(215 * glow)));
  n.oval(c + lamp, 4, 4, Ink({255, 223, 99}, 85 + int(170 * glow)));
  n.oval(c + lamp + Point{-1, -1}, 2, 2, Ink({255, 249, 211}, 100 + int(155 * glow)));
}

void drawAngelfish(Neon& canvas, float time) {
  const FishPose pose = followFishRoute(canvas.view(), {55, 126, 28, 0x36f1u, true}, time, 21 * time);
  const Point center = pose.center;
  Neon neon = canvas.mirroredAt(center.x, !pose.right);
  const float flutter = 2 * sinf(time * 8);
  const Point outline[] = {{15, 0},  {8, -6}, {3, -17}, {-5, -11}, {-11, -3}, {-20 + flutter, -7}, {-18 + flutter, 7},
                           {-11, 3}, {-4, 9}, {-1, 15}, {7, 6},    {15, 0}};
  constexpr Point stripe[] = {{4, -11}, {-1, -4}, {-2, 3}, {2, 10}};
  neon.fill(center, outline, kFinViolet);
  neon.path(center, outline, kPurple);
  neon.path(center, stripe, kCyan);
  neon.dot(center + Point{8, -1}, kWhite);
}

void drawPufferfish(Neon& canvas, float time) {
  constexpr Ink rim({142, 73, 69}), rust({197, 105, 62}), gold({249, 175, 75});
  constexpr Ink cream({255, 230, 169}), glint({255, 211, 117}), blush({238, 130, 111});
  const FishPose pose = followFishRoute(canvas.view(), {220, 121, 21, 0x85a13u, false}, time, 23 * time);
  const Point c = pose.center;
  Neon n = canvas.mirroredAt(c.x, !pose.right);

  const float wag = 1.6f * sinf(time * 6);
  const Point tail[] = {{-10, 0}, {-20, -5 + wag}, {-18, wag}, {-20, 5 + wag}, {-10, 2}, {-10, 0}};
  n.fill(c, tail, rust);
  n.path(c, tail, glint);
  // Short points on the back suggest soft spines without breaking up the face.
  constexpr Point spines[] = {{-13, -2}, {-15, -7}, {-10, -7}, {-10, -11}, {-5, -10}, {-3, -15}, {0, -11},
                               {5, -14}, {6, -10}, {11, -10}, {12, -5}, {0, 0}, {-13, -2}};
  n.fill(c, spines, rust);
  n.path(c, spines, glint);
  n.oval(c, 13, 12, rim);
  n.oval(c + Point{0, -1}, 12, 10, gold);
  n.oval(c + Point{1, 3}, 10, 7, cream);
  constexpr Point freckles[] = {{-8, -5}, {-5, -7}, {-3, -4}, {0, -8}};
  for (Point p : freckles) n.dot(c + p, rust);
  n.oval(c + Point{-6, 3 + 0.35f * wag}, 3, 2, rust);
  n.dot(c + Point{-6, 2 + 0.35f * wag}, glint);

  const Point eye = c + Point{4, -3};
  if (fmodf(time + 0.4f, 4.8f) < 0.12f) {
    n.line(eye + Point{-2, 0}, eye + Point{2, 0}, kDarkEye);
  } else {
    n.oval(eye, 4, 4, kDarkEye);
    n.dot(eye + Point{1, -1}, kWhite);
  }
  n.oval(c + Point{2, 2.8f}, 2, 1, blush);
  constexpr Point smile[] = {{7, 3}, {8.5f, 4.4f}, {10, 3.3f}};
  n.path(c, smile, rim);
}

void drawClownfish(Neon& canvas, float time) {
  const SwimStroke swim = sampleSwim(time, kClownfishRhythm);
  const FishPose pose = followFishRoute(canvas.view(), {211, 51, 24, 0xa52du, false}, time, swim.distance);
  const Point center = pose.center;
  Neon neon = canvas.mirroredAt(center.x, pose.right);
  const Point tail[] = {{11, 0}, {20, -6 + swim.tail}, {20, 6 + swim.tail}, {11, 0}};
  neon.oval(center, 12, 7, kVermilion);
  neon.fill(center, tail, kOrange);
  neon.arc(center + Point{1, 0}, 4, 7, 0.52f * kPi, 1.48f * kPi, kWhite, 9);
  neon.arc(center + Point{8, 0}, 3, 5, 0.55f * kPi, 1.45f * kPi, kGold, 7);
  neon.dot(center + Point{-7, -1}, kWhite);
}

void drawReefFish(Neon& canvas, float time) {
  // Blue tang: oval cobalt body, dark flank marking and yellow tail.
  const SwimStroke swim = sampleSwim(time, kBlueTangRhythm);
  const FishPose tangPose = followFishRoute(canvas.view(), {266, 84, 34, 0xc3a9u, false}, time, swim.distance);
  const Point tang = tangPose.center;
  Neon n = canvas.mirroredAt(tang.x, tangPose.right);
  const Point tail[] = {{10, 0}, {22, -6 + swim.tail}, {20, 0}, {22, 6 + swim.tail}};
  n.fill(tang, tail, kGold);
  n.oval(tang, 13, 8, kOceanBlue);
  n.arc(tang + Point{3, -1}, 8, 4, 0.8f * kPi, 2.15f * kPi, kDarkEye, 12);
  n.line(tang + Point{6, 2}, tang + Point{11, 0}, kDarkEye);
  n.dot(tang + Point{-9, -2}, kWhite);

  // Longnose butterflyfish: pointed snout, yellow flank and a black eye stripe.
  const FishPose butterflyPose = followFishRoute(canvas.view(), {21, 76, 30, 0x512bu, true}, time, 25 * time);
  const Point butterfly = butterflyPose.center;
  n = canvas.mirroredAt(butterfly.x, !butterflyPose.right);
  const float flick = 2 * sinf(time * 7);
  const Point body[] = {{17, 2}, {8, -3}, {4, -9}, {-4, -10}, {-10, -4}, {-10, 3}, {-3, 9}, {5, 7}, {9, 3}};
  const Point fan[] = {{-8, 0}, {-16, -5 + flick}, {-16, 5 + flick}};
  n.fill(butterfly, fan, kOrange);
  n.fill(butterfly, body, kGold);
  n.line(butterfly + Point{4, -7}, butterfly + Point{7, 4}, kDarkEye);
  n.dot(butterfly + Point{6, -2}, kWhite);
  n.oval(butterfly + Point{-6, -3}, 2, 2, kDarkEye);
}

void drawFastFish(Neon& canvas, float time) {
  constexpr Ink silver({159, 205, 222});
  const SwimStroke swim = sampleSwim(time, kFastFishRhythm);
  const FishPose pose = followFishRoute(canvas.view(), {106, 71, 53, 0x4a73u, true}, time, swim.distance);
  const Point center = pose.center;
  Neon n = canvas.mirroredAt(center.x, !pose.right);
  const float tailTip = swim.tail + 0.8f * sinf(time * 13);
  const Point tail[] = {{-14, 0}, {-25, -7 + tailTip}, {-22, tailTip}, {-25, 7 + tailTip}};
  constexpr Point body[] = {{17, 0}, {8, -4}, {-2, -5}, {-9, -3}, {-16, 0}, {-8, 3}, {5, 4}, {13, 2}};
  constexpr Point dorsal[] = {{-4, -3}, {1, -8}, {6, -4}};
  constexpr Point flank[] = {{-11, 1}, {-3, 2}, {5, 2}, {13, 1}};
  n.fill(center, tail, kOceanBlue);
  n.fill(center, dorsal, kFinViolet);
  n.fill(center, body, kOceanBlue);
  n.path(center, flank, silver);
  n.dot(center + Point{10, -1}, kWhite);
}

void drawSchool(Neon& canvas, float time) {
  for (int i = 0; i < 5; ++i) {
    const FishRoute route{45.0f + i * 31, 37.0f + i * 8, 18, 0x991du + 137u * i, i % 2 == 0};
    const FishPose pose = followFishRoute(canvas.view(), route, time, time * (29 + (i * 5) % 7));
    const Point center = pose.center;
    Neon neon = canvas.mirroredAt(center.x, !pose.right);
    const float flick = 1.4f * sinf(time * 9 + i);
    const Point tail[] = {{-5, 0}, {-10, -3 + flick}, {-10, 3 + flick}, {-5, 0}};
    neon.oval(center, 5, 2, kDeepTeal);
    neon.line(center + Point{-2, 0}, center + Point{3, 0}, kCyan);
    neon.path(center, tail, kTeal);
  }
}

void drawVioletJelly(Neon& n, Point c, float phase) {
  constexpr Ink shadow({51, 34, 106}), lavender({122, 76, 180}), fringe({94, 69, 159});
  constexpr Ink shimmer({179, 217, 255}), softSpot({212, 156, 249});
  const float pulse = sinf(phase);
  const float width = 16 * (1 + 0.12f * pulse);
  const float height = 13 * (1 - 0.08f * pulse);
  for (int strand = -2; strand <= 2; ++strand) {
    const bool outer = abs(strand) == 2;
    const float reach = 32 - 4 * abs(strand) + 1.5f * pulse;
    n.curve(9, outer ? fringe : (strand ? kPurple : shimmer), [=](float t) {
      return c + Point{strand * width * 0.31f + 5 * t * sinf(phase - 6 * t + strand * 0.8f), reach * t};
    });
  }

  constexpr Point dome[] = {{-1, 0}, {-0.95f, -0.36f}, {-0.8f, -0.67f}, {-0.58f, -0.86f}, {-0.3f, -0.97f}, {0, -1},
                             {0.3f, -0.97f}, {0.58f, -0.86f}, {0.8f, -0.67f}, {0.95f, -0.36f}, {1, 0},
                             {0.82f, 0.14f}, {0.54f, 0.09f}, {0.26f, 0.18f}, {0, 0.1f}, {-0.26f, 0.18f}, {-0.54f, 0.09f},
                             {-0.82f, 0.14f}, {-1, 0}};
  Point bell[sizeof(dome) / sizeof(dome[0])];
  for (unsigned i = 0; i < sizeof(dome) / sizeof(dome[0]); ++i) bell[i] = {width * dome[i].x, height * dome[i].y};
  n.fill(c, bell, shadow);
  n.arc(c + Point{0, -1}, width * 0.85f, height * 0.68f, 1.1f * kPi, 1.86f * kPi, lavender, 9);
  n.path(c, bell, kPurple);
  n.arc(c + Point{0, -1}, width * 0.88f, height * 0.86f, 1.12f * kPi, 1.53f * kPi, shimmer, 7);

  constexpr Point largeSpots[] = {{-0.48f, -0.37f}, {-0.07f, -0.64f}, {0.37f, -0.42f}};
  for (Point spot : largeSpots) {
    const Point mark = c + Point{width * spot.x, height * spot.y};
    n.oval(mark, 2, 2, softSpot);
    n.dot(mark, kWhite);
  }
  constexpr Point freckles[] = {{-0.66f, -0.11f}, {-0.27f, -0.18f}, {0.12f, -0.24f}, {0.53f, -0.65f}, {0.67f, -0.18f}};
  for (Point spot : freckles) n.dot(c + Point{width * spot.x, height * spot.y}, shimmer);
}

enum class Jelly { Spotted, Gold };

void drawJelly(Neon& n, Point c, Jelly kind, float size, float phase, float squeeze = 0, float wake = 0) {
  const Ink& rim = kind == Jelly::Gold ? kGold : kCyan;
  const Ink& base = kind == Jelly::Gold ? kVermilion : kDeepTeal;
  const float width = size * (1 + 0.11f * sinf(phase) - 0.24f * squeeze);
  const float height = size * ((kind == Jelly::Gold ? 0.55f : 0.82f) + 0.27f * squeeze);
  for (int i = -1; i <= 1; ++i) {
    n.curve(10, rim, [=](float t) {
      return c + Point{i * width * 0.53f + t * size * 0.28f * sinf(phase - 5 * t + i) - wake * t * t,
                       size * t * (1.15f - 0.23f * abs(i))};
    });
  }
  Point bell[17];
  for (int i = 0; i < 17; ++i) {
    float a = kPi + i * (kPi / 16);
    bell[i] = {width * cosf(a), height * sinf(a)};
  }
  n.oval(c, lroundf(width), max(1, lroundf(size * 0.18f)), base);
  n.fill(c, bell, base);
  n.path(c, bell, rim);
  constexpr Point spots[] = {{-0.55f, -0.36f}, {-0.22f, -0.70f}, {0.21f, -0.55f}, {0.58f, -0.32f}, {0, -0.21f}};
  for (auto spot : spots) n.oval(c + Point{width * spot.x, height * spot.y}, size >= 8 ? 1 : 0, 1, kWhite);
}

constexpr Ink kFaceLine({65, 39, 53});
constexpr Ink kCoral({245, 126, 148});
constexpr Ink kIris({46, 158, 218});

constexpr Ink kPants({175, 103, 54});
constexpr Ink kPore({202, 151, 49});

void drawSurfaceSwimmers(Neon& neon, float time) {
  const Viewport& view = neon.view();
  // The two animals use different rhythms: flapping wings and slow paddle strokes.
  const Point ray{swimX(view, time, 37, 18), view.spreadY(28) + 9 * sinf(time * 0.83f)};
  const float flap = 5 * sinf(time * 2.8f);
  const Point wings[] = {{13, 0},         {7, -4},         {-9, -10 - flap}, {-14, -9 - flap}, {-10, -3}, {-8, 0},
                         {-13, 8 + flap}, {-10, 9 + flap}, {6, 4},           {13, 1},          {13, 0}};
  neon.fill(ray, wings, kFinViolet);
  neon.path(ray, wings, kPurple);
  neon.curve(10, kPurple, [=](float t) {
    return ray + Point{-8 - 15 * t, 3 * t * sinf(time * 3 - t * 4)};
  });
  neon.dot(ray + Point{7, -2}, kWhite);
  neon.dot(ray + Point{7, 2}, kWhite);

  const Point turtle{swimX(view, time, 238, -7), view.spreadY(21) + 6 * sinf(time * 0.7f)};
  const float paddle = 5 * sinf(time * 2);
  for (int side : {-1, 1}) {
    const Point flipper[] = {{-5, side * 4.0f}, {-7 + paddle, side * 11.0f}, {-4 + paddle, side * 10.0f}, {0, side * 5.0f}};
    neon.fill(turtle, flipper, kTeal);
    neon.line(turtle + Point{7, side * 3.0f}, turtle + Point{10, side * 6.0f}, kGreen);
  }
  neon.oval(turtle, 10, 6, kTeal);
  neon.ring(turtle, 9, 6, kGreen);
  neon.ring(turtle, 4, 3, kGreen, 6);
  neon.oval(turtle + Point{-12, 0}, 4, 3, kGreen);
  neon.dot(turtle + Point{-14, -1}, kFaceLine);
}

constexpr Ink kPlum({121, 41, 118});
constexpr Ink kHotPink({255, 91, 181});
constexpr Ink kIce({100, 249, 255});
constexpr Ink kMidnight({34, 28, 74});
constexpr Ink kPeach({255, 149, 177});
constexpr Ink kRose({223, 84, 146});
constexpr Ink kLemon({255, 217, 67});
constexpr Ink kButter({255, 244, 141});
constexpr Ink kOchre({235, 152, 45});

struct Cubic {
  Point first, second, end;
};

// Sample the same closed contour for the colored face and its one-pixel rim.
template <size_t N>
void silhouette(Neon& canvas, Point origin, Point start, const Cubic (&curves)[N], const Ink& fill, const Ink& rim) {
  Point points[1 + N * 6];
  points[0] = start;
  int count = 1;
  for (const Cubic& curve : curves) {
    for (int i = 1; i <= 6; ++i) {
      float t = i / 6.0f, u = 1 - t;
      float a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
      points[count++] = {a * start.x + b * curve.first.x + c * curve.second.x + d * curve.end.x,
                         a * start.y + b * curve.first.y + c * curve.second.y + d * curve.end.y};
    }
    start = curve.end;
  }
  canvas.fill(origin, points, fill);
  canvas.path(origin, points, rim);
}

float ease(float phase, float start, float end) {
  const float t = fminf(1, fmaxf(0, (phase - start) / (end - start)));
  return t * t * (3 - 2 * t);
}

float gesture(float t, float begin, float peak, float release, float end) {
  return ease(t, begin, peak) - ease(t, release, end);
}

struct Chase {
  Point feet[2]{};
  Point body{};
  float swing{}, held{}, attention{}, bounce{}, armSway{}, airborne{}, depth{}, turn{};
};

// A single upward rebound with zero displacement at either end.
float rebound(float time, float start, float duration) {
  const float u = constrain((time - start) / duration, 0, 1);
  return 4 * u * (1 - u);
}

// Each foot stays planted until its own step. The hips pass over the supporting foot.
Chase chase(float t, float distance, bool miss) {
  Chase pose;
  for (int i = 0; i < 2; ++i) {
    const int step = distance > 0 ? 1 - i : i;
    float out = ease(t, 0.45f + step * 0.50f, 0.92f + step * 0.50f);
    const float retreat = miss ? 3.9f : 5.25f;
    float back = ease(t, retreat + (1 - step) * 0.54f, retreat + 0.53f + (1 - step) * 0.54f);
    pose.feet[i] = {distance * (out - back), -4 * (sinf(kPi * out) + sinf(kPi * back))};
  }
  pose.body = {(pose.feet[0].x + pose.feet[1].x) * 0.5f, (pose.feet[0].y + pose.feet[1].y) * 0.32f + 2 * gesture(t, 1.42f, 1.76f, 1.82f, 2.05f)};
  pose.swing = -0.24f * gesture(t, 1.46f, 1.76f, 1.77f, 1.99f) + gesture(t, 1.78f, 2.13f, miss ? 2.36f : 4.32f, miss ? 3.48f : 5.18f);
  pose.held = miss ? 0 : gesture(t, 2.04f, 2.16f, 4.35f, 5.12f);
  pose.bounce = miss ? 0 : 3.8f * rebound(t, 2.18f, 0.48f) + 2.4f * rebound(t, 2.72f, 0.38f);
  pose.attention = gesture(t, 0, 0.32f, miss ? 3.7f : 4.9f, miss ? 4.35f : 5.5f);
  return pose;
}

Point interpolate(Point a, Point b, float amount) {
  return {a.x + (b.x - a.x) * amount, a.y + (b.y - a.y) * amount};
}

struct DepthVertex {
  float x, y, z;
};

struct ProjectedVertex {
  Point point;
  float depth;
};

struct DepthCamera {
  float scale, sine, cosine, tiltSine, tiltCosine;

  ProjectedVertex project(DepthVertex vertex) const {
    const float near = sine * vertex.x + cosine * vertex.z;
    const float perspective = scale / (1 - near * scale / 160);
    const float x = cosine * vertex.x - sine * vertex.z;
    return {{(x * tiltCosine - vertex.y * tiltSine) * perspective,
             (x * tiltSine + vertex.y * tiltCosine) * perspective}, near};
  }
};

enum class DepthMotion { Sweep, Inspect, Dive };

struct DepthPass {
  float phase, focusX, focusY, yaw, scale;
  bool active, fromRight, exitsRight;
  DepthMotion motion;
};

DepthPass selectDepthPass(float time) {
  // Each slot can contain a different action at a different time, or stay empty.
  constexpr float slotSeconds = 13.5f;
  const unsigned slot = static_cast<unsigned>(time / slotSeconds);
  const unsigned route = routeHash(slot + 0x1985u);
  const unsigned camera = routeHash(slot + 0xb35au);
  const bool fromRight = (slot % 2 == 0) != (routeHash(slot / 2 + 0x31u) % 2 != 0);
  const float offset = slot == 0 ? 0.0f : 0.4f + (route & 255) * (2.6f / 255);
  const float tempo = 1.18f + ((route >> 8) & 255) * (0.31f / 255);
  const unsigned order = routeHash(slot / 3 + 0x62afu);
  const auto motion = static_cast<DepthMotion>(((order & 1 ? slot % 3 : 2 - slot % 3) + ((order >> 1) % 3)) % 3);
  const float side = (camera & 1) ? 1.0f : -1.0f;
  return {(time - slot * slotSeconds - offset) * tempo,
          105 + ((camera >> 1) & 127) * (74.0f / 127),
          96 + ((camera >> 8) & 255) * (32.0f / 255),
          kPi * (90 + side * (12 + ((camera >> 16) & 31) * (22.0f / 31))) / 180,
          1.69f + (camera >> 24) * (0.55f / 255),
          slot < 3 || ((route >> 16) & 7) != 0,
          fromRight,
          motion == DepthMotion::Sweep ? !fromRight : (route & 0x1000000u) != 0,
          motion};
}

void drawSharkJaw(Neon& n, Point center, const DepthCamera& camera, float phase) {
  constexpr Ink tooth({252, 247, 225});
  // Place the jaw on the underside of the head, leaving a clear snout in front.
  constexpr DepthVertex upper[] = {{8.5f, 1.1f, 7.3f}, {12.8f, 1.0f, 6.9f}, {16.2f, 1.15f, 5.3f}, {19.9f, 1.5f, 0}};
  constexpr DepthVertex lower[] = {{8.7f, 2.1f, 7}, {12.5f, 4.4f, 5.7f}, {15.7f, 4.9f, 4.2f}, {18.6f, 4.1f, 0}};
  const float open = 0.92f + 0.08f * sinf(phase * 5);
  const int nearSide = camera.cosine < 0 ? -1 : 1;
  // Paint the far half first as the head turns toward the viewer.
  for (int side : {-nearSide, nearSide}) {
    if (side * camera.cosine + 0.72f * camera.sine <= 0) continue;
    Point top[4], bottom[4], mouth[8];
    for (int i = 0; i < 4; ++i) {
      top[i] = camera.project({upper[i].x, upper[i].y, side * upper[i].z}).point;
      bottom[i] = camera.project({lower[i].x, upper[i].y + open * (lower[i].y - upper[i].y), side * lower[i].z}).point;
      mouth[i] = top[i];
      mouth[7 - i] = bottom[i];
    }
    n.fill(center, mouth, kDarkEye);
    for (int i = 0; i < 3; ++i) {
      const Point middle = interpolate(top[i], top[i + 1], 0.50f);
      const Point gap = interpolate(bottom[i], bottom[i + 1], 0.50f);
      const Point fang[] = {interpolate(top[i], top[i + 1], 0.12f), interpolate(top[i], top[i + 1], 0.83f),
                            interpolate(middle, gap, 0.65f)};
      n.fill(center, fang, tooth);
    }
    const Point lowerTip = interpolate(interpolate(bottom[1], bottom[2], 0.55f), interpolate(top[1], top[2], 0.55f), 0.40f);
    const Point lowerFang[] = {interpolate(bottom[1], bottom[2], 0.27f), interpolate(bottom[1], bottom[2], 0.77f), lowerTip};
    n.fill(center, lowerFang, tooth);
  }
}

void drawApproachingShark(Neon& neon, const DepthPass& pass) {
  const float phase = pass.phase;
  const bool sweep = pass.motion == DepthMotion::Sweep;
  const bool dive = pass.motion == DepthMotion::Dive;
  const float emerge = ease(phase, 0, 2.65f);
  const float reachAt = dive ? 5.15f : 4.7f;
  const float leaveAt = sweep ? 3.8f : (dive ? 5.2f : 6.0f);
  const float approach = ease(phase, 2.0f, reachAt);
  const float depart = ease(phase, leaveAt, 8.5f);
  const float yawIn = pass.fromRight ? kPi : 0;
  const float yawOut = pass.exitsRight ? 0 : kPi;
  const float yawNear = sweep ? (yawIn + pass.yaw) * 0.5f : pass.yaw;
  const float glance = sweep || dive ? 0 : 0.17f * sinf((phase - 4.7f) * 4) * gesture(phase, 4.5f, 4.9f, 5.8f, 6.3f);
  const float yaw = yawIn + (yawNear - yawIn) * ease(phase, 1.7f, reachAt) +
                    (yawOut - yawNear) * ease(phase, leaveAt, 7.45f) + glance;
  const Point entry = pass.fromRight ? interpolate({318, 200}, {190, 154}, emerge)
                                     : interpolate({-38, 228}, {91, 185}, emerge);
  const Point exit{pass.exitsRight ? 354.0f : -74.0f, dive ? 168.0f : 68.0f};
  const Point path = interpolate(interpolate(entry, {pass.focusX, pass.focusY}, approach), exit, depart);
  const float dip = dive ? 28 * gesture(phase, 2.9f, 4.05f, 4.2f, 5.15f) : 0;
  const Point center{neon.view().spreadX(path.x), path.y + dip + 2 * sinf(phase * 2.8f)};
  const float closest = sweep ? 1.17f : pass.scale;
  const float scale = 0.64f + (closest - 0.64f) * approach - (closest - 0.87f) * depart;
  const float tilt = (pass.exitsRight ? 1 : -1) *
                     (dive ? 0.27f * gesture(phase, 2.9f, 3.4f, 4.2f, 5.15f) : -0.12f * depart);
  const DepthCamera camera{scale, sinf(yaw), cosf(yaw), sinf(tilt), cosf(tilt)};

  constexpr Ink back({69, 101, 143}), flank({96, 151, 184}), belly({182, 219, 224}), throat({214, 237, 231});
  constexpr Ink bands[] = {back, flank, belly, throat, throat, belly, flank, back};
  constexpr Ink fin({62, 111, 147}), finLight({107, 164, 194}), gills({49, 85, 119});
  struct Face {
    Point polygon[4];
    float depth;
    const Ink* ink;
  };
  Face faces[36];
  int count = 0;
  const auto addFace = [&](ProjectedVertex a, ProjectedVertex b, ProjectedVertex c, ProjectedVertex d, const Ink& ink) {
    faces[count++] = {{a.point, b.point, c.point, d.point}, 0.25f * (a.depth + b.depth + c.depth + d.depth), &ink};
  };

  constexpr DepthVertex sections[] = {{23, 0, 0}, {14, 7, 7.3f}, {2, 8.5f, 8.2f}, {-13, 4, 4}, {-23, 1.5f, 1.5f}};
  constexpr Point ring[] = {{-1, 0}, {-0.71f, 0.71f}, {0, 1}, {0.71f, 0.71f},
                            {1, 0}, {0.71f, -0.71f}, {0, -1}, {-0.71f, -0.71f}};
  ProjectedVertex body[5][8];
  for (int i = 0; i < 5; ++i) {
    for (int j = 0; j < 8; ++j) {
      const auto section = sections[i];
      body[i][j] = camera.project({section.x, section.y * ring[j].x, section.z * ring[j].y});
    }
  }
  for (int i = 0; i < 4; ++i) {
    for (int j = 0; j < 8; ++j) {
      const int next = (j + 1) % 8;
      addFace(body[i][j], body[i + 1][j], body[i + 1][next], body[i][next], bands[j]);
    }
  }

  const float wag = 5 * sinf(phase * 11);
  addFace(camera.project({-22, 0, 0}), camera.project({-35, -15, wag}), camera.project({-29, -1, wag * 0.75f}),
          camera.project({-33, 11, wag}), fin);
  addFace(camera.project({8, -6, 0}), camera.project({-6, -21, 0}), camera.project({-7, -11, 0}),
          camera.project({-12, -5, 0}), finLight);
  for (int side : {-1, 1}) {
    const auto finTip = camera.project({-15, 7 + sinf(phase * 8), side * 17.0f});
    addFace(camera.project({7, 3, side * 6.0f}), finTip, finTip, camera.project({-4, 5, side * 5.0f}), fin);
  }

  std::sort(faces, faces + count, [](const Face& a, const Face& b) { return a.depth < b.depth; });
  for (int i = 0; i < count; ++i) {
    neon.fill(center, faces[i].polygon, *faces[i].ink);
  }

  drawSharkJaw(neon, center, camera, phase);
  const int eyeRadius = max(1, lroundf(camera.scale * 1.6f));
  for (int side : {-1, 1}) {
    if (side * camera.cosine + 0.58f * camera.sine <= 0) continue;
    const Point eye = center + camera.project({15, -2, side * 5.2f}).point;
    neon.oval(eye, eyeRadius, eyeRadius, kDarkEye);
    neon.dot(eye + Point{0, -0.15f * eyeRadius}, kWhite);
    neon.line(center + camera.project({12.4f, -4.5f, side * 5.6f}).point,
              center + camera.project({17.5f, -2.7f, side * 4.4f}).point, kDarkEye);
    if (side * camera.cosine > 0.35f) {
      for (int slit = 0; slit < 3; ++slit) {
        const float x = 4.0f - slit * 2.5f;
        neon.line(center + camera.project({x, -1, side * 8.0f}).point,
                  center + camera.project({x - 1, 3, side * 7.5f}).point, gills);
      }
    }
  }
}
// Sample a short seeded route directly from animation time. A skipped frame cannot
// change the next destination or leave a foot between two locomotion states.
// Ease into and out of a route, keeping a constant speed between stride cycles.
float travelPhase(float t) {
  constexpr float ramp = 0.10f;
  t = constrain(t, 0, 1);
  if (t < ramp) return t * t / (2 * ramp * (1 - ramp));
  if (t > 1 - ramp) return 1 - (1 - t) * (1 - t) / (2 * ramp * (1 - ramp));
  return (t - ramp * 0.5f) / (1 - ramp);
}

float softArc(float t) {
  const float h = sinf(kPi * constrain(t, 0, 1));
  return h * h;
}

Chase walkRoute(Point from, Point to, float phase, int cycles, float height, unsigned seed) {
  Chase pose;
  const float travel = travelPhase(phase);
  const float strides = travel * cycles;
  const int cycle = min(cycles - 1, int(strides));
  const float u = strides - cycle;
  const bool hop = routeHash(seed + cycle) % 100 < 38;
  const float stepEnd = hop ? 0.54f : 1.0f;
  constexpr float takeoff = 0.60f, landing = 0.94f;
  const float flight = hop ? constrain((u - takeoff) / (landing - takeoff), 0, 1) : 0;
  pose.airborne = height * softArc(flight);
  const int leading = to.x > from.x ? 1 : 0;
  float stepSwing[2];
  for (int i = 0; i < 2; ++i) {
    const float start = i == leading ? 0 : stepEnd / 2;
    const float step = constrain((u - start) / (stepEnd / 2), 0, 1);
    stepSwing[i] = softArc(step);
    const float advance = stepEnd * ease(step, 0, 1) + (1 - stepEnd) * ease(flight, 0, 1);
    pose.feet[i] = interpolate(from, to, (cycle + advance) / cycles);
    pose.feet[i].y -= 3.8f * stepSwing[i] + pose.airborne;
  }
  // Hips travel through the change of support, independently of the planted foot.
  pose.body = interpolate(from, to, travel);
  pose.depth = pose.body.y;
  const float crouch = softArc((u - 0.49f) / 0.13f) + softArc((u - 0.91f) / 0.09f);
  pose.body.y += (hop ? 1.5f * crouch : 0) - 1.15f * (stepSwing[0] + stepSwing[1]) - pose.airborne;
  pose.armSway = stepSwing[0] - stepSwing[1] - 0.8f * softArc(flight);
  return pose;
}

Point waypoint(unsigned seed, int index, int count, bool patrick) {
  if (index == 0 || index == count) return {};
  const unsigned bits = routeHash(seed + index);
  return {float(int(bits % 48) - (patrick ? 36 : 9)), float(int((bits >> 12) % 9) - 4)};
}

Chase roam(float t, float duration, unsigned seed, bool patrick) {
  Chase pose;
  if (duration <= 0 || t <= 0 || t >= duration) return pose;
  const int count = max(2, int(duration / (patrick ? 2.45f : 2.05f)));
  const float position = t * count / duration;
  const int leg = min(count - 1, int(position));
  const Point from = waypoint(seed, leg, count, patrick), to = waypoint(seed, leg + 1, count, patrick);
  const unsigned bits = routeHash(seed + leg + 0x63d83595u);
  const float phase = position - leg;
  const float dx = to.x - from.x;
  const int cycles = fabsf(dx) > 31 ? 2 : 1;
  pose = walkRoute(from, to, phase, cycles, (patrick ? 4.2f : 5.4f) + 0.45f * (bits % 5), bits);
  const float previousHeading = leg ? constrain((from.x - waypoint(seed, leg - 1, count, patrick).x) / 9, -1, 1) : 0;
  pose.turn = previousHeading + (constrain(dx / 9, -1, 1) - previousHeading) * ease(phase, 0, 0.22f);
  if (leg == count - 1) pose.turn *= 1 - ease(phase, 0.78f, 1);
  return pose;
}

Chase actorMotion(float t, float start, float distance, bool miss, unsigned seed, bool patrick) {
  const float finish = start + (miss ? 5.0f : 6.35f);
  if (t < start) return roam(t, start, seed, patrick);
  if (t < finish) return chase(t - start, distance, miss);
  return roam(t - finish, 34 - finish, seed ^ 0x97b3u, patrick);
}

struct Encounter {
  float notice, reach, follow, nod;
  Point bubble;
  float radius;
  Point patrickGaze, spongeGaze;
  Chase patrick, sponge;
  Point swimming;
  float jet, wake;
  float patrickAlarm, spongeAlarm;
};

Point gazeAt(Point eyes, Point target) {
  const float dx = target.x - eyes.x, dy = target.y - eyes.y;
  const float scale = 1 / sqrtf(dx * dx + dy * dy + 81);
  return {2 * dx * scale, 2.3f * dy * scale};
}

// Run with alternating planted feet; slow down to check on the companion.
Chase runLeg(float t, float duration, float distance, unsigned seed) {
  const int cycles = max(2, int(ceilf(fabsf(distance) / 32)));
  Chase p = walkRoute({}, {distance, 0}, t / duration, cycles, 6.5f, seed);
  p.turn = (distance > 0 ? 1 : -1) * gesture(t, 0, 0.25f, duration - 0.35f, duration);
  return p;
}

Chase followRoute(float t, float distance, bool leader, unsigned seed) {
  const float delay = leader ? 0.45f : 1.45f;
  const float outward = leader ? 3.6f : 4.3f;
  const float back = leader ? 6.6f : 7.1f;
  if (t < back) return runLeg(t - delay, outward, distance, seed);
  Chase p = runLeg(t - back, 4.2f, -distance, seed ^ 0x3975u);
  p.body.x += distance;
  for (auto& foot : p.feet) foot.x += distance;
  return p;
}

Encounter longPursuit(float time, float t, bool right) {
  Encounter e{};
  const unsigned seed = routeHash(static_cast<unsigned>(time / 80));
  e.patrick = followRoute(t, right ? 98 : -55, !right, seed);
  e.sponge = followRoute(t, right ? 78 : -85, right, seed ^ 0x75a3u);
  const Point p = e.patrick.body + Point{91, 174}, s = e.sponge.body + Point{154, 171};
  const Point free{164 + 37 * sinf(time * 0.32f), 142 + 13 * sinf(time * 0.85f)};
  const float depart = ease(t, 0, 0.75f);
  const float run = ease(t, 0.6f, 4.55f);
  const float coast = ease(t, 4.55f, 7.2f);
  const float x = right ? 167 + 80 * run + 13 * coast : 83 - 48 * run - 12 * coast;
  e.swimming = interpolate(free, {x, 141 + 6 * sinf(3 * t)}, depart * (1 - ease(t, 7.25f, 11.6f)));
  const float glance = gesture(t, 3.7f, 4.2f, 5.1f, 5.65f);
  e.patrickGaze = interpolate(gazeAt(p, e.swimming), gazeAt(p, s), right ? glance * 0.55f : glance);
  e.spongeGaze = interpolate(gazeAt(s, e.swimming), gazeAt(s, p), right ? glance : glance * 0.55f);
  (right ? e.sponge : e.patrick).turn += (right ? -1.0f : 1.0f) * glance;
  return e;
}

Encounter encounter(const Viewport& view, float time) {
  const unsigned sequence = static_cast<unsigned>(time / 80);
  const float phase = fmodf(time, 80);
  if (phase < 12) return longPursuit(time, phase, (sequence % 2) == 0);
  const float t = fmodf(phase - 12, 34);
  const float watchP = gesture(t, 1.1f, 1.8f, 4.7f, 5.3f);
  const float watchS = gesture(t, 0.4f, 0.9f, 4.0f, 4.6f);
  const float glanceP = gesture(t, 4.9f, 5.4f, 6.9f, 7.4f);
  const float glanceS = gesture(t, 4.2f, 4.7f, 7.3f, 7.9f);
  const unsigned round = sequence * 2 + static_cast<unsigned>((phase - 12) / 34);
  // Mix per-round choices without tying them to the frame rate.
  const unsigned choice = (round + 1u) * 2654435761u ^ ((round + 3u) * 2246822519u >> 11);
  const bool patrickFirst = ((choice >> 13) & 1u) != 0;
  const bool miss = round == 0 || ((choice >> 22) % 3u) == 0;
  const float start = 8.0f + 0.25f * ((choice >> 8) & 3u);
  const float local = t - start;
  const float next = miss ? 2.9f : 6.6f;
  const float pd = patrickFirst ? 18 : 14, sd = patrickFirst ? -9 : 16;
  const Chase patrick = actorMotion(t, start + (patrickFirst ? 0 : next), pd, patrickFirst && miss, choice ^ 0xbeefu, true);
  const Chase sponge = actorMotion(t, start + (patrickFirst ? next : 0), sd, !patrickFirst && miss, choice ^ 0x7215u, false);
  const Point pContact{130 + pd, 158}, sContact{196 + sd, 168};
  const Point first = patrickFirst ? pContact : sContact, second = patrickFirst ? sContact : pContact;
  const Point free{164 + 37 * sinf(time * 0.32f), 142 + 13 * sinf(time * 0.85f)};
  Point swimming = interpolate(free, first + Point{-16, -5}, ease(local, -1.3f, 0.38f));
  swimming = interpolate(swimming, first, ease(local, 0.38f, 2.1f));
  const float direction = patrickFirst ? 1.0f : -1.0f;
  const float jet = miss ? gesture(local, 1.76f, 1.91f, 2.06f, 2.45f) : 0;
  if (miss) {
    swimming = interpolate(swimming, first + Point{direction * 24, -8}, ease(local, 1.92f, 2.15f));
    swimming.y -= 5 * ease(local, 2.15f, 2.65f);
  } else {
    swimming = interpolate(swimming, first + Point{direction * 15, -21}, ease(local, 4.35f, 5.18f));
  }
  swimming = interpolate(swimming, second + Point{-15, -6}, ease(local, next - 0.72f, next + 0.38f));
  swimming = interpolate(swimming, second, ease(local, next + 0.38f, next + 2.1f));
  swimming = interpolate(swimming, second + Point{-direction * 14, -22}, ease(local, next + 4.35f, next + 5.18f));
  swimming = interpolate(swimming, free, ease(local, next + 5.18f, next + 6.4f));
  const float witness = miss ? gesture(local, 2.18f, 2.5f, 2.83f, 3.16f) : 0;
  const float b = t - 23;
  const float drift = ease(b, 2.2f, 8.7f);
  const float notice = gesture(b, 0.65f, 1.15f, 6.5f, 7.1f);
  const float reach = gesture(b, 1.3f, 2.2f, 2.7f, 3.55f);
  const float follow = gesture(b, 2.3f, 4.5f, 6.3f, 7.3f);
  const Point fish = anglerfishPose(view, time, sampleSwim(time, kAnglerfishRhythm).distance).center;
  const Point pEyes = patrick.body + Point{91, -11 + 185};
  const Point sEyes = sponge.body + Point{154, -13 + 184};
  const Point anchor = actorMotion(fminf(t, 25.2f), start + (patrickFirst ? next : 0), sd, !patrickFirst && miss, choice ^ 0x7215u, false).body;
  const Point bubble{134 + anchor.x * (1 - drift) - 30 * drift + 8 * sinf(drift * 2 * kPi),
                     178 + anchor.y * (1 - drift) - (210 - view.top) * drift};
  Point pLook = interpolate({patrick.turn, 0}, gazeAt(pEyes, fish), watchP);
  Point sLook = interpolate({sponge.turn, 0}, gazeAt(sEyes, fish), watchS);
  pLook = interpolate(pLook, gazeAt(pEyes, sEyes), glanceP);
  sLook = interpolate(sLook, gazeAt(sEyes, pEyes), glanceS);
  pLook = interpolate(pLook, gazeAt(pEyes, first), patrickFirst ? 0 : witness);
  sLook = interpolate(sLook, gazeAt(sEyes, first), patrickFirst ? witness : 0);
  pLook = interpolate(pLook, gazeAt(pEyes, swimming), patrick.attention);
  sLook = interpolate(sLook, gazeAt(sEyes, swimming), sponge.attention);
  return {notice,
          reach,
          follow,
          gesture(t, 6.1f, 6.45f, 6.55f, 7.0f),
          bubble,
          ease(b, 1.7f, 2.55f) * (4.5f + drift),
          interpolate(pLook, gazeAt(pEyes, bubble), notice),
          interpolate(sLook, gazeAt(sEyes, bubble), notice),
          patrick,
          sponge,
          swimming,
          jet,
          direction * jet * 7,
          0,
          0};
}

constexpr float hookDuration = 10.5f;

Point patrickCenter(const Encounter& s, float time) {
  return s.patrick.body + Point{89 + 2 * s.notice, 185 + sinf(time * 1.6f) - 1.5f * s.follow};
}

void stageActor(Chase& p, Point offset, float weight, float alarm, float phase) {
  p.body = interpolate(p.body, offset, weight);
  for (int i = 0; i < 2; ++i) {
    const float side = i ? 1.0f : -1.0f;
    const float kick = sinf(phase + side * 1.4f);
    p.feet[i] = interpolate(p.feet[i], offset + Point{side * alarm * (3 + 5 * kick), alarm * (3 * kick - 2)}, weight);
  }
  p.swing *= 1 - weight;
  p.turn *= 1 - weight;
  p.held *= 1 - weight;
  p.bounce *= 1 - weight;
  p.armSway = p.armSway * (1 - weight) + alarm * 2 * sinf(phase);
}

// The line and the characters share the mouth position until the hook releases.
Point hookSequence(Encounter& s, const Viewport& view, float now, float start) {
  const float t = now - start;
  const auto anchor = encounter(view, start);
  const float weight = gesture(t, 0, 0.65f, 9.65f, hookDuration);
  const float hoist = ease(t, 2.65f, 3.85f);
  const float landing = ease(t, 4.5f, 9.15f);
  const float lift = hoist * (1 - landing);
  const float lean = gesture(t, 1.25f, 2.5f, 4.5f, 8.6f);
  const float phase = t * 11;
  s.patrickAlarm = gesture(t, 2.6f, 2.88f, 8.8f, 9.6f);
  s.spongeAlarm = gesture(t, 2.78f, 3.03f, 8.5f, 9.6f);
  const float flutter = lift * sinf(3 * t);
  const Point p{anchor.patrick.body.x + 10 * lean + 3 * flutter, (view.top - 147) * lift};
  const Point b{anchor.sponge.body.x + 3 * s.spongeAlarm, -12 * rebound(t, 2.76f, 0.62f) - 5 * rebound(t, 3.5f, 0.48f)};
  stageActor(s.patrick, p, weight, s.patrickAlarm, phase);
  stageActor(s.sponge, b, weight, s.spongeAlarm, phase + 1.4f);
  s.notice *= 1 - weight;
  s.follow *= 1 - weight;
  s.nod *= 1 - weight;
  s.reach *= 1 - weight;
  s.radius *= 1 - weight;
  const Point mouth = patrickCenter(s, now) + Point{3, -3};
  const Point bite{anchor.patrick.body.x + 102, 182};
  Point tip = interpolate({bite.x, float(view.top - 22)}, bite, ease(t, 0, 1.55f));
  tip = interpolate(tip, mouth, ease(t, 2.25f, 2.6f));
  tip = interpolate(tip, {bite.x + 5, float(view.top - 24)}, ease(t, 4.4f, 5.12f));
  s.patrickGaze = interpolate(s.patrickGaze, gazeAt(mouth + Point{0, -9}, tip), weight);
  s.spongeGaze = interpolate(s.spongeGaze, gazeAt(b + Point{154, 171}, mouth), weight);
  return tip;
}

void drawHook(Neon& n, Point tip, bool foreground) {
  if (tip.y < n.view().top - 8) return;
  constexpr Ink steel({143, 190, 203});
  if (!foreground) {
    const Point eye = tip + Point{9, -12};
    constexpr Point shank[] = {{8, -11}, {11, -11}, {11, 2}, {8, 2}};
    n.line({eye.x, float(n.view().top)}, eye + Point{0, -2}, kCurrent);
    n.fill(tip, shank, steel);
    n.line(tip + Point{9, -10}, tip + Point{9, 1}, kWhite);
    n.ring(eye, 2, 2, kWhite, 10);
  } else {
    constexpr Point bend[] = {{0, 0}, {4, 2}, {2, 2}, {3, 4}, {5, 4}, {7, 3}, {8, 1}, {8, 0},
                              {11, 0}, {11, 2}, {9, 5}, {6, 7}, {3, 7}, {0, 5}, {-1, 2}};
    constexpr Point shine[] = {{0, 0}, {0, 3}, {2, 5}, {5, 6}, {8, 4}, {9, 1}};
    n.fill(tip, bend, steel);
    n.path(tip, shine, kWhite);
  }
}

// The handle, rim and tapered mesh rotate together around the gripping hand.
Point drawNet(Neon& n, Point hand, const Chase& pose) {
  const float carry = 0.68f + 1.32f * fminf(0, pose.turn);
  const float angle = carry + 0.43f * pose.swing + 0.12f * pose.armSway;
  const Point up{sinf(angle), -cosf(angle)}, across{cosf(angle), sinf(angle)};
  const auto at = [&](float h, float w) {
    return hand + Point{h * up.x + w * across.x, h * up.y + w * across.y};
  };
  n.line(at(-3, 0), at(24, 0), kOrange);
  n.curve(20, kIce, [&](float t) {
    return at(24 + 3 * sinf(2 * kPi * t), 8 + 8 * cosf(2 * kPi * t));
  });
  const float depth = 12 + 3 * pose.held - pose.bounce * 0.6f;
  const float drag = 2 - 2.5f * pose.swing - 1.5f * pose.armSway;
  const auto mesh = [&](float t, float strand) {
    const float a = t * (kPi / 2);
    return at(24 - depth * sinf(a) * (1 - 0.18f * strand * strand), 8 + strand * 8 * (0.60f + 0.40f * cosf(a)) + drag * t * t);
  };
  for (int strand : {-1, 0, 1})
    n.curve(8, kCurrent, [&](float t) {
      return mesh(t, strand);
    });
  n.curve(12, kTeal, [&](float t) {
    return mesh(1, 2 * t - 1);
  });
  for (float t : {0.4f, 0.7f})
    n.curve(6, kTeal, [&](float u) {
      return mesh(t, 2 * u - 1);
    });
  return mesh(0.36f, 0);
}

Point drawPatrick(Neon& n, float time, const Encounter& scene) {
  const float breathe = sinf(time * 1.6f);
  const Point c = patrickCenter(scene, time);
  const float flail = scene.patrickAlarm * (2 + 8 * sinf(11 * time));
  const float wave = 6 - 10 * scene.follow + breathe - 9 * scene.patrick.swing + 3 * scene.patrick.armSway;
  for (int side : {-1, 1}) {
    Point foot = scene.patrick.feet[(side + 1) / 2] + Point{89 + side * 10.0f, 203};
    n.oval(foot, 5, 7, kRose);
    n.arc(foot, 5, 7, 0, kPi, kPink);
  }
  const Point net = drawNet(n, c + Point{26, -11 + wave}, scene.patrick);
  // A leaning crown, two rounded arm tips, and a single uninterrupted belly.
  const Cubic body[] = {{{-14, -4}, {-18, -3}, {-23, -7 - flail * 0.5f}},
                        {{-30, -14 - flail}, {-29, -7 - flail}, {-25, -1}},
                        {{-23, 3}, {-19, 5}, {-16, 6}},
                        {{-19, 16}, {-11, 20}, {0, 19}},
                        {{13, 19}, {20, 14}, {17, 4}},
                        {{22, 2}, {28, -6 + wave}, {27, -11 + wave}},
                        {{26, -14 + wave}, {21, -7}, {15, -6}},
                        {{11, -7}, {9, -16}, {7, -21}},
                        {{5, -28}, {8, -34}, {5, -33}},
                        {{-3, -32}, {-10, -23}, {-12, -13}},
                        {{-13, -10}, {-13, -8}, {-14, -6}}};
  silhouette(n, c, {-14, -6}, body, kPeach, kPink);
  const Cubic trunks[] = {{{-7, 12}, {9, 13}, {17, 7}},
                          {{18, 11}, {16, 16}, {14, 19}},
                          {{10, 21}, {5, 20}, {1, 18}},
                          {{-4, 22}, {-11, 22}, {-15, 18}},
                          {{-17, 15}, {-18, 10}, {-17, 7}}};
  silhouette(n, c, {-17, 7}, trunks, kTeal, kGreen);
  for (int side : {-1, 1}) {
    Point flower = c + Point{side * 10.0f, 15};
    n.oval(flower, 4, 1, kPurple);
    n.oval(flower, 1, 3, kPurple);
    n.dot(flower, kWhite);
    Point eye = c + Point{side * 4.6f + 2 + 1.5f * scene.patrick.turn, -11};
    if (fmodf(time + 1, 3.9f) < 0.17f) {
      n.arc(eye, 4, 2, kPi, 2 * kPi, kFaceLine, 8);
    } else {
      n.oval(eye, 4, 6, kWhite);
      Point pupil = eye + scene.patrickGaze;
      n.oval(pupil, 2, 3, kMidnight);
      n.dot(pupil + Point{0, -1}, kWhite);
    }
    n.line(eye + Point{-2, -9}, eye + Point{1, -10}, kPlum);
  }
  if (scene.patrickAlarm > 0.25f)
    n.oval(c + Point{3, -3}, 3, 4, kMidnight);
  else
    n.arc(c + Point{3 + scene.patrick.turn, -3}, 6, 3 + scene.notice, 0.05f * kPi, 0.91f * kPi, kPlum, 12);
  n.arc(c + Point{3, 7}, 2, 1, 0, kPi, kRose, 5);
  return net;
}

Point drawSpongeBob(Neon& n, float time, const Encounter& scene) {
  const float breathe = sinf(time * 1.85f + 0.8f);
  Point net{};
  Point c = scene.sponge.body + Point{157 - 2 * scene.reach, 184 + breathe + 2 * scene.nod};
  for (int side : {-1, 1}) {
    float x = side * 9.0f;
    Point shoe = scene.sponge.feet[(side + 1) / 2] + Point{157 + x, 209};
    n.line(c + Point{x, 13}, shoe, kGold);
    n.oval(shoe + Point{0, -3}, 2, 3, kWhite);
    n.line(shoe + Point{-1, -4}, shoe + Point{1, -4}, kIris);
    n.oval(shoe + Point{side * 2.0f, 1}, 5, 3, kMidnight);
    n.line(shoe + Point{-3, 3}, shoe + Point{4, 3}, kIce);
    const float lift = (side < 0 ? scene.reach : scene.sponge.swing) + scene.spongeAlarm * (1 + 0.55f * sinf(11 * time + side * 1.4f));
    const Point elbow = c + Point{side * (21.0f + 2 * lift), 8 - 5 * lift};
    const Point hand = c + Point{side * (21.0f + 3 * lift), 11 - 16 * lift + breathe + side * 2.5f * scene.sponge.armSway};
    if (side > 0) net = drawNet(n, hand, scene.sponge);
    n.line(c + Point{side * 17.0f, 1}, elbow, kGold);
    n.line(elbow, hand, kGold);
    n.oval(hand, 2, 2, kGold);
    n.line(hand, hand + Point{side * 2.0f, -3}, kButter);
    n.oval(c + Point{side * 18.0f, 2}, 3, 3, kWhite);
  }
  // The narrow right face makes the sponge read as a soft block in three-quarter view.
  const Cubic block[] = {{{-23, -20}, {-23, -24}, {-19, -25}}, {{-15, -28}, {-13, -24}, {-9, -26}}, {{-5, -29}, {-2, -25}, {2, -27}},
                         {{7, -30}, {10, -26}, {14, -27}},     {{20, -28}, {23, -24}, {22, -19}},   {{20, -15}, {23, -13}, {21, -9}},
                         {{19, -5}, {22, -3}, {20, 2}},        {{20, 5}, {16, 7}, {12, 6}},         {{4, 5}, {-4, 8}, {-15, 6}},
                         {{-20, 7}, {-22, 4}, {-21, 0}},       {{-19, -5}, {-23, -6}, {-21, -11}},  {{-19, -15}, {-23, -17}, {-21, -20}}};
  silhouette(n, c, {-21, -20}, block, kLemon, kButter);
  const Cubic sideFace[] = {{{16, -22}, {13, -19}, {15, -16}}, {{17, -12}, {13, -10}, {15, -6}}, {{17, -3}, {13, 1}, {14, 5}},
                            {{19, 6}, {21, 3}, {20, 0}},       {{19, -4}, {22, -8}, {21, -11}},  {{20, -15}, {23, -20}, {21, -23}},
                            {{20, -25}, {17, -26}, {15, -25}}};
  silhouette(n, c, {15, -25}, sideFace, kOchre, kGold);
  for (int side : {-1, 1}) {
    Point eye = c + Point{-3 + side * 5.5f + 1.6f * scene.sponge.turn, -13};
    for (int lash : {-1, 0, 1}) n.line(eye + Point{lash * 3.0f, -5}, eye + Point{lash * 4.0f, -8}, kPants);
    if (fmodf(time + 0.8f, 4.7f) < 0.15f) {
      n.arc(eye, 5, 3, kPi, 2 * kPi, kFaceLine, 9);
    } else {
      n.oval(eye, 6, 7, kWhite);
      Point iris = eye + scene.spongeGaze;
      n.oval(iris, 3, 4, kIris);
      n.oval(iris, 2, 3, kMidnight);
      n.dot(iris + Point{-1, -2}, kWhite);
    }
    n.oval(c + Point{-3 + side * 11.0f, -4}, 3, 2, kCoral);
  }
  n.oval(c + Point{-17, -21}, 2, 1, kPore);
  n.oval(c + Point{18, -16}, 1, 2, kPore);
  n.oval(c + Point{17, -3}, 2, 1, kPore);
  n.dot(c + Point{-17, 1}, kPore);
  const Cubic smile[] = {{{-6, -1}, {1, 0}, {8, -5}}, {{4, 4}, {-6, 5}, {-12, -4}}};
  const Point face = c + Point{scene.sponge.turn, 0};
  if (scene.spongeAlarm > 0.25f)
    n.oval(face + Point{-3, -1}, 4, 4, kMidnight);
  else
    silhouette(n, face, {-12, -4}, smile, kMidnight, kPants);
  for (int x : {-5, -1}) n.oval(face + Point{float(x), 0}, 1, 2, kWhite);
  n.arc(face + Point{-5, -8}, 4, 2, 0, 1.1f * kPi, kPants, 8);
  constexpr Point shirt[] = {{-18, 6}, {18, 5}, {17, 10}, {-17, 12}};
  constexpr Point pants[] = {{-17, 12}, {17, 10}, {16, 16}, {-15, 18}};
  constexpr Point tie[] = {{-5, 7}, {-1, 7}, {-2, 10}, {0, 13}, {-3, 16}, {-6, 13}, {-4, 10}};
  n.fill(c, shirt, kWhite);
  n.fill(c, pants, kMidnight);
  n.path(c, pants, kPurple);
  n.fill(c, tie, kHotPink);
  n.line(c + Point{3, 12}, c + Point{12, 11}, kIce);
  return net;
}

void drawGary(Neon& canvas, float time) {
  constexpr Ink shell({230, 110, 153}), shellLight({255, 163, 186}), spiral({132, 55, 126});
  const float crawl = time * 0.42f;
  const Point c{canvas.view().spreadX(45) + 7 * sinf(crawl), 233};
  Neon n = canvas.mirroredAt(c.x, cosf(crawl) < 0);
  n.oval(c, 15, 4, kDeepTeal);
  n.oval(c + Point{0, 1}, 14, 2, kTeal);
  n.oval(c + Point{-4, -8}, 9, 9, spiral);
  n.oval(c + Point{-4, -9}, 8, 8, shell);
  n.arc(c + Point{-4, -9}, 7, 7, kPi, 1.6f * kPi, shellLight, 7);
  constexpr Point coil[] = {{-8, -12}, {-5, -14}, {-1, -12}, {0, -9}, {-2, -6}, {-5, -6}, {-7, -8}, {-6, -10}, {-4, -10}};
  n.path(c, coil, spiral);
  n.oval(c + Point{9, -3}, 5, 4, kTeal);
  for (int side : {-1, 1}) {
    const Point eye{11 + side * 4.0f, -14 + side * sinf(time * 2)};
    n.line(c + Point{9 + side * 2.0f, -3}, c + eye, kGreen);
    n.oval(c + eye, 3, 3, kGreen);
    n.oval(c + eye + Point{1, 0}, 1, 2, kFaceLine);
    n.dot(c + eye + Point{0, -1}, kWhite);
  }
}

void drawMrKrabs(Neon& n, float time) {
  constexpr Ink red({210, 55, 79}), clawLight({255, 115, 110}), shirt({89, 172, 223}), belt({60, 47, 123});
  const Point feet{n.view().spreadX(222) + 4 * sinf(time * 0.85f), 237};
  const float bob = 0.8f * sinf(time * 3.5f);
  const Point c = feet + Point{0, -10 + bob};
  for (int side : {-1, 1}) {
    const Point foot = feet + Point{side * 7.0f, 0};
    n.line(c + Point{side * 5.0f, 4}, foot, red);
    n.oval(foot, 3, 2, clawLight);

    const Point claw = c + Point{side * 15.0f, -7 + 2 * sinf(time * 2.8f + side)};
    n.line(c + Point{side * 7.0f, -2}, claw, red);
    const Point pincer[] = {{-4.0f * side, 2}, {-5.0f * side, -1}, {-3.0f * side, -6}, {0, -7},
                            {2.0f * side, -3}, {5.0f * side, -5}, {6.0f * side, -1}, {3.0f * side, 3},
                            {0, 4}, {-4.0f * side, 2}};
    n.fill(claw, pincer, red);
    n.path(claw, pincer, clawLight);
  }
  n.oval(c + Point{0, 2}, 10, 5, belt);
  n.oval(c + Point{0, -1}, 10, 5, shirt);
  n.oval(c + Point{0, -6}, 8, 6, red);
  n.arc(c + Point{1, -5}, 4, 2, 0, kPi, clawLight, 6);
  for (int side : {-1, 1}) {
    const Point eye = c + Point{side * 3.5f, -16 + side * 0.55f};
    n.line(c + Point{side * 3.0f, -7}, eye, red);
    n.oval(eye, 2, 5, kWhite);
    n.oval(eye + Point{0, 1}, 1, 2, kMidnight);
  }
  n.dot(c + Point{0, 1}, kGold);
}

void drawSquidward(Neon& n, float time) {
  constexpr Ink skin({115, 199, 179}), skinShade({67, 138, 139}), polo({179, 116, 71}), collar({227, 162, 96});
  const float sway = 2 * sinf(time * 1.2f);
  const Point feet{n.view().spreadX(264), 237};
  const Point c = feet + Point{sway, -13};
  for (int i = 0; i < 4; ++i) {
    const float x = (i - 1.5f) * 4.2f;
    const Point toe = feet + Point{x + 1.4f * sinf(time * 2.1f + i), -float(i % 2)};
    const Point ankle = c + Point{x * 0.65f, 8};
    n.line(c + Point{x * 0.48f, 2}, ankle, skinShade);
    n.line(ankle, toe, skin);
    n.oval(toe, 2, 1, skin);
  }
  for (int side : {-1, 1}) {
    const Point hand = c + Point{side * 9.0f, 6 + side * sway};
    n.line(c + Point{side * 4.0f, -2}, hand, skinShade);
    n.oval(hand, 2, 1, skin);
  }
  constexpr Point shirt[] = {{-5, -4}, {5, -4}, {7, 4}, {-7, 4}};
  n.fill(c, shirt, polo);
  n.line(c + Point{-4, -3}, c + Point{4, -3}, collar);
  n.oval(c + Point{0, -13}, 8, 9, skinShade);
  n.oval(c + Point{0, -15}, 8, 8, skin);
  for (int side : {-1, 1}) {
    const Point eye = c + Point{side * 3.0f, -12};
    n.oval(eye, 3, 4, kLemon);
    n.oval(eye + Point{0, 1}, 1, 2, kRose);
    n.line(eye + Point{-2, -2}, eye + Point{2, -2}, skinShade);
  }
  n.arc(c + Point{1, -5}, 3, 2, kPi, 2 * kPi, skinShade, 6);
  n.oval(c + Point{1, -8}, 3, 5, skinShade);
  n.oval(c + Point{1, -9}, 2, 4, skin);
  n.dot(c + Point{-3, -19}, skinShade);
  n.dot(c + Point{2, -20}, skinShade);
}

}  // namespace

aquarium::Events aquarium::scheduledEvents(float seconds) {
  Events e;
  constexpr float first = 18, period = 57;
  if (seconds >= first) e.triggerHook(first + floorf((seconds - first) / period) * period);
  return e;
}

void aquarium::renderFrame(uint16_t* pixels, float time) {
  renderFrame(pixels, time, scheduledEvents(time));
}

void aquarium::renderFrame(uint16_t* pixels, float time, const Events& events, View mode) {
  const Viewport& view = mode == View::Close ? kCloseView : kWideView;
  Neon neon(pixels, view);
  drawWater(neon, time);
  drawSchool(neon, time);
  drawSurfaceSwimmers(neon, time);
  const DepthPass approach = selectDepthPass(time);
  const bool showApproach = approach.active && approach.phase >= 0 && approach.phase < 8.5f;
  if (showApproach && approach.phase < 3.15f) drawApproachingShark(neon, approach);
  drawPufferfish(neon, time);
  drawKelp(neon, time);
  drawAngelfish(neon, time);
  drawClownfish(neon, time);
  drawReefFish(neon, time);
  drawFastFish(neon, time);
  drawAnglerfish(neon, time);
  drawVioletJelly(neon, {view.spreadX(183) + 13 * sinf(time * 0.55f), view.spreadY(104) + 7 * sinf(time * 1.4f)}, time * 3);
  drawJelly(neon, {swimX(view, time, 23, 6), view.spreadY(92) + 12 * sinf(time * 0.72f)}, Jelly::Gold, 8, time * 2);

  auto scene = encounter(view, time);
  Point hook{0, float(view.top - 24)};
  if (events.hookStart >= 0 && time >= events.hookStart && time - events.hookStart < hookDuration) {
    hook = hookSequence(scene, view, time, events.hookStart);
    drawHook(neon, hook, false);
  }
  const Point patrickNet = drawPatrick(neon, time, scene);
  const Point spongeNet = drawSpongeBob(neon, time, scene);
  drawGary(neon, time);
  drawMrKrabs(neon, time);
  drawSquidward(neon, time);
  drawHook(neon, hook, true);
  const float caught = scene.patrick.held + scene.sponge.held;
  const Point swimming = scene.swimming;
  const float bounce = scene.patrick.bounce + scene.sponge.bounce;
  const Point jelly{swimming.x * (1 - caught) + patrickNet.x * scene.patrick.held + spongeNet.x * scene.sponge.held,
                    swimming.y * (1 - caught) + patrickNet.y * scene.patrick.held + spongeNet.y * scene.sponge.held - bounce};
  drawJelly(neon, jelly, Jelly::Spotted, 8 - 4 * caught, time * 3 + 1, scene.jet + 0.13f * bounce, scene.wake);
  if (scene.radius >= 1) {
    neon.bubbleBody(scene.bubble, scene.radius, scene.radius);
    neon.ring(scene.bubble, scene.radius, scene.radius, kCurrent, 16);
    neon.arc(scene.bubble, scene.radius, scene.radius, 1.12f * kPi, 1.48f * kPi, kWhite, 6);
  }
  // By the time the fish switches layers it has cleared the kelp tips.
  if (showApproach && approach.phase >= 3.15f) drawApproachingShark(neon, approach);
}

void aquarium::drawFps(uint16_t* pixels, unsigned fps) {
  // A three-by-five font, doubled to keep the readout legible on small panels.
  constexpr uint16_t glyphs[] = {
      0b111101101101111, 0b010110010010111, 0b111001111100111, 0b111001111001111, 0b101101111001001,
      0b111100111001111, 0b111100111101111, 0b111001010010010, 0b111101111101111, 0b111101111001111,
      0b111100110100100, 0b110101110100100, 0b111100111001111, 0b000000111000000,
  };
  fps = std::min(fps, 999u);
  unsigned label[6];
  int count = 0;
  if (fps == 0) {
    label[count++] = 13;  // -
    label[count++] = 13;
  } else {
    if (fps >= 100) label[count++] = fps / 100;
    if (fps >= 10) label[count++] = fps / 10 % 10;
    label[count++] = fps % 10;
  }
  const int digits = count;
  label[count++] = 10;  // F
  label[count++] = 11;  // P
  label[count++] = 12;  // S

  constexpr int margin = 3, pad = 2, glyphWidth = 6, glyphHeight = 10, advance = 8, gap = 2;
  const int boxWidth = pad * 2 + count * advance + gap;
  const int left = kWidth - margin - boxWidth;
  if (left < 0 || kHeight < margin + pad * 2 + glyphHeight) return;
  for (int y = margin; y < margin + pad * 2 + glyphHeight; ++y) {
    std::fill_n(pixels + y * kWidth + left, boxWidth, uint16_t{0});
  }
  for (int i = 0; i < count; ++i) {
    const int x = left + pad + i * advance + (i >= digits ? gap : 0);
    for (int y = 0; y < glyphHeight; ++y) {
      for (int col = 0; col < glyphWidth; ++col) {
        if (glyphs[label[i]] & (1u << (14 - y / 2 * 3 - col / 2))) {
          pixels[(margin + pad + y) * kWidth + x + col] = 0xffff;
        }
      }
    }
  }
}
