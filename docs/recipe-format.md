# Chanticleer recipe format, version 1

A recipe is the complete description of one factory sound. Recipes are the
source of truth: audio files are always rendered from them and never
committed to Git.

## Layout

```
recipes/
  bank-a/
    a3-analog-box/
      kit.json          the kit: pads, levels, choke groups, render settings
      kick.json         one recipe per pad
      snare.json
      ...
  bank-b/
    b1-dusty-break/
      kit.json
      ...
```

Folder names: `bank-<letter>/<kit id>/`. File names are lowercase with hyphens.

## kit.json

| Field | Meaning |
| --- | --- |
| `format`, `version` | Always `"chanticleer-kit"`, `1` |
| `id`, `bank`, `name` | Kit id (folder name), bank letter, display name |
| `status` | For example `"approved 2026-12-21"` |
| `render` | `sample_rate` 48000, `bit_depth` 24, `channels` 1, `peak_dbfs` -1.0 |
| `pads[]` | One entry per pad: `pad`, `recipe` (file name), `level_db` (playback level in the kit), `choke_group` (pads in the same group cut each other, or `null`) |
| `groove_reference` | Optional: the groove the kit was approved with (tempo, swing, lay-back) |

## Sound recipe (`<pad>.json`)

| Field | Meaning |
| --- | --- |
| `format`, `version` | Always `"chanticleer-recipe"`, `1` |
| `id` | `<kit id>/<pad>` |
| `name`, `pad` | Display name and pad slot |
| `model` | The synthesis model (list below) |
| `seed` | Random seed. Round robin *k* (0-based) uses `seed + 1000 * k` |
| `params` | The model's parameters (names and units in the field names: `_hz`, `_ms`, `_pct`, `_db`) |
| `chain` | Processing stages applied after the model, in order (list below); empty when the model includes its own output stage |
| `variations` | `round_robins` (how many variations to render) and optional `drift` (`tune_pct`, `decay_pct`, `pulse_pct`: per-hit random spread) |
| `note` | Optional free text |

## Models (v1)

| Model | Used for | What it does |
| --- | --- | --- |
| `analog_snare`, `analog_hat`, `analog_kick`, `analog_rim` | A3 snare and hats | Oscillators, filtered noise and envelopes |
| `pinged_resonator_kick` | A3 kick | A shaped trigger pulse rings a resonant filter whose pitch follows loudness; analog output stage built in |
| `pinged_resonator_rim` | A3 rim | Two pulse-driven resonators, hard drive, short gate, stick noise; analog output stage built in |
| `modal_kick`, `modal_snare` | B1 kick and snare | Circular-membrane vibration modes, beater or stick impact; snare adds wires that follow the drum's motion |
| `modal_hat` | B1 hats | Inharmonic metal partials plus noise |
| `punch_kick` | C1, C2 and C4 kick | Fast falling sine plus a click, saturated |
| `sub_808` | C1 to C4 808 bass | Long tuned sine with a pitch punch; saturation adds the overtones small speakers need |
| `burst_snare` | C1 and C4 snare | Drum tone plus clap-like noise bursts and a noise tail |
| `finger_snap` | C1, C2 and C4 snap | Two tiny noise bursts through three resonances |
| `fm_hat` | C1 and C2 hats, C4 closed hat | Inharmonic frequency modulation plus noise |
| `music_box` | C1 toy bell | Three bar-like partials with a plectrum tick |
| `mouth_pop` | C1 pop | Fast rising sine with a little breath |
| `rubber_squeak` | C1 squeak | Buzzing reed that bends up and down, through two formants |
| `body_clap` | C2 and B2 clap | Clap-like noise bursts over a short low drum tone |
| `bead_shaker` | C2, B2 and B4 shaker | Many tiny random clicks that swell and fade |
| `nylon_string` | C2 string | Two muted plucked strings slightly apart in pitch, through guitar-body resonances |
| `wood_knock` | C2 knock | Four short wooden modes with a soft tap |
| `jazz_kick`, `jazz_snare` | C3 kick and snare | The B1 modal drums, with per-hit drift in tuning and decay |
| `brush_sweep` | C3 brush | Noise that swells and fades like wires sliding on a drum head |
| `stick_click` | C3 stick | Four short wooden modes with a bright tap |
| `bronze_cymbal` | C3 ride and pedal hat; new A3, B2 and B3 hats and rides; B4 hats | Hundreds of ringing modes with frequency-dependent decay, stick tick, splash and wash |
| `upright_piano` | C3 piano | Three stiff strings per note, felt hammer, soundboard thump, two-stage decay and damper |
| `muted_trumpet` | C3 trumpet | Lip pulses that sharpen with loudness, through a mute with a hand opening and closing |
| `bronze_hat` | C4 open hat | `bronze_cymbal` plus the sizzle of two cymbals touching |
| `glass_bell` | C4 bell | Two-sine frequency modulation with a soft octave below and tremolo |
| `water_drop` | C4 drop | Sine that dips and flicks up, with fading echoes |
| `reverse_swell` | C4 swell | Noise and a note that rush in and stop |
| `drum_head` | New A3 kick and toms, B2 tom, B3 kick and toms, B4 hand drums | A struck skin: strong tones that sink to pitch, dozens of short skin modes, stick click |
| `wired_snare` | New A3, B2, B3 and B4 snare | `drum_head` plus steel wires that start late, hold, then settle |
| `bronze_crash` | New A3 and B3 crash | Hundreds of ringing modes whose shimmer blooms after the hit |
| `wind_chimes` | New A3 chimes | Random knocks on small metal tubes, each a pair of nearly equal tones |
| `sub_drum` | B2 kick and sub bass | `drum_head` for the punch over a long, saturated low tone |
| `struck_wood` | B2 and B3 rim, B4 wood block | A few clear wooden tones, two dozen very short ones and a contact click |
| `jingles` | B3 and B4 tambourine | Pairs of thin steel discs that rattle against each other, quickly at first and then less |
| `circuit_808` | B4 kick | The TR-808 bass drum circuit: a pulse rings a resonant filter that starts over an octave high for 6 ms, then sinks a little as it fades |
| `cross_stick` | B4 rimshot | A stick knocked on a snare drum's rim: damped wooden tones, the head and shell underneath, a touch of wires |

