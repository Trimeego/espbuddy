// A small 2D canvas with the browser canvas's path, clip and transform behavior, so the Character Lab's
// drawing code ports almost line by line. Drawing calls record shapes; render() turns them into pixels one
// row at a time, as runs of solid color with smoothed ends.
#pragma once
#include <cstdint>

namespace face {

struct Point {
  float x, y;
};

struct Color {
  uint8_t r, g, b;
};

class Canvas {
 public:
  static constexpr int kSize = 480;
  enum class Rule : uint8_t { kNonZero, kEvenOdd };
  enum class Join : uint8_t { kRound, kMiter };

  // Starts a new picture.
  void begin(Color background);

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
  void round_rect(float x, float y, float w, float h, float r);

  void clip(Rule rule = Rule::kNonZero);
  void fill(Color color);
  // Ends are round.
  void stroke(Color color, float width, Join join = Join::kRound);

  // Draws `rows` rows starting at `y`. Rows must be drawn top to bottom.
  void render(uint16_t *pixels, int y, int rows);

  // The columns that shapes may touch in these rows. Everything outside them is background.
  struct Columns {
    int from = kSize, to = 0;
  };
  Columns touched_columns(int y, int rows) const;
  uint16_t background() const { return background_; }

  // False if the picture had more shapes than fit; the extra ones are missing.
  bool complete() const { return complete_; }
  int edge_count() const { return edge_count_; }

 private:
  static constexpr int kMaxEdges = 3072, kMaxShapes = 160, kMaxClips = 48, kMaxPoints = 768, kMaxSubpaths = 24,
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
  struct Edge {
    float y0, y1, x0, slope, direction;
  };
  struct Outline {
    uint16_t next, end;  // edges, by starting row; `next` skips the ones already passed
    int16_t top, bottom, left, right;
    Rule rule;
  };
  struct Clip {
    Outline outline;
    int16_t parent;
  };
  struct Shape {
    Outline outline;
    int16_t clip;
    uint16_t color;
    uint8_t alpha;
  };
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
  static int intersect(const Run *a, int a_count, const Run *b, int b_count, Run *out);
  void add_cell(int x, float area, float cover);

  State state_;
  State saved_[kMaxSaves];
  int save_count_ = 0;
  uint16_t background_ = 0;
  bool complete_ = true;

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
