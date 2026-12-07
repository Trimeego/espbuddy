// Puts finished canvases on the panel, copying only what changed.
#pragma once
#include "canvas.h"

namespace screen {

// Call after panel::init(), from the task that will draw.
void init();

// Draws the canvas and shows it at a steady 30 frames per second. Returns the time spent drawing, in microseconds.
int show(face::Canvas &canvas);
// Forgets what the frame buffers show, so the next pictures are drawn whole. After the panel starts again.
void reset();

}  // namespace screen
