# Built-in recordings

Recordings that ship in the firmware of boards with a speaker, in place of a built-in character's synthesized sounds.
Each file is `<character>.<sound>.pcm`: raw 16-bit little-endian mono samples at 16 kHz, no header, at most 2 seconds.
The build embeds every file here, so adding one is enough (src/CMakeLists.txt).

An owner's own upload of the same sound wins over these; removing that upload brings these back. A sound without a
file here keeps the character's synthesized voice.

- `wizard.*`: the Wizard, recorded by the project's owner on 2026-12-11, except `wizard.alarm.pcm`, a spell whoosh synthesized
  for him (noise through a sweeping band-pass, with sparkles).

To listen: `ffplay -f s16le -ar 16000 -ac 1 sounds/wizard.giggle.pcm`.
