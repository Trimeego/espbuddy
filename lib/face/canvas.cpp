#include "canvas.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace face {
namespace {

constexpr float kPi = 3.14159265f;
constexpr float kTolerance = 0.12f;  // how far, in pixels, a flattened curve may stray

int steps_for(float deviation) { return std::clamp(static_cast<int>(std::ceil(std::sqrt(deviation))), 1, 48); }

float length(Point p) { return std::sqrt(p.x * p.x + p.y * p.y); }

// Mixes in 32 steps, with red, green and blue handled together.
inline uint16_t blend(uint16_t under, uint32_t over_spread, uint32_t amount) {
  const uint32_t u = (under | (static_cast<uint32_t>(under) << 16)) & 0x07E0F81F;
  const uint32_t mixed = (u + (((over_spread - u) * amount) >> 5)) & 0x07E0F81F;
  return static_cast<uint16_t>(mixed | (mixed >> 16));
}

inline void fill_pixels(uint16_t *p, int count, uint16_t color) {
  if (count > 0 && (reinterpret_cast<uintptr_t>(p) & 2)) {
    *p++ = color;
    count--;
  }
  const uint32_t two = color | (static_cast<uint32_t>(color) << 16);
  auto *pairs = reinterpret_cast<uint32_t *>(p);
  for (int i = count >> 1; i > 0; i--) *pairs++ = two;
  if (count & 1) *reinterpret_cast<uint16_t *>(pairs) = color;
}

}  // namespace

uint16_t to_rgb565(Color c) {
  return static_cast<uint16_t>(((c.r & 0xF8) << 8) | ((c.g & 0xFC) << 3) | (c.b >> 3));
}

void Canvas::begin(Color background, int quarter_turns) {
  background_ = to_rgb565(background);
  state_ = State();
  constexpr Matrix kTurns[] = {{1, 0, 0, 1, 0, 0}, {0, 1, -1, 0, kSize, 0}, {-1, 0, 0, -1, kSize, kSize}, {0, -1, 1, 0, 0, kSize}};
  state_.matrix = kTurns[quarter_turns & 3];
  save_count_ = edge_count_ = shape_count_ = clip_count_ = grid_count_ = 0;
  cached_clip_ = cached_row_ = -1;
  complete_ = true;
  begin_path();
}

void Canvas::save() {
  if (save_count_ < kMaxSaves) saved_[save_count_] = state_;
  else complete_ = false;
  save_count_++;
}

void Canvas::restore() {
  save_count_--;
  if (save_count_ >= 0 && save_count_ < kMaxSaves) state_ = saved_[save_count_];
}

void Canvas::translate(float x, float y) {
  Matrix &m = state_.matrix;
  m.e += m.a * x + m.c * y;
  m.f += m.b * x + m.d * y;
}

void Canvas::rotate(float radians) {
  const float s = std::sin(radians), k = std::cos(radians);
  const Matrix m = state_.matrix;
  state_.matrix.a = m.a * k + m.c * s;
  state_.matrix.b = m.b * k + m.d * s;
  state_.matrix.c = m.c * k - m.a * s;
  state_.matrix.d = m.d * k - m.b * s;
}

void Canvas::scale(float x, float y) {
  Matrix &m = state_.matrix;
  m.a *= x;
  m.b *= x;
  m.c *= y;
  m.d *= y;
}

void Canvas::begin_path() { point_count_ = subpath_count_ = 0; }

void Canvas::add_point(Point device) {
  if (point_count_ < kMaxPoints) points_[point_count_++] = device;
  else complete_ = false;
}

void Canvas::move_to(float x, float y) {
  if (subpath_count_ == kMaxSubpaths) {
    complete_ = false;
    return;
  }
  subpaths_[subpath_count_++] = {static_cast<uint16_t>(point_count_), false};
  add_point(state_.matrix.apply({x, y}));
}

void Canvas::line_to(float x, float y) {
  if (subpath_count_ == 0 || subpaths_[subpath_count_ - 1].closed) return move_to(x, y);
  add_point(state_.matrix.apply({x, y}));
}

