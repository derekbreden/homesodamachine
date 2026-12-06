# Explainer sound

The delivery master is `mix-master.wav`: 102.033333 seconds, stereo 48 kHz,
24-bit PCM. Its measured integrated loudness is −16.00 LUFS, true peak
−3.25 dBTP and loudness range 5.4 LU.

`narration-source.wav` is the connected ElevenLabs `eleven_v4` (`Roger - Calm,
Clear and Neutral`) performance, recorded at `mp3_44100_192` and decoded to
48 kHz mono WAV. `provenance.json` records its service, model, voice ID,
generation time, script hash and recording hash. Credentials come from
`ELEVENLABS_API_KEY` or the harness `lockbox` keychain store; they are absent
from production data.

The voice edit preserves recorded word speed. `edit-plan.json` records 18.243
seconds of opening/closing handles and scene-locked picture breaths at quiet
phrase gaps. `voice-master.wav` is the resulting 48 kHz mono voice, with subtle
vocal EQ and foreground voice normalization. The last spoken word ends at
100.310 seconds.

`score-stem.wav` is an original procedural ambient composition with slow open
voicings and a sparse glass-like figure. `effects-stem.wav` supplies restrained
enclosure motion, finite gas admission, jet and entrainment, refrigerant flow,
pour and fizz textures. The pictured pour and its sound run from 87.500 to
95.300 seconds. The score and effects ease below narration. All musical and
effects sounds are synthesized by
[`hsm-marketing explainer-audio`](../../../../tools/hsm/marketing/src/film/sound.rs);
no stock audio is used.

`captions-edited.json` and `narration-edited-words.json` describe the edited voice
clock. The canonical word list retains the script's spelling; the raw Whisper
recognition is retained in `narration-words.json` and `transcription.json`.
`film.srt` and `film.vtt` contain 40 balanced, synchronized English cues.
`timing.json` provides the scene cuts and the 3061-frame, 30 fps picture clock.

Rebuild derived sound from the retained recording and timing metadata:

```sh
tools/run -- hsm-marketing explainer-edit
tools/run -- hsm-marketing explainer-audio
```

`tools/run -- hsm-marketing film-narration --film explainer --align-only`
regenerates raw word and phrase timing from the retained recording with the
installed MLX Whisper model. Omitting `--align-only` requests a new performance
from the service configured in `narration.json`.

`audio-report.json` records the stereo master measurements, hashes, sound clock,
stems and original composition parameters. `audio-review.txt` records an
independent review of the recorded narration.
