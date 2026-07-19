# LilLoop — Nanoloop-style tracker for KeiraOS

Four channels × sixteen steps × eight patterns, plus a song chain. Modeled on
Nanoloop's per-step editing rather than LilTracker's scrolling score view, and
drawn in pure black-and-white so it renders cleanly on the RLCD.

## What's inside `app/`

- `engine.h` / `engine.cpp` — `LoopEngine`: 4-voice synth with per-step
  attack/decay envelopes, effect slot, pattern & song playback. Runs a
  FreeRTOS audio task pinned to core 0 that owns the I2S sink for the whole
  session; `stop()` just halts step advancement, so ringing notes decay
  naturally instead of clicking off.
- `lilloop.h` / `lilloop.cpp` — `LilLoopApp`: three screens (grid, song,
  settings), file I/O against `/lilloop/*.llp`, and the main input loop.
- `INTEGRATION.patch` — the four one-line edits to wire it into
  `launcher.cpp`, `keira.h`, and `fmanager.{h,cpp}`.

## The audio path

LilTracker's DSP is the source of the sound: `waveforms.cpp` (square, saw,
triangle, sine, noise), `effects.cpp` (arpeggio, vibrato, tremolo, volume
slide), `note.cpp` (12-TET lookup table). LilLoop pulls those in directly
via `#include "../liltracker/…"`, so the two apps stay tone-compatible and
there's one copy of the tuning table on the device.

What LilLoop adds on top:

- Per-step attack/decay envelopes (0–15 each; decay maps quadratically to
  30 ms … 2 s ring-out). LilTracker's model is note-on/note-off with no
  envelope, which fits a scrolling tracker but not a step sequencer where
  you want each hit to have shape.
- A voice model where triggers overwrite the currently-ringing note on a
  channel. Rests don't cut anything — the envelope tail carries on. This is
  how Nanoloop feels.
- I2S sink is opened when the app starts and closed when it exits, not on
  every play/stop. Same driver as LilTracker (`I2SSink`), same 44.1 kHz /
  16-bit mono config.

## Controls

**Grid screen (default):**
- D-pad — move step cursor in the 4×4 grid
- A (tap) — toggle step on/off, auto-previews the note
- A + d-pad — edit current parameter lane (see C below)
- B + left/right — switch channel; B + up/down — switch pattern
- C — cycle parameter lane: NOTE (u/d = semitone, l/r = octave), VOL, ATK,
  DEC, FX (u/d = type, l/r = param)
- D — play/stop pattern
- SELECT — cycle screen (grid → song → settings)
- START — main menu (save, load, new, exit)

**Song screen:**
- D-pad — move within the song grid
- A + up/down — change pattern for that channel on that row
- A + left/right — grow/shrink song length
- D — play song from cursor row

**Settings screen:**
- Up/down — select row; left/right — change value; hold A for coarse BPM

## RLCD considerations

Only `colors::Black` and `colors::White` are used. Every filled shape is
either a full white block (playhead, cursor highlight) or a black-on-white
inversion (selected list rows) — no anti-aliased fills, no partial
transparencies. Text stays in `FONT_8x13` for the body and `FONT_5x8` for
the always-visible footer hint. This matches the port's `MonoCanvas` /
`blitMono` pipeline: nothing dithers, nothing bleeds.

Layout is width-aware. The 4×4 grid is sized to `min(gridArea, width) / 4`
and centered, so on the 280×240 RLCD the cells come out about 60 px each
and the parameter panel sits to the right; on wider color displays the
same code just spaces things further apart. Nothing hardcodes ST7789
dimensions.

## Save format

`.llp` files are the raw `ll_project_t` struct written straight to disk
(magic `"LLP1"`, then BPM / song length / song grid / 4 channels ×
[waveform, volume, 8 × 16 steps]). Fixed size, no versioning yet; if the
struct changes shape, bump the magic to `LLP2` and add a converter in
`loadProject`.

## Verifying without hardware

The engine has a compile-time `LL_HOST_SIM` switch that exposes
`hostRender()` so the audio pipeline can be driven from a desktop program
without FreeRTOS. A 130 BPM demo track (square bass, arpeggio lead,
triangle melody, noise hats) rendered through it produces the expected
step-aligned envelope pattern — every 115 ms (60000 / 130 / 4) a fresh
attack hits, then decays into the next.
