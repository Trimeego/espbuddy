// A small 2D canvas with the browser canvas's path, clip and transform behavior, so the Character Lab's
// drawing code ports almost line by line. Drawing calls record shapes; render() turns them into pixels one
// row at a time, as runs of solid color with smoothed ends.
#pragma once
#include <cmath>
#include <cstdint>

#include "color.h"

namespace face {

struct Point {
  float x, y;
};

class Canvas {
 public:
  static constexpr int kSize = 480;
  enum class Rule : uint8_t { kNonZero, kEvenOdd };
  enum class Join : uint8_t { kRound, kMiter };

  // Starts a new picture, turned clockwise by quarter turns.
  void begin(Color background, int quarter_turns = 0);

  void save();
  void restore();
  void translate(float x, float y);
  void rotate(float radians);
  void scale(float x, float y);
  void set_alpha(float alpha) { state_.alpha = alpha; }

  void begin_path();
  void move_to(float x, float y);
  void line_to(float x, float y);
  void quad_to(float cx, float cy, float x, float y);
  void cubic_to(float ax, float ay, float bx, float by, float x, float y);
  // Joined to the current point by a line, as in the browser.
  void ellipse(float x, float y, float rx, float ry, float from, float to);
  void close_path();
  void rect(float x, float y, float w, float h);
  void fill_rect(float x, float y, float w, float h, Color color);
  void round_rect(float x, float y, float w, float h, float r);
  // Fills the cells of a square grid of `count` x `count` cells, each `cell` wide, that `dark` marks (one byte a cell,
  // row by row), with crisp edges. For QR codes, which would take far more shapes than fit. `dark` must last until
  // render(). Turns and moves apply; other transforms do not.
  void fill_grid(float x, float y, float cell, int count, const uint8_t *dark, Color color);

  void clip(Rule rule = Rule::kNonZero);
  void fill(Color color);
  // Ends are round.
  void stroke(Color color, float width, Join join = Join::kRound);

  // Draws `rows` rows starting at `y`, for columns `from` up to `to`. `pixels` holds whole rows.
  // Rows must be drawn top to bottom.
  void render(uint16_t *pixels, int y, int rows, int from = 0, int to = kSize);

  // What a picture is made of, to find out later what changed.
  struct Stamp {
    uint32_t hash;
    int16_t top, bottom, left, right;
  };
  int shape_count() const { return shape_count_; }
  Stamp stamp(int shape) const {
    const Shape &s = shapes_[shape];
    return {s.hash, s.outline.top, s.outline.bottom, s.outline.left, s.outline.right};
  }
  uint16_t background() const { return background_; }

  // False if the picture had more shapes than fit; the extra ones are missing.
  bool complete() const { return complete_; }
  // The most of each kind of room this canvas has needed.
  struct Usage {
    int edges, shapes, clips, points, subpaths;
  };
  Usage usage() const { return usage_; }

  static constexpr int kMaxShapes = 128;

 private:
  // The tests report how much of this the faces really use.
  static constexpr int kMaxEdges = 2560, kMaxClips = 16, kMaxPoints = 320, kMaxSubpaths = 8,
                       kMaxRuns = kSize + 2, kMaxSaves = 12;

  struct Matrix {
    float a = 1, b = 0, c = 0, d = 1, e = 0, f = 0;
    Point apply(Point p) const { return {a * p.x + c * p.y + e, b * p.x + d * p.y + f}; }
  };
  struct State {
    Matrix matrix;
    float alpha = 1;
    int16_t clip = -1;
  };
  // 16 bytes, not 20: the bottom, y1, is always below the top of the canvas (above 0), so its sign carries the
  // direction, +1 for an edge going down and -1 going up. Internal memory is short, and there are kMaxEdges of these.
  struct Edge {
    float y0, signed_y1, x0, slope;
    float y1() const { return std::abs(signed_y1); }
    float direction() const { return std::copysign(1.0f, signed_y1); }
  };
  struct Outline {
    uint16_t next, end;  // edges, by starting row; `next` skips the ones already passed
    int16_t top, bottom, left, right;
    Rule rule;
  };
  struct Clip {
    Outline outline;
    uint32_t hash;
    int16_t parent;
  };
  struct Shape {
    Outline outline;
    uint32_t hash;
    int16_t clip;
    uint16_t color;
    uint8_t alpha;
    int8_t grid = -1;
  };
  struct Grid {
    Matrix to_user;  // from the panel to the grid's own coordinates, in cells
    int count;
    const uint8_t *dark;
  };
  static constexpr int kMaxGrids = 2;
  Grid grids_[kMaxGrids];
  int grid_count_ = 0;
  struct Run {
    int16_t from, to;
    uint8_t coverage;
  };

  void add_point(Point device);
  void add_polygon(const Point *points, int count);
  bool finish_outline(int first_edge, Rule rule, Outline &out);
  void add_shape(int first_edge, Color color);
  void stroke_piece(const Point *points, int count, float half, bool ring);
  int outline_runs(Outline &outline, int y, Run *out);
  const Run *clip_runs(int clip, int y, int &count);
  void note_usage();
  uint32_t hash_edges(int first_edge, uint32_t seed) const;
  static int intersect(const Run *a, int a_count, const Run *b, int b_count, Run *out);
  void add_cell(int x, float area, float cover);

  State state_;
  State saved_[kMaxSaves];
  int save_count_ = 0;
  uint16_t background_ = 0;
  bool complete_ = true;
  Usage usage_ = {};

  Point points_[kMaxPoints];  // device coordinates
  struct {
    uint16_t start;
    bool closed;
  } subpaths_[kMaxSubpaths];
  int point_count_ = 0, subpath_count_ = 0;
  Point scratch_[kMaxPoints], ribbon_[kMaxPoints];

  Edge edges_[kMaxEdges];
  int edge_count_ = 0;
  Shape shapes_[kMaxShapes];
  int shape_count_ = 0;
  Clip clips_[kMaxClips];
  int clip_count_ = 0;

  // Work space for one row.
  float area_[kSize + 1], cover_[kSize + 1];
  bool touched_[kSize + 1] = {};
  int16_t cells_[kSize + 1];
  int cell_count_ = 0;
  Run shape_runs_[kMaxRuns], clipped_runs_[2 * kMaxRuns], clip_runs_[2 * kMaxRuns], temp_runs_[2 * kMaxRuns];
  int cached_clip_ = -1, cached_row_ = -1, cached_count_ = 0;
};

uint16_t to_rgb565(Color c);

}  // namespace face
