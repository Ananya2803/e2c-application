# App

This directory is the composition root for `e2c`.

Use it for:

- process startup
- Qt application initialization
- dependency wiring
- top-level bootstrap code

Keep it thin. If logic starts becoming feature-specific, move it into
`src/application/`, `src/domain/`, `src/infrastructure/`, or `src/ui/`.
