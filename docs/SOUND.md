# Sound

The game's sound code runs as on the console. The libraries under it (`sdk/src/audio`) are ours: they read the sound
archive, decode, mix at 48 kHz and hand the result to the sound device.

## The way of a sound

| File | What it does |
| --- | --- |
| `sound_format.cpp` | Reads the files: archive, wave archives, waves, Opus streams. A damaged file is refused. |
| `atk_archive.cpp` | `nn::atk`'s archives: finds a sound's wave in the group files in memory, else in the archive. |
| `stream.cpp` | One thread decodes the streams into a ring for each, another loads waves from the archive. |
| `atk_player.cpp` | Handles, players, 3D actors, and the sound thread, which mixes a block every 5 ms. |
| `mixer.cpp` | ADPCM decoding, resampling, filters, volumes, the buses of the sub mix, the final mix. |
| `atk_effects.cpp`, `effect_dsp.cpp` | Effects on the buses: reverb, delay, limiter, compressor, and the game's own. |
| `nn_audio.cpp` | Audio outputs (the movies' sound) and the functions the game's own effects call. |
| `host/src/audio_output.cpp` | The device: WASAPI in shared mode, on a thread of its own. |

The sound thread never reads a file. A sound that has to be loaded says it is not prepared yet, and the game waits.

The device sets the pace. When there is none, or it goes away, the sounds run on by the clock, and a new device is
looked for every second. About 20 ms wait between the mixer and the device; each gap adds 5 ms, up to 60 ms.

Tests that run on a clock of their own (`PCE_FAST`, `PCE_HEADLESS`) set no output. The mixer then follows
`MonotonicNanoseconds` and waits for files, so that a sound ends after its length in game time however fast the game runs.

## What the game's files hold

- 10256 sounds: 9679 waves, all DSP-ADPCM at 48000 or 22050 Hz, and 577 streams, all Opus at 48000 Hz.
- No sequences and no banks. `sdk/src/audio` does not play any.
- 2877 of the waves are only in the group files. Such a sound is silent until the game has loaded its group.
- 134 streams lie in folders whose names the game works out itself; the archive's path alone does not find them.
- The streams' loops are in the archive, not in the stream files. A file goes on for a tenth of a second after the
  loop's end with what follows its start; 120 frames of that are blended in, as the codec does not fit exactly there.

## Taken for likely, not known

Nobody has compared any of this with the console by ear.

- The pan: equal power, 3 dB down in the middle for waves and 0 dB for most streams. A pan of 2 between front and rear
  is fully in the rear. The centre goes to both front channels, 3 dB down.
- The frequencies behind the low-pass and biquad values, and filter types other than the high-pass.
- How the reverbs sound. Their times, delays and levels follow the parameters; the rest is a design of our own. What
  the early and late modes and the coloration of the plain reverb mean is a guess.
- The limiter's and compressor's curves.
- Volume by distance and pan follow the game's own copy of that calculation (`snd::Manager::UpdateSurround`). The
  rear pan, the Doppler effect and the filter by distance have no such model. All sounds have the Doppler factor 0.

## The films

`movie/*.webm` are seven films: VP9 pictures (1600 x 900 or 1024 x 1024, 30 a second), and a sound track that only the opening
has in a form the game plays (Vorbis). The player is the game's own (`game/src/mov`); under it, `sdk/src/movie` reads the file and
decodes on threads of its own, up to eight pictures ahead: the pictures with `extern/libvpx`, the sound with stb_vorbis. The sound
goes through an `nn::audio` output into the mix.

- The console shows the next picture each time it draws. Here a film with sound also drops pictures when they are more than two
  behind the sound, and waits when they are more than two ahead. When no picture is ready, the decoder leaves out its filter over the
  blocks' edges until some are ahead again.
- In a picture of another shape than 16:9 a film keeps its own, with black beside it; so do the texts over the opening
  (`features/wide_picture/film_texts.cpp`).
- A film that can't be read ends at once, without a picture, and the game goes on.
- `PCE_MOVIE_LOG=1` says what is played, how the pictures keep time and what they cost. `tests/sdk_movie` decodes a film without the
  game; its pictures and sound were compared with another decoder's and are the same.

## What is missing

- The renderer's own voices (`nn::audio`) are silent. The game has a class for them and never asks for one.
- The way to the device mixes down to the front channels what the device does not have. For headphones there is a surround mix
  (Settings, Audio, `host/src/headphones.h`), which has to be chosen: the program doesn't notice headphones by itself.
- Fast pitches are not filtered before they are resampled, so very high tones can fold back.

## Tests

- `tests/sdk_audio/build.sh` builds and runs the tests that need no game files.
- `tests/sdk_audio/build_player.sh` builds `sound_check`, which works on your own copy of the game: it renders sounds by
  name to WAV files, checks all waves, streams and loops, measures the effects and 3D, reads damaged files, and starts
  sounds at random with all threads running. Its first lines list the commands. Write its WAV files to `local/`.
