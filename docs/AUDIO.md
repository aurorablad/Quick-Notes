# Audio

- **Recording:** GStreamer, PulseAudio source (`pulsesrc`), written to `name.<ext>.part` and renamed when finished.
  - **Ogg Vorbis** (default): small files, `vorbisenc` + `oggmux`.
  - **WAV**: 16-bit, mono, 44.1 kHz (about 5 MB per minute). Needs the GStreamer `wavenc` element; if it is
    missing you get a message and can switch back to Ogg (All notes > Save new voice recordings as).
  Changing the format affects new recordings only; old ones keep their format and still play.
- **Playback:** GStreamer `playbin` (any format your GStreamer can decode).
- **Waveform:** driven by the `level` element's peak values about every 50 ms. The Squiggle style multiplies the
  level by a moving wave so it looks like an oscilloscope: it shows loudness, not the real sample curve.
- **Crash safety:** an unfinished recording stays as `.part` and is added to the list at the next start (as
  "Recovered recording ..."). Ogg files usually play up to the point of the crash. A WAV file cut short may not
  play, because its length is written when the recording ends; empty leftovers are removed.
- GStreamer and its plugins come from the host system and are not inside the AppImage.
  Needed: gst-plugins-base, gst-plugins-good (pulse, wavenc), libvorbis (vorbisenc), PulseAudio or PipeWire-pulse.
- **Tests without a microphone:** `LCOS_NOTES_AUDIO_TEST=1 quick-notes --selftest-audio [ogg|wav]` records a
  generated tone, plays it back and checks the result (this is the automated test; it does not prove that your
  real microphone works - use the manual test list for that).
