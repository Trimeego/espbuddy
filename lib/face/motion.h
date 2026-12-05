// How faces move. Ported from web/face.js.
#pragma once
#include "face.h"
#include "random.h"

namespace face {

// The pose a state asks for, before any movement.
Pose pose_for(State state, float intensity, const Character &character);

// Adds the state's own movement.
void apply_motion(Pose &pose, State state, float energy, double t, Random &random);
// Adds a movement as strong and as fast as the first state that moves that way.
void apply_motion(Pose &pose, Motion motion, float energy, double t, Random &random);
// Adds a weather reaction's movement: as apply_motion, but a sway is slow and small, so a windy day is calm to watch.
void apply_weather_motion(Pose &pose, Motion motion, float energy, double t, Random &random);

// Adds a gesture that is `progress` of the way through, from 0 to 1.
void apply_gesture(Pose &pose, Gesture gesture, float progress, Random &random);

}  // namespace face
