# Tests

Place automated tests here.

Recommended split as coverage grows:

- `tests/unit/` for domain and application logic
- `tests/integration/` for infrastructure and boundary behavior
- `tests/ui/` for Qt widget and interaction coverage

Create deeper test folders only when you add real tests.

Current test setup:

- `tests/unit/DomainModelTests.cpp` for domain and API placeholder coverage
- `tests/ui/ShellWidgetTests.cpp` for lightweight Qt widget shell checks

Run the test suite after a build with:

```bash
ctest --test-dir build/debug --output-on-failure
```

The standard build helper already runs these tests by default:

```bash
./scripts/build.sh
./scripts/build.sh --no-run
```
