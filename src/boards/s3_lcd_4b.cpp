#include "board.h"

#ifdef BUDDY_BOARD_S3_LCD_4B

#include "esp_log.h"

namespace board {

// The ST7701's commands go through the TCA9554 I/O expander on this board (pins 0 to 2). Phase 3 of
// plans/multi-board-plan.md sends them; until then the image starts, answers and updates, with a dark display.
void start_panel_controller() { ESP_LOGW("board", "the display controller isn't set up on this board yet"); }
void sleep_panel_controller() {}

}  // namespace board

#endif
