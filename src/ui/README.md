# UI

This layer contains everything related to rendering and interaction.

Use it for:

- windows
- panels
- dialogs
- widgets
- theming and presentation helpers

The UI may depend on `src/application/` and `src/domain/`, but should not own
protocol or storage logic directly.
