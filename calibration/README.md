# calibration

Working calibration between Derek and the agents in this repo.
[`Principle.md`](Principle.md) distills [`principle/You.md`](principle/You.md) and
[`principle/Framing.md`](principle/Framing.md) — the rooms where it happened. Any rule is
better encoded as an example; the desire to write one marks a gap in the repo, and the fix
lives there. [`principle/Provenance.md`](principle/Provenance.md) is the third room: the
geometry read as a record of who decided what, and Derek's word first.
[`principle/Memory.md`](principle/Memory.md) is the fourth room: what memory on this laptop
is for, from the moment an agent wrote a correction into it.
[`principle/Positions.md`](principle/Positions.md) is the fifth room: a part's move read off
where the solids stand, beside the ten-minute search an agent ran for it.

[`Glossary.md`](Glossary.md) holds Derek's approved meanings for "obvious",
"reasonable", "simple" and replica detail, with supporting passages and examples
from his conversations.

[`model-comparison/README.md`](model-comparison/README.md) holds the 2026-11-28
four-way comparison of Sonnet 5.5, Inkling 2 Mini, GPT-6.2 Sol and Gemini 4 Neon
on the WAGO fitted-clearances view (working reference, intended to be archived to
Git history later).

`block-residue.sh` in `~/Developer/claude-code-setup/hooks/` reads `Principle.md` and the two
rooms it distills at these paths. `block-memory-write.sh`, beside it, bounces each session's
first memory write to `principle/Memory.md`.