The C++ Kit Factory renders the retired A3's models and all of the new A3's (`a3-grey-cathedral`), including
the `gated_hall` stage. The other models and stages (A1, A2, Bank B and Bank C) exist in the Python reference only; the C++ tool skips
recipes that use them, or a stage it doesn't know, until they are ported (v0.4).

## Chain stages (v1)

| Stage | Parameters |
| --- | --- |
| `room` | `length_s`, `decay_ms`, `mix` (room generated in code) |
| `tape` | `drive` |
| `vinyl` | `wow_hz`, `wow_pct`, `flutter_hz`, `flutter_pct`, `crackle_per_s`, `pops_per_s`, `hiss_db`, `wear_lp_hz`, `crackle_scale` |
| `sampler` | `rate_hz`, `bits`, `out_lp_hz`, `slow_factor` (above 1 slows down and lowers the pitch) |
| `toy` | `rate_hz`, `bits`, `wobble_pct`, `wobble_hz` (cheap-toy playback: pitch wobble, then low resolution) |
| `warm_tape` | `drive`, `lp_hz` (saturation, then a gentle treble cut) |
| `chop` | `drive`, `rate_hz`, `bits`, `gate_ms`, `lp_hz` (saturation, old-sampler resolution, end cut short) |
| `old_record` | `room_mix`, `room_ms`, `drive`, `lp_hz` (small room, gentle saturation, softened treble) |
| `gated_hall` | `gate_mix`, `gate_ms`, `hall_mix`, `hall_s`, `crush`, `drive`, `lp_hz` (parallel compression, a reverb burst that cuts off, a long dark hall) |
| `dusty_sampler` | `room_mix`, `room_ms`, `drive`, `rate_hz`, `bits`, `lp_hz`, `crackle_per_s`, `crackle_db` (small room, tape saturation, old-sampler resolution, a little crackle) |
| `blown_amp` | `drive`, `speaker_hz`, `room_mix`, `room_ms`, `clean_low`, `attack_ms`, `release_ms`, `squash` (overdriven practice amp and speaker, room, pumping compressor) |
| `dub_desk` | `drive`, `echo_mix`, `echo_ms`, `feedback`, `echo_lp_hz`, `spring_mix`, `spring_s`, `lp_hz` (saturation, tape echo that darkens with each repeat, spring reverb) |
| `close_mics` | `crush`, `low_hz`, `low_db`, `attack_db`, `booth_mix`, `drive`, `lp_hz`, `damp_ms` (kit A1: microphones almost touching the drums, a flattened copy mixed under, tape saturation, ring damped after `damp_ms`) |
| `live_room` | `crush`, `room_mix`, `room_s`, `squash`, `flange_mix`, `flange_hz`, `drive`, `lp_hz` (kit A2: a big hard room heard by far microphones and crushed by a compressor, optional slow flanger, saturation) |
| `haze` | `chorus_mix`, `chorus_hz`, `verb_mix`, `verb_ms`, `lp_hz` (slow chorus, then a small dark reverb) |

## Rendering and determinism

`python prototypes/render_recipes.py` renders every kit to `out/` and prints a
SHA-256 per file. The same recipe and seed must always give byte-identical
files on the same renderer (test T2). The Python renderer is the reference;
the C++ Kit Factory is checked against its measurements (test T3). For the new A3's
models the C++ tool draws the same random numbers as numpy (`NumpyRandom`), so its
renders match the reference to within one step of the 24-bit file.

## Changing the format

Add fields rather than renaming them. A change that alters how an existing
field is read needs a new `version` number, and the renderer must keep
reading older versions.
