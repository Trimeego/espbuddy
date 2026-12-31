// Answers "what would the device draw, or compute?" for the tests in faces.mjs.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "animator.h"
#include "frame.h"
#include "names.h"

using namespace face;

namespace {

void print(const std::string &label, const Pose &p) {
  std::printf("%s", label.c_str());
  for (const auto &f : kParamsFields) std::printf(" %.5f", static_cast<double>(p.*f.field));
  std::printf(" %.5f %.5f %.5f %.5f %s %s %s %d\n", static_cast<double>(p.blink), static_cast<double>(p.wink_l), static_cast<double>(p.puff),
              static_cast<double>(p.effort), kGlyphNames[static_cast<int>(p.glyph)], kFxNames[static_cast<int>(p.fx)],
              kSweatNames[static_cast<int>(p.sweat)], p.glitch != 0);
}

// Every state's pose, motion and gestures. Intensities and times come from the command line.
void values(int count, char **numbers) {
  for (const StateWord &w : kStateWords)
    std::printf("word %s %s %.2f\n", w.name, kStateNames[static_cast<int>(find_state(w.name)->state)],
                static_cast<double>(w.intensity));
  for (const BuiltIn &b : kCharacters)
    for (size_t s = 0; s < std::size(kStates); s++)
      for (int i = 0; i < count; i++) {
        const double n = std::strtod(numbers[i], nullptr);
        const State state = static_cast<State>(s);
        const std::string at = std::string(b.id) + "/" + kStateNames[s] + "/" + numbers[i];
        print("pose/" + at, pose_for(state, static_cast<float>(n), b.character));
        Pose moved = pose_for(state, 1, b.character);
        Random random(7);
        apply_motion(moved, state, b.character.personality.energy, n * 20, random);
        print("motion/" + at, moved);
      }
  for (size_t g = 0; g < std::size(kGestureMs); g++)
    for (int i = 0; i < count; i++) {
      Pose p = pose_for(State::curious, 1, kCharacters[0].character);
      Random random(7);
      apply_gesture(p, static_cast<Gesture>(g), std::strtof(numbers[i], nullptr), random);
      print(std::string("gesture/") + kGestureNames[g] + "/" + numbers[i], p);
    }
}

// Sets one field of the sky from a change such as sky_rain=0.8. False if it is not one.
bool set_sky(Sky &sky, const std::string &key, const std::string &value) {
  const float n = std::strtof(value.c_str(), nullptr);
  if (key == "sky_day") sky.day = n != 0;
  else if (key == "sky_sun") sky.sun = n;
  else if (key == "sky_clouds") sky.clouds = n;
  else if (key == "sky_wind") sky.wind = n;
  else if (key == "sky_fog") sky.fog = n;
  else if (key == "sky_rain") sky.rain = n;
  else if (key == "sky_snow") sky.snow = n;
  else if (key == "sky_storm") sky.storm = n != 0;
  else if (key == "sky_temp") sky.temperature = n;
  else if (key == "sky_unit") sky.unit = value[0];
  else if (key == "sky_phase") sky.phase = n;
  else if (key == "sky_moon") sky.moon = n;
  else if (key == "sky_south") sky.south = n != 0;
  else return false;
  return true;
}

// Writes one picture as RGB565. Changes look like mouthOpen=0.6, eye=diamond, rotation=30, turns=1 or sky_rain=0.8.
int picture(int count, char **args) {
  const BuiltIn *found = nullptr;
  for (const BuiltIn &b : kCharacters)
    if (std::strcmp(b.id, args[0]) == 0) found = &b;
  const StateWord *word = find_state(args[1]);
  if (!found || !word) return 2;
  Character character = found->character;
  // Parts first: flair changes the pose.
  for (int i = 4; i < count; i++) {
    const std::string arg = args[i];
    set_part(character.parts, arg.substr(0, arg.find('=')), arg.substr(arg.find('=') + 1));
  }
  Pose pose = pose_for(word->state, std::strtof(args[2], nullptr), character);
  const double t = std::strtod(args[3], nullptr);
  int turns = 0;
  std::string caption;
  Sky sky;
  bool has_sky = false;
  for (int i = 4; i < count; i++) {
    const std::string arg = args[i], key = arg.substr(0, arg.find('=')), value = arg.substr(arg.find('=') + 1);
    const float n = std::strtof(value.c_str(), nullptr);
    bool used = set_part(character.parts, key, value);
    for (const auto &f : kParamsFields)
      if (key == f.name) pose.*f.field = n, used = true;
    for (const auto &f : kLayoutFields)
      if (key == f.name) character.layout.*f.field = n, used = true;
    if (key == "blink") pose.blink = n, used = true;
    if (key == "puff") pose.puff = n, used = true;
    if (key == "turns") turns = std::atoi(value.c_str()), used = true;
    if (key == "glitch") pose.glitch = static_cast<uint32_t>(std::atoi(value.c_str())), used = true;
    if (key == "caption") caption = value, used = true;
    if (set_sky(sky, key, value)) has_sky = used = true;
    if (!used) {
      std::fprintf(stderr, "unknown change: %s\n", arg.c_str());
      return 2;
    }
  }
  auto canvas = std::make_unique<Canvas>();
  draw(*canvas, character, pose, t, turns, has_sky ? &sky : nullptr);
  draw_caption(*canvas, character, caption);
  std::vector<uint16_t> pixels(480 * 480);
  for (int y = 0; y < 480; y += 24) canvas->render(pixels.data() + y * 480, y, 24);
  std::fwrite(pixels.data(), 2, pixels.size(), stdout);
  const Canvas::Usage u = canvas->usage();
  std::fprintf(stderr, "%d %d %d %d %d %d", canvas->complete(), u.edges, u.shapes, u.clips, u.points, u.subpaths);
  return 0;
}

// Writes frames as RGB565, 15 a second, moving as on the device. `does` is a gesture, "speak", or anything else for neither.
int animate(const char *id, const char *state, float intensity, int frames, const char *does) {
  const BuiltIn *found = nullptr;
  for (const BuiltIn &b : kCharacters)
    if (std::strcmp(b.id, id) == 0) found = &b;
  const StateWord *word = find_state(state);
  if (!found || !word) return 2;
  Animator animator(5);
  animator.set_character(found->character);
  animator.set_state(word->state, intensity);
  animator.set_speaking(std::strcmp(does, "speak") == 0);
  double t = 0;
  for (; t < 2; t += .02) animator.step(t);  // settle into the expression
  Gesture gesture;
  if (pick(kGestureNames, does, gesture)) animator.play(gesture, t);
  auto canvas = std::make_unique<Canvas>();
  std::vector<uint16_t> pixels(480 * 480);
  for (int i = 0; i < frames; i++) {
    Pose pose;
    for (int k = 0; k < 4; k++, t += 1 / 60.0) pose = animator.step(t);
    draw(*canvas, found->character, pose, t, 0);
    for (int y = 0; y < 480; y += 24) canvas->render(pixels.data() + y * 480, y, 24);
    std::fwrite(pixels.data(), 2, pixels.size(), stdout);
  }
  return 0;
}

// Animates every character through every state, redrawing only what changed, and checks every pixel against a
// full redraw. Two frame buffers take turns, as on the panel.
int changes() {
  std::vector<uint16_t> buffers[2] = {std::vector<uint16_t>(480 * 480), std::vector<uint16_t>(480 * 480)};
  std::vector<uint16_t> strip(480 * Frame::kRows), full(480 * 480);
  Frame frames[2];
  Animator animator(5);
  auto canvas = std::make_unique<Canvas>(), check = std::make_unique<Canvas>();
  double t = 0;
  int count = 0, wrong = 0;
  for (int turns = 0; turns < 4; turns++)
    for (const BuiltIn &b : kCharacters) {
      animator.set_character(b.character);
      for (size_t s = 0; s < std::size(kStates); s++) {
        animator.set_state(static_cast<State>(s), 1);
        animator.set_speaking(s % 4 == 3);
        animator.play(static_cast<Gesture>(s % std::size(kGestureMs)), t);
        for (int i = 0; i < 12; i++, t += .033, count++) {
          const Pose pose = animator.step(t);
          const char *caption = i < 6 ? "one" : kStateNames[s];
          for (Canvas *c : {canvas.get(), check.get()}) {
            draw(*c, b.character, pose, t, turns);
            draw_caption(*c, b.character, caption);
          }
          std::vector<uint16_t> &shown = buffers[count % 2];
          frames[count % 2].update(*canvas, shown.data(), strip.data());
          check->render(full.data(), 0, 480);
          if (shown != full) {
            if (wrong++ == 0) std::fprintf(stderr, "first: %s %s, turned %d, frame %d\n", b.id, kStateNames[s], turns, i);
            shown = full;
          }
        }
      }
    }
  // Weather drifts, falls and flashes across the frames.
  Character weather = kCharacters[0].character;
  for (const char *part : {"sun=rays", "moon=crescent", "cloud=puffy", "fog=bands", "wind=streams", "rain=drops", "snow=flakes", "lightning=bolt", "readout=in_icon"}) {
    const std::string change = part;
    set_part(weather.parts, change.substr(0, change.find('=')), change.substr(change.find('=') + 1));
  }
  Sky skies[3];
  skies[0].clouds = .9f, skies[0].rain = 1, skies[0].wind = .8f, skies[0].storm = true, skies[0].temperature = 61;
  skies[1].clouds = .5f, skies[1].snow = .9f, skies[1].fog = .6f, skies[1].sun = .3f, skies[1].temperature = 28;
  skies[2].day = false, skies[2].clouds = .3f, skies[2].wind = .4f, skies[2].sun = .7f, skies[2].temperature = 50;
  animator.set_character(weather);
  animator.set_state(State::neutral, .7f);
  for (int turns = 0; turns < 2; turns++)
    for (const Sky &sky : skies)
      for (int i = 0; i < 90; i++, t += .033, count++) {
        const Pose pose = animator.step(t);
        for (Canvas *c : {canvas.get(), check.get()}) draw(*c, weather, pose, t, turns, &sky);
        std::vector<uint16_t> &shown = buffers[count % 2];
        frames[count % 2].update(*canvas, shown.data(), strip.data());
        check->render(full.data(), 0, 480);
        if (shown != full) {
          if (wrong++ == 0) std::fprintf(stderr, "first: weather, turned %d, frame %d\n", turns, i);
          shown = full;
        }
      }
  std::printf("%d %d\n", count, wrong);
  return 0;
}

}  // namespace

int main(int argc, char **argv) {
  if (argc > 2 && std::strcmp(argv[1], "values") == 0) return values(argc - 2, argv + 2), 0;
  if (argc > 1 && std::strcmp(argv[1], "changes") == 0) return changes();
  if (argc == 7 && std::strcmp(argv[1], "animate") == 0)
    return animate(argv[2], argv[3], std::strtof(argv[4], nullptr), std::atoi(argv[5]), argv[6]);
  if (argc > 5 && std::strcmp(argv[1], "draw") == 0) return picture(argc - 2, argv + 2);
  return 2;
}
