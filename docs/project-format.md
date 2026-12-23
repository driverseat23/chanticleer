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

## Version 1

```json
{
  "format": "Chanticleer song",
  "formatVersion": 1,
  "kit": "a3-grey-cathedral",
  "tempo": 120.0,
  "swing": 0.5,
  "sections": {
    "intro":  { "length": 16, "steps": { "kick": [[0, 100, 0], [8, 100, 1]] } },
    "verse":  { "length": 16, "steps": {} },
    "chorus": { "length": 16, "steps": {} },
    "bridge": { "length": 16, "steps": {} },
    "outro":  { "length": 16, "steps": {} }
  },
  "fill": { "length": 16, "steps": { "snare": [[12, 90, 0]] } }
}
```

| Field | Meaning | Default |
| --- | --- | --- |
| `kit` | The kit's id, for later when there is more than one kit | none |
| `tempo` | Beats per minute, 40 to 240 | 120 |
| `swing` | 0.5 (straight) to 0.75 | 0.5 |
| `sections` | The five section patterns (L2) | empty |
| `fill` | The pattern HOLD FILL plays | empty |
| `length` | Steps in the pattern, 1 to 64 | 16 |
| `steps` | For each pad id (see `core/include/chanticleer/PadLayout.h`), its lit steps as `[step, velocity, accent]` or `[step, velocity, accent, nudge]`: step from 0, velocity 1 to 127, accent 0 or 1, nudge early (-) or late (+) in thousandths of a step, -500 to 500 (left out when 0; v0.1 ignores it) | none |

Pad ids the app doesn't know are skipped, so a song made with a bigger kit
still opens.

## Saved with the app or the DAW

The state the standalone app keeps between runs, and the one a DAW saves, is
the same JSON plus five fields that are never in a song file: `songFile` (the
song that was open), `savedSong` (how it was when last saved, to show "not
saved"), `appearance` (0 light, 1 dark, 2 system), and the recording settings
`quantize` (0 to 1) and `replace` (true or false).
