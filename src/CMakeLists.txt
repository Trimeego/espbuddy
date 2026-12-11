# The board's own file, and BUDDY_BOARD_<ID> for src/board.h, from the board CMakeLists.txt chose.
if(NOT BUDDY_BOARD)
  set(BUDDY_BOARD "s3-4848s040")
endif()
string(REPLACE "-" "_" board_file "${BUDDY_BOARD}")
string(TOUPPER "BUDDY_BOARD_${board_file}" board_define)

idf_component_register(SRCS "auth.cpp" "board.cpp" "boards/${board_file}.cpp" "doze.cpp" "game_watch.cpp" "live_weather.cpp" "main.cpp" "panel.cpp" "saved.cpp" "screen.cpp" "self_update.cpp" "settings.cpp" "sky_watch.cpp" "speaker.cpp" "stage.cpp" "touch.cpp" "updater.cpp" "web_server.cpp" "wifi.cpp"
                       INCLUDE_DIRS "."
                       EMBED_TXTFILES "../test/games/nfl_comeback.json")
target_compile_definitions(${COMPONENT_LIB} PRIVATE ${board_define})
