// Buddy's sounds through the board's speaker, on boards with one (plans/multi-board-plan.md, phase 4). A task renders
// each sound with lib/sound a buffer at a time and sends it to the board; elsewhere play() only asks.
#pragma once
#include <string>
#include <string_view>

#include "sound.h"

namespace speaker {

// Readies the speaker and starts the task, on boards with one.
void start();
// Plays a sound in a voice, cutting off one already playing, at `volume` (0 to 100) or, if -1, the everyday volume.
// If `character` has its own recording of the sound, that plays instead, as recorded. Does nothing on boards without a
// speaker.
void play(sound::Name name, const sound::Voice &voice, int volume = -1, std::string_view character = {});

// A character's recordings, in the characters' storage: 16-bit mono at sound::kRate, little-endian, no header.
inline constexpr const char *kClipFolder = "/characters/sounds";
inline constexpr size_t kClipMaxBytes = 2 * sound::kRate * 2;  // 2 seconds
std::string clip_path(std::string_view character, sound::Name name);
// Whether the firmware has a built-in recording of the sound for the character (sounds/README.md): an owner's own
// recording wins over it.
bool has_built_in(std::string_view character, sound::Name name);
// The volume for sounds that aren't loud, 0 to 100.
void set_volume(int percent);
// Stops any sound, before a doze; the amplifier goes off once it is quiet.
void hush();

}  // namespace speaker