void Canvas::quad_to(float cx, float cy, float x, float y) {
  if (point_count_ == 0) return;
  const Point a = points_[point_count_ - 1], b = state_.matrix.apply({cx, cy}), c = state_.matrix.apply({x, y});
  const int n = steps_for(length({a.x - 2 * b.x + c.x, a.y - 2 * b.y + c.y}) / (4 * kTolerance));
  for (int i = 1; i <= n; i++) {
    const float t = static_cast<float>(i) / static_cast<float>(n), u = 1 - t;
    add_point({u * u * a.x + 2 * u * t * b.x + t * t * c.x, u * u * a.y + 2 * u * t * b.y + t * t * c.y});
  }
}

void Canvas::cubic_to(float ax, float ay, float bx, float by, float x, float y) {
  if (point_count_ == 0) return;
  const Point p = points_[point_count_ - 1], a = state_.matrix.apply({ax, ay}), b = state_.matrix.apply({bx, by}),
              q = state_.matrix.apply({x, y});
  const float bend = std::max(length({p.x - 2 * a.x + b.x, p.y - 2 * a.y + b.y}),
                              length({a.x - 2 * b.x + q.x, a.y - 2 * b.y + q.y}));
  const int n = steps_for(0.75f * bend / kTolerance);
  for (int i = 1; i <= n; i++) {
    const float t = static_cast<float>(i) / static_cast<float>(n), u = 1 - t;
    const float w0 = u * u * u, w1 = 3 * u * u * t, w2 = 3 * u * t * t, w3 = t * t * t;
    add_point({w0 * p.x + w1 * a.x + w2 * b.x + w3 * q.x, w0 * p.y + w1 * a.y + w2 * b.y + w3 * q.y});
  }
}

void Canvas::ellipse(float x, float y, float rx, float ry, float from, float to) {
  const Matrix &m = state_.matrix;
  const float zoom = std::max(length({m.a, m.b}), length({m.c, m.d}));
  const float radius = std::max(std::max(std::fabs(rx), std::fabs(ry)) * zoom, 0.5f);
  const int n = std::clamp(
      static_cast<int>(std::ceil(std::fabs(to - from) / (2 * std::sqrt(2 * kTolerance / radius)))), 2, 72);
  for (int i = 0; i <= n; i++) {
    const float angle = from + (to - from) * static_cast<float>(i) / static_cast<float>(n);
    line_to(x + rx * std::cos(angle), y + ry * std::sin(angle));
  }
}

void Canvas::close_path() {
  if (subpath_count_ > 0) subpaths_[subpath_count_ - 1].closed = true;
}

void Canvas::rect(float x, float y, float w, float h) {
  move_to(x, y);
  line_to(x + w, y);
  line_to(x + w, y + h);
  line_to(x, y + h);
  close_path();
}

void Canvas::fill_rect(float x, float y, float w, float h, Color color) {
  begin_path();
  rect(x, y, w, h);
  fill(color);
}

void Canvas::round_rect(float x, float y, float w, float h, float r) {
  r = std::max(0.0f, std::min(r, std::min(w, h) / 2));
  begin_path();
  ellipse(x + w - r, y + r, r, r, -kPi / 2, 0);
  ellipse(x + w - r, y + h - r, r, r, 0, kPi / 2);
  ellipse(x + r, y + h - r, r, r, kPi / 2, kPi);
  ellipse(x + r, y + r, r, r, kPi, 1.5f * kPi);
  close_path();
}

void Canvas::fill_grid(float x, float y, float cell, int count, const uint8_t *dark, Color color) {
  if (grid_count_ == kMaxGrids) {
    complete_ = false;
    return;
  }
  const int first = shape_count_;
  fill_rect(x, y, cell * count, cell * count, color);
  if (shape_count_ == first) return;
  // The inverse of the transform, then into cells.
  const Matrix &m = state_.matrix;
  const float det = m.a * m.d - m.b * m.c;
  Matrix inv = {m.d / det, -m.b / det, -m.c / det, m.a / det, 0, 0};
  inv.e = -(inv.a * m.e + inv.c * m.f);
  inv.f = -(inv.b * m.e + inv.d * m.f);
  const float k = 1 / cell;
  grids_[grid_count_] = {{inv.a * k, inv.b * k, inv.c * k, inv.d * k, (inv.e - x) * k, (inv.f - y) * k}, count, dark};
  Shape &shape = shapes_[first];
  shape.grid = static_cast<int8_t>(grid_count_++);
  for (int i = 0; i < count * count; i++) shape.hash = (shape.hash ^ dark[i] ^ (i << 1)) * 0x9E3779B1u;
}

