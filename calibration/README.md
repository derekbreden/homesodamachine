# calibration

Project-specific working calibration for Home Soda Machine. Universal calibration
rooms (`Principle.md`, `principle/{You,Framing,Memory,Provenance}.md`) and the
global hooks that read them (`block-residue.sh`, `block-memory-write.sh`) live in
`~/Developer/harness/calibration/` and `~/Developer/harness/hooks/`.

- [`editing.md`](editing.md) covers Home Soda Machine-specific editing rules (costs
  ledger, measured vs. assumed Sim UI inputs, physics parameters, retirement).
- [`source-comments.md`](source-comments.md) covers enclosure feature tags,
  G-code `; FEATURE:` markers, physical fit records, and `hsm gap`.
- [`principle/Positions.md`](principle/Positions.md) is the part-positioning room:
  a part's move read off where the solids stand, beside a ten-minute search.
- [`Glossary.md`](Glossary.md) holds Derek's approved meanings for "obvious",
  "reasonable", "simple", and replica detail, with supporting passages and examples
  from his conversations.
- [`model-comparison/README.md`](model-comparison/README.md) holds the 2026-11-28
  four-way comparison of Sonnet 5.5, Inkling 2 Mini, GPT-6.2 Sol, and Gemini 4 Neon
  on the WAGO fitted-clearances view.
