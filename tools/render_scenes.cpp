// Renders the test scenes on the Mac, as raw RGB565 pictures. Usage: render_scenes <folder> <seconds>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "../test/scenes.h"

int main(int argc, char **argv) {
  if (argc < 3) return 2;
  auto canvas = std::make_unique<face::Canvas>();
  for (const face::Scene &scene : face::kScenes) for (const bool moved : {false, true}) {
    const std::string name = std::string(scene.name) + (moved ? "_moved" : "");
    face::Pose pose = scene.pose;
    if (moved) {  // the same change is made in compare_faces.mjs
      pose.head_rot = 15;
      pose.blink = .5f;
      pose.gaze_x = .6f;
    }
    std::vector<uint16_t> pixels(480 * 480);
    const auto start = std::chrono::steady_clock::now();
    face::draw(*canvas, scene.character, pose, std::strtof(argv[2], nullptr));
    for (int y = 0; y < 480; y += 24) canvas->render(pixels.data() + y * 480, y, 24);
    const std::chrono::duration<double, std::micro> took = std::chrono::steady_clock::now() - start;
    std::printf("%-32s %4d edges, %4.0f us%s\n", name.c_str(), canvas->edge_count(), took.count(),
                canvas->complete() ? "" : "  INCOMPLETE");
    FILE *f = std::fopen((std::string(argv[1]) + "/" + name + ".raw").c_str(), "wb");
    std::fwrite(pixels.data(), 2, pixels.size(), f);
    std::fclose(f);
  }
}