// ---- recording shapes ----

void Canvas::add_polygon(const Point *points, int count) {
  for (int i = 0; i < count; i++) {
    Point a = points[i], b = points[i + 1 == count ? 0 : i + 1];
    if (a.y == b.y || std::max(a.y, b.y) <= 0 || std::min(a.y, b.y) >= kSize) continue;
    if (edge_count_ == kMaxEdges) {
      complete_ = false;
      return;
    }
    const float direction = a.y < b.y ? 1.0f : -1.0f;
    if (a.y > b.y) std::swap(a, b);
    edges_[edge_count_++] = {a.y, b.y * direction, a.x, (b.x - a.x) / (b.y - a.y)};  // b.y > 0, so its sign holds
  }
}

bool Canvas::finish_outline(int first_edge, Rule rule, Outline &out) {
  out = {static_cast<uint16_t>(first_edge), static_cast<uint16_t>(edge_count_), 0, 0, 0, 0, rule};
  if (edge_count_ == first_edge) return false;
  std::sort(edges_ + first_edge, edges_ + edge_count_, [](const Edge &a, const Edge &b) { return a.y0 < b.y0; });
  float bottom = 0, left = kSize, right = 0;
  for (int i = first_edge; i < edge_count_; i++) {
    const Edge &e = edges_[i];
    const float end = e.x0 + e.slope * (e.y1() - e.y0);
    bottom = std::max(bottom, e.y1());
    left = std::min({left, e.x0, end});
    right = std::max({right, e.x0, end});
  }
  out.left = static_cast<int16_t>(std::clamp(std::floor(left), 0.0f, static_cast<float>(kSize)));
  out.right = static_cast<int16_t>(std::clamp(std::ceil(right), 0.0f, static_cast<float>(kSize)));
  out.top = static_cast<int16_t>(std::max(0.0f, std::floor(edges_[first_edge].y0)));
  out.bottom = static_cast<int16_t>(std::min(static_cast<float>(kSize), std::ceil(bottom)));
  return true;
}

void Canvas::note_usage() {
  usage_ = {std::max(usage_.edges, edge_count_), std::max(usage_.shapes, shape_count_), std::max(usage_.clips, clip_count_),
            std::max(usage_.points, point_count_), std::max(usage_.subpaths, subpath_count_)};
}

uint32_t Canvas::hash_edges(int first_edge, uint32_t seed) const {
  uint32_t hash = seed;
  const auto add = [&](float value) {
    uint32_t bits;
    std::memcpy(&bits, &value, sizeof bits);
    hash = (hash ^ bits) * 0x9E3779B1u;
    hash ^= hash >> 15;
  };
  for (int i = first_edge; i < edge_count_; i++) {
    const Edge &e = edges_[i];
    add(e.x0);
    add(e.y0);
    add(e.signed_y1);
    add(e.slope);
  }
  return hash;
}

void Canvas::clip(Rule rule) {
  if (clip_count_ == kMaxClips) {
    complete_ = false;
    return;
  }
  const int first = edge_count_;
  for (int i = 0; i < subpath_count_; i++) {
    const int start = subpaths_[i].start, end = i + 1 < subpath_count_ ? subpaths_[i + 1].start : point_count_;
    add_polygon(points_ + start, end - start);
  }
  Clip &clip = clips_[clip_count_];
  finish_outline(first, rule, clip.outline);  // an empty clip hides everything
  clip.parent = state_.clip;
  clip.hash = hash_edges(first, (clip.parent < 0 ? 1 : clips_[clip.parent].hash) + static_cast<uint32_t>(rule));
  state_.clip = static_cast<int16_t>(clip_count_++);
  note_usage();
}

