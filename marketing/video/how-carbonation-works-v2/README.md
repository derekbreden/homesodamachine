# How Carbonation Works, voice-led

The published film's sound master with a new picture, drawn in code and timed to its words with the harness [`voice-led-film`](https://github.com/derekbreden/harness/blob/main/craft/voice-led-film/SKILL.md) craft. It sits beside [How Carbonation Works](../how-carbonation-works/README.md) so the two can be compared second for second. It is a draft and is not published.

| `visual-proof cadence`, caption band masked | Published | Voice-led |
| --- | --- | --- |
| Longest stretch with nothing new | 12.3 s | 3.6 s |
| Moments showing new picture | 27% | 74% |
| Longest frozen picture | 9.4 s | 2.9 s |
| Picture changes | 10 scenes | 55 cues, each on a word |

![Cadence of both films: red bands mark stretches with nothing new](05_render/cadence-v1-v2.png)

Start at [AGENTS.md](AGENTS.md). Each stage folder holds its contract (`CONTEXT.md`) and its `check.md`; the cue sheet with the words under each cue is [03_cues/check.md](03_cues/check.md).

From this folder:

```sh
voice-led-film serve .     # preview with sound
voice-led-film stills .    # one still per cue, checked, and 04_scenes/stills/sheet.png
voice-led-film render .    # 05_render/film.mp4, captions.vtt, chapters.txt, cadence check
```

`01_voice/mix.wav` links to the published sound master, `../how-carbonation-works/audio/mix-master.wav` (built by `tools/run -- hsm-marketing explainer-audio`). The hardware facts are the published film's; the drawings are schematic, and molecules and bubbles are illustrative.
