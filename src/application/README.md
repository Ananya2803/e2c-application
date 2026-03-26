# Application

This layer coordinates product workflows.

Use it for:

- use cases
- coordinators
- screen-facing state assembly
- cross-module orchestration

This layer may depend on `src/domain/` and application-facing contracts
implemented by `src/infrastructure/`.

Do not put raw protocol, persistence, or widget implementation details here.