void Canvas::add_shape(int first_edge, Color color) {
  Outline outline;
  const int alpha = static_cast<int>(std::clamp(state_.alpha, 0.0f, 1.0f) * 255 + 0.5f);
  if (alpha == 0 || !finish_outline(first_edge, Rule::kNonZero, outline)) {
    edge_count_ = first_edge;
    return;
  }
  for (int c = state_.clip; c >= 0; c = clips_[c].parent) {
    const Outline &clip = clips_[c].outline;
    outline.top = std::max(outline.top, clip.top);
    outline.bottom = std::min(outline.bottom, clip.bottom);
    outline.left = std::max(outline.left, clip.left);
    outline.right = std::min(outline.right, clip.right);
  }
  if (outline.top >= outline.bottom || outline.left >= outline.right) {
    edge_count_ = first_edge;
    return;
  }
  if (shape_count_ == kMaxShapes) {
    complete_ = false;
    return;
  }
  const uint16_t pixel = to_rgb565(color);
  const uint32_t seed = (state_.clip < 0 ? 0 : clips_[state_.clip].hash) ^ (pixel << 8 | alpha);
  shapes_[shape_count_++] = {outline, hash_edges(first_edge, seed), state_.clip, pixel, static_cast<uint8_t>(alpha), -1};
  note_usage();
}

void Canvas::fill(Color color) {
  const int first = edge_count_;
  for (int i = 0; i < subpath_count_; i++) {
    const int start = subpaths_[i].start, end = i + 1 < subpath_count_ ? subpaths_[i + 1].start : point_count_;
    add_polygon(points_ + start, end - start);
  }
  add_shape(first, color);
}

// Outlines a smooth line. `points` are in user space, so a squashed transform squashes the line too.
void Canvas::stroke_piece(const Point *points, int count, float half, bool ring) {
  const auto direction = [&](int i) {  // of the segment after point i
    const Point a = points[i], b = points[ring ? (i + 1) % count : i + 1];
    const float l = length({b.x - a.x, b.y - a.y});
    return Point{(b.x - a.x) / l, (b.y - a.y) / l};
  };
  int n = 0;
  const auto emit = [&](Point p) {
    if (n < kMaxPoints) ribbon_[n++] = state_.matrix.apply(p);
    else complete_ = false;
  };
  const auto side = [&](int i, float sign) {
    const Point before = direction(i > 0 ? i - 1 : (ring ? count - 1 : 0));
    const Point after = direction(i < count - 1 || ring ? i : count - 2);
    // Where the two offset lines meet.
    const float k = 1 / std::max(0.2f, 1 + before.x * after.x + before.y * after.y);
    const Point normal = {-(before.y + after.y) * k, (before.x + after.x) * k};
    emit({points[i].x + sign * half * normal.x, points[i].y + sign * half * normal.y});
  };
  const auto cap = [&](Point at, Point d, float sign) {
    constexpr int kSteps = 8;
    for (int i = 1; i < kSteps; i++) {
      const float angle = kPi * static_cast<float>(i) / kSteps;
      const float across = sign * std::cos(angle) * half, along = sign * std::sin(angle) * half;
      emit({at.x - d.y * across + d.x * along, at.y + d.x * across + d.y * along});
    }
  };

  for (int i = 0; i < count; i++) side(i, 1);
  if (ring) {
    add_polygon(ribbon_, n);
    n = 0;
  } else {
    cap(points[count - 1], direction(count - 2), 1);
  }
  for (int i = count - 1; i >= 0; i--) side(i, -1);
  if (!ring) cap(points[0], direction(0), -1);
  add_polygon(ribbon_, n);
}

