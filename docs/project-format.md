# Song file format

A Chanticleer song (spec S9) is one JSON file ending in `.chanticleer`. The
standalone app keeps songs in `Chanticleer data\Songs` next to the .exe, or in
Documents if that folder can't be written (spec P5). As a VST3 plugin the same
JSON is saved inside the DAW's project instead.

## Format version

`formatVersion` goes up by one whenever the format changes in a way older apps
can't read. The rules:

- A newer app opens every older version. Anything missing gets its default.
- An older app refuses a newer song with a clear message, and changes nothing.
- A damaged file is refused and changes nothing.

## Version 3

Since v0.2 step 4 (song mode). Version 2 is the same without `song` and `loop`. Eight sections in a fixed order, each with an A and a B variation.

```json
{
  "format": "Chanticleer song",
  "formatVersion": 3,
  "kit": "a3-grey-cathedral",
  "tempo": 120.0,
  "swing": 0.5,
  "metre": "4/4",
  "sections": [
    { "name": "Intro",
      "a": { "length": 32, "steps": { "kick": [[0, 100, 0], [8, 100, 1]] } },
      "b": { "length": 16, "steps": {} } }
  ],
  "fill": { "length": 16, "steps": { "snare": [[12, 90, 0]] } },
  "song": [
    { "section": 0, "variation": "a", "bars": 4, "fillAtEnd": true },
    { "section": 1, "variation": "b", "bars": 8, "tempo": 96.0, "mutes": ["hats"],
      "effects": [500, 0], "fills": [[120, 128]],
      "moves": [[16000, "mutes", []], [18500, "effects", 0, 0], [20250, "snare", 101]] }
  ],
  "loop": [0, 4, 0]
}
```

| Field | Meaning | Default |
| --- | --- | --- |
| `kit` | The kit's id, for later when there is more than one kit | none |
| `tempo` | Beats per minute, 40 to 240 | 120 |
| `swing` | 0.5 (straight) to 0.75 | 0.5 |
| `metre` | `4/4`, `3/4`, `6/8`, `5/4` or `7/8`, for the whole song (S4): 16, 12, 12, 20 or 14 steps to a bar | `4/4` |
| `sections` | The section patterns (L2, S5): Intro, Verse, Pre-chorus, Chorus, Bridge, Break, Outro and Extra, unless renamed | empty |
| `fill` | The pattern HOLD FILL plays | empty |
| `length` | Steps in the pattern, 1 to 64 | 16 |
| `steps` | For each pad id (see `core/include/chanticleer/PadLayout.h`), its lit steps as `[step, velocity, accent]` or `[step, velocity, accent, nudge]`: step from 0, velocity 1 to 127, accent 0 or 1, nudge early (-) or late (+) in thousandths of a step, -500 to 500 (left out when 0; v0.1 ignores it) | none |

Pad ids the app doesn't know are skipped, so a song made with a bigger kit
still opens.

### Song blocks

`song` is the song mode lane (S6): the blocks in playing order.

| Field | Meaning | If missing |
| --- | --- | --- |
| `section`, `variation` | What plays: a position in `sections`, and `a` or `b` | first, `a` |
| `bars` | 1 to 64 | 1 |
| `fillAtEnd` | The last bar is the fill | no |
| `tempo` | The block's own BPM | the song's |
| `mutes` | Groups muted from its start: `kick`, `snare`, `hats`, `perc` | none |
| `effects` | Space and grit at its start, in thousandths | dry |
| `fills` | Fills played live: from and to, in steps of the block | none |
| `moves` | Played live, in time order: a position in thousandths of a step, then `mutes` and the groups, `effects` with space and grit, or a pad and its velocity (1 to 127) | none |

`loop` is the first bar, the bar after the last, and 1 when the loop is on.

## Version 1

From v0.1. The same, with no `metre`, and `sections` an object with one pattern for
each of `intro`, `verse`, `chorus`, `bridge` and `outro`. They open as the A variation.

## Saved with the app or the DAW

The state the standalone app keeps between runs, and the one a DAW saves, is
the same JSON plus five fields that are never in a song file: `songFile` (the
song that was open), `savedSong` (how it was when last saved, to show "not
saved"), `appearance` (0 light, 1 dark, 2 system), and the recording settings
`quantize` (0 to 1) and `replace` (true or false).
