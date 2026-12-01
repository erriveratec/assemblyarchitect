# Visual Baseline Policy

Existing tests assert deterministic software-rendered pixels/geometry; there is
no approved screenshot-golden update pipeline. Do not create or regenerate golden
files merely to make a test green.

Capture with fixed source revision, level/player fixture, the production PxPlus
IBM VGA 8x16 font (v2.2, `fonts/PxPlus_IBM_VGA_8x16.ttf`), SDL/TTF versions,
canonical 1920x1080 logical canvas, renderer backend, pixel format, and scale.
Typography-sensitive tests and captures must use the shared production font
resource and point size. Pin assets, record physical dimensions when relevant,
control animation phase/clock and input state explicitly, and avoid arbitrary
waits. Capture narrow regions which isolate the behavior; compare geometry
separately from glyph output.

Changing the production font file, version, or point size invalidates existing
typography-sensitive baselines until a human reviews them. Review is not automatic
approval to regenerate or replace a baseline.

Each future baseline must document its numeric tolerances and their measured
reason. Exact assertions remain exact unless a human approves a justified change.
Never globally loosen tolerances or replace a failing image automatically.
Before/after artifacts, capture metadata, invariant impact, and explanation belong
in the PR. A dedicated maintainer-created visual-baseline label or explicit written
maintainer approval is mandatory. Agents may propose but never approve updates.
Font rasterization/platform differences are investigated, not silently normalized.

No user saves or full workspace uploads. Sanitized isolated fixtures only. A human
must also run the real-display smoke checklist; offscreen pixels cannot prove
window scaling, device behavior, audio, or full instructional correctness.