void Canvas::stroke(Color color, float width, Join join) {
  const Matrix &m = state_.matrix;
  const float determinant = m.a * m.d - m.b * m.c;
  if (determinant == 0) return;
  const int first = edge_count_;
  // Corners sharper than this get a rounded joint rather than a point.
  const float sharpest = join == Join::kMiter ? -0.9f : 0.8f;

  for (int s = 0; s < subpath_count_; s++) {
    const int start = subpaths_[s].start, end = s + 1 < subpath_count_ ? subpaths_[s + 1].start : point_count_;
    int n = 0;
    for (int i = start; i < end; i++) {
      const float x = points_[i].x - m.e, y = points_[i].y - m.f;
      const Point p = {(m.d * x - m.c * y) / determinant, (m.a * y - m.b * x) / determinant};
      if (n == 0 || length({p.x - scratch_[n - 1].x, p.y - scratch_[n - 1].y}) > 0.01f) scratch_[n++] = p;
    }
    const bool loops = n > 2 && length({scratch_[0].x - scratch_[n - 1].x, scratch_[0].y - scratch_[n - 1].y}) < 0.02f;
    bool closed = subpaths_[s].closed || loops;
    if (loops) n--;
    if (n < 2) continue;
    const auto sharp = [&](int i) {
      const Point a = scratch_[(i + n - 1) % n], b = scratch_[i], c = scratch_[(i + 1) % n];
      const Point u = {b.x - a.x, b.y - a.y}, v = {c.x - b.x, c.y - b.y};
      const float dot = u.x * v.x + u.y * v.y, size = length(u) * length(v);
      if (dot < sharpest * size) return true;
      // A bend tighter than half the line's width would fold the inner side over itself.
      const float bend = std::fabs(u.x * v.y - u.y * v.x) / (size + dot);
      return width * bend > std::min(length(u), length(v));
    };
    if (closed) {
      bool smooth = true;
      for (int i = 0; i < n && smooth; i++) smooth = !sharp(i);
      if (smooth) {
        stroke_piece(scratch_, n, width / 2, true);
        continue;
      }
      if (n < kMaxPoints) scratch_[n++] = scratch_[0];
    }
    int piece = 0;
    for (int i = 1; i < n; i++)
      if (i == n - 1 || sharp(i)) {
        stroke_piece(scratch_ + piece, i - piece + 1, width / 2, false);
        piece = i;
      }
  }
  add_shape(first, color);
}

// ---- turning shapes into pixels ----

inline void Canvas::add_cell(int x, float area, float cover) {
  if (touched_[x]) {
    area_[x] += area;
    cover_[x] += cover;
    return;
  }
  touched_[x] = true;
  area_[x] = area;
  cover_[x] = cover;
  int at = cell_count_++;
  for (; at > 0 && cells_[at - 1] > x; at--) cells_[at] = cells_[at - 1];
  cells_[at] = static_cast<int16_t>(x);
}

// How much of each pixel in row `y` the outline covers.
int Canvas::outline_runs(Outline &outline, int y, Run *out) {
  if (y < outline.top || y >= outline.bottom) return 0;
  const float top = static_cast<float>(y), bottom = top + 1;
  while (outline.next < outline.end && edges_[outline.next].y1() <= top) outline.next++;
  cell_count_ = 0;
  for (int i = outline.next; i < outline.end; i++) {
    const Edge &e = edges_[i];
    if (e.y0 >= bottom) break;
    if (e.y1() <= top) continue;
    const float from = std::max(e.y0, top), to = std::min(e.y1(), bottom);
    float left = e.x0 + e.slope * (from - e.y0), right = e.x0 + e.slope * (to - e.y0);
    if (left > right) std::swap(left, right);
    const float cover = (to - from) * e.direction();
    left = std::clamp(left, 0.0f, static_cast<float>(kSize));
    right = std::clamp(right, 0.0f, static_cast<float>(kSize));
    const int first = static_cast<int>(left), last = static_cast<int>(right);
    if (first == last) {
      add_cell(first, cover * (1 - ((left + right) * 0.5f - static_cast<float>(first))), cover);
      continue;
    }
    const float per_pixel = cover / (right - left);
    for (int x = first; x <= last; x++) {
      const float a = std::max(left, static_cast<float>(x)), b = std::min(right, static_cast<float>(x + 1));
      if (b <= a) continue;
      const float part = per_pixel * (b - a);
      add_cell(x, part * (1 - ((a + b) * 0.5f - static_cast<float>(x))), part);
    }
  }

  const auto coverage = [&](float winding) {
    float c = std::fabs(winding);
    if (outline.rule == Rule::kEvenOdd) {
      c -= 2 * std::floor(c * 0.5f);
      if (c > 1) c = 2 - c;
    }
    return static_cast<int>(std::min(c, 1.0f) * 255 + 0.5f);
  };
  int count = 0;
  const auto emit = [&](int from, int to, int c) {
    if (c == 0 || from >= to) return;
    if (count > 0 && out[count - 1].to == from && out[count - 1].coverage == c) out[count - 1].to = static_cast<int16_t>(to);
    else out[count++] = {static_cast<int16_t>(from), static_cast<int16_t>(to), static_cast<uint8_t>(c)};
  };
  float winding = 0;
  for (int i = 0; i < cell_count_; i++) {
    const int x = cells_[i];
    touched_[x] = false;
    if (x == kSize) break;
    emit(x, x + 1, coverage(winding + area_[x]));
    winding += cover_[x];
    const int next = i + 1 < cell_count_ ? cells_[i + 1] : kSize;
    if (next > x + 1 && std::fabs(winding) > 0.002f) emit(x + 1, next, coverage(winding));
  }
  return count;
}

int Canvas::intersect(const Run *a, int a_count, const Run *b, int b_count, Run *out) {
  int count = 0;
  for (int i = 0, j = 0; i < a_count && j < b_count;) {
    const int from = std::max(a[i].from, b[j].from), to = std::min(a[i].to, b[j].to);
    if (from < to) {
      const int c = a[i].coverage == 255   ? b[j].coverage
                    : b[j].coverage == 255 ? a[i].coverage
                                           : (a[i].coverage * b[j].coverage + 127) / 255;
      if (c > 0) out[count++] = {static_cast<int16_t>(from), static_cast<int16_t>(to), static_cast<uint8_t>(c)};
    }
    if (a[i].to < b[j].to) i++;
    else j++;
  }
  return count;
}

const Canvas::Run *Canvas::clip_runs(int clip, int y, int &count) {
  if (clip != cached_clip_ || y != cached_row_) {
    cached_clip_ = clip;
    cached_row_ = y;
    cached_count_ = outline_runs(clips_[clip].outline, y, clip_runs_);
    for (int c = clips_[clip].parent; c >= 0 && cached_count_ > 0; c = clips_[c].parent) {
      const int n = outline_runs(clips_[c].outline, y, shape_runs_);
      const int both = intersect(clip_runs_, cached_count_, shape_runs_, n, temp_runs_);
      std::memcpy(clip_runs_, temp_runs_, sizeof(Run) * both);
      cached_count_ = both;
    }
  }
  count = cached_count_;
  return clip_runs_;
}

void Canvas::render(uint16_t *pixels, int y, int rows, int from, int to) {
  for (const int end = y + rows; y < end; y++, pixels += kSize) {
    fill_pixels(pixels + from, to - from, background_);
    for (int s = 0; s < shape_count_; s++) {
      Shape &shape = shapes_[s];
      if (y < shape.outline.top || y >= shape.outline.bottom || shape.outline.right <= from || shape.outline.left >= to) continue;
      int count;
      const Run *runs = shape_runs_;
      if (shape.clip >= 0) {
        int clip_count;
        const Run *clip = clip_runs(shape.clip, y, clip_count);
        if (clip_count == 0) continue;
        const int n = outline_runs(shape.outline, y, shape_runs_);
        count = intersect(shape_runs_, n, clip, clip_count, clipped_runs_);
        runs = clipped_runs_;
      } else {
        count = outline_runs(shape.outline, y, shape_runs_);
      }
      if (shape.grid >= 0) {
        const Grid &g = grids_[shape.grid];
        for (int i = 0; i < count; i++)
          for (int x = std::max<int>(runs[i].from, from), right = std::min<int>(runs[i].to, to); x < right; x++) {
            const Point at = g.to_user.apply({x + .5f, y + .5f});
            const int cx = static_cast<int>(std::floor(at.x)), cy = static_cast<int>(std::floor(at.y));
            if (cx >= 0 && cy >= 0 && cx < g.count && cy < g.count && g.dark[cy * g.count + cx]) pixels[x] = shape.color;
          }
        continue;
      }
      const uint32_t spread = (shape.color | (static_cast<uint32_t>(shape.color) << 16)) & 0x07E0F81F;
      for (int i = 0; i < count; i++) {
        const int left = std::max<int>(runs[i].from, from), right = std::min<int>(runs[i].to, to);
        if (left >= right) continue;
        const int strength = runs[i].coverage * shape.alpha;
        if (strength == 255 * 255) {
          fill_pixels(pixels + left, right - left, shape.color);
          continue;
        }
        const uint32_t amount = (strength * 32 + 32512) / 65025;
        for (int x = left; x < right; x++) pixels[x] = blend(pixels[x], spread, amount);
      }
    }
  }
}

}  // namespace face
