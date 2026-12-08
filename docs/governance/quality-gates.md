# Quality Gates

Run all commands from repository root. The verified platform is macOS/Clang with
SDL2 frameworks; pinned versions and SHA-256 digests are maintained in
`scripts/ci_frameworks.sh`. The full suite consists of explicitly registered tests.
Software-renderer tests need neither Xvfb nor a video/audio subsystem. Dummy-driver
execution is an additional environment check, not a way to skip tests or prove the
actual game runs headlessly.
The application requests an accelerated renderer, unlike the tests.

| Gate | Command / workflow | Class | Failure meaning | Owner | Bypass policy |
| --- | --- | --- | --- | --- | --- |
| Build correctness | `make -B all` / CI | PR required | Compile/link or environment defect | Implementer, maintainer | No unsafe/incorrect build bypass |
| Full regression | `make test` / CI | PR required | First failing compile/assertion/executable | Test engineer, maintainer | No skipping or weakening tests |
| Fast feedback | `make test-fast` | Local iteration; not a replacement for full regression | Focused helper/model regression | Test engineer | No bypass of semantic failures |
| Subsystem characterization | `make test-code`, `test-execution`, `test-tutorial`, `test-levels`, `test-ui`, `test-localization`, or `test-content` | PR relevant | Regression in the selected area; groups may overlap | Test engineer | No bypass of semantic failures |
| Integration | Full `make test`, direct-C/link-double tests | PR required | Module interaction regression | Implementer | No bypass of Critical/Major failures |
| Headless UI | `make test-headless` | PR required | Software rendering/geometry/phase defect | Test engineer | No automatic golden update |
| ASan/UBSan | `make test-sanitize` | PR required | Memory or undefined behavior finding | Implementer/fixer | No bypass or undocumented suppression |
| Compiler static analysis | `make analyze` / Nightly dispatch-only Static Analysis job | Manual-only; currently known to fail until bounded triage | `source/code_window_cw.c`: one null-dereference finding and one dead store; later translation units unexamined | Maintainer | No suppression or success conversion; PR activation only after triage |
| Formatting | `make format-check` | PR required | Whitespace policy regression | Author | Legacy debt must be explicit, not reformatted silently |
| Infrastructure | `make check-infrastructure` | PR required | Invalid YAML/profile/path/target/cleanup contract | Maintainer | No bypass of unsafe automation |
| CodeQL | CodeQL workflow | PR when service enabled | C/C++ security finding | Security maintainer | No unresolved Critical/Major findings |
| Save compatibility | Existing targeted v1 characterization and release checklist | Manual smoke test remains required | Lost progress/changed targets | Maintainer | Critical, no bypass |
| Visual baseline | Existing deterministic pixel assertions + policy | PR relevant/manual | Misleading or corrupted UI | Human reviewer | Dedicated explicit approval only |
| Real gameplay | Release smoke checklist | Manual release required | Device/UI/semantic integration defect | Human maintainer | Critical/Major blocks release |
| Coverage | No trustworthy measured baseline yet | Planned nightly | Coverage unknown, not zero or passing | Test engineer | No fabricated threshold |

The test targets use incremental objects and compiler-generated dependencies
under `build/tests/obj`; sanitizer builds use the separate
`build/sanitize/tests/obj` tree. `make test-build` compiles the complete suite,
`make test-run` runs its already-built binaries and production-content validator,
and `make test`/`make test-full` perform both in that order. Tests execute
sequentially; compilation may use Make's parallel jobs. The feature groups are
convenience subsets and can overlap. Unit/integration labels describe test
intent, not an isolated partition: tests interleave pure helpers, full module
links, macro doubles, and software SDL assertions. `test-localization-parser`
retains the individual parser test name; `test-localization` is the group.
Asset-link validation runs before test execution (including focused and
individual test runners), not as a prerequisite of the build directory or
object/dependency-file generation. Build-only targets do not validate or mutate
asset links.

`make verify` combines reliable PR checks, strict localization validation and the complete suite. Healthy headless
and sanitizer checks remain scheduled nightly. Static Analysis runs only through
`workflow_dispatch` and currently stops in `source/code_window_cw.c` with a
null-dereference finding and a dead-store finding; later translation units remain
unexamined. The save-file transformations in `source/storage/save_sv.c` now pass
analysis. Manual runs preserve the failing exit status and upload the diagnostic
log with `if: always()`; this is not a passing gate.

Sanitizers must use the same flags for compile and link (Make invokes the compiler
once per binary). Set halt-on-error options for both ASan and UBSan. Apple ASan
does not support LeakSanitizer: macOS explicitly uses detect_leaks=0, not a claim
of leak coverage. Never combine ASan with Valgrind. Linux/Valgrind is deferred
because Linux is not currently supported by the framework Makefile and no local
Linux runtime/tool is available. Do not invent a green Linux/GCC job.

Coverage, save/level sweeps, seeded random operations, and deterministic screenshot
capture are planned work, not implemented nightly jobs. Establish isolated
fixtures/model seams first; measure coverage with a verified toolchain, review
exclusions and then propose a non-decreasing ratchet. No hard threshold exists.
Existing animation tests use controlled phases; no arbitrary sleeps may be added.

`make test-content` includes production locale/level validation and focused
tests of level, tutorial, and operand-feedback content. `make test-tutorial`
also includes the fixture-backed tutorial runtime tests.
Parser/runtime behavior uses test-owned fixtures; shipped-content checks validate
structure, configured tutorial targets against available instructions/registers
and controls, protected tokens, and rendered fit rather than snapshotting full
authored prose or tutorial step sequences. These structured checks do not prove
that free-form tutorial prose accurately describes every available interaction;
that still needs review and gameplay validation. Keep production-content checks
in the suite without weakening them to accommodate a change.
`make test-tutorial-text` validates each existing tutorial for implemented levels
without snapshotting authored steps. It checks bilingual text, protected tokens,
markup order, rendered fit, and structured action references against the matching
`level.cfg`; engine behavior uses test-owned fixtures. For a temporary levels
copy, set `TEST_TUTORIAL_LEVELS_ROOT` to that directory when running the target.
Include the matching `level.cfg` files in that copy. This overrides tutorial
validation only, not other assets or tests; tutorials outside
`LT_IMPLEMENTED_LEVEL_COUNT` are not checked there.

Formatting checks actual C/header files for LF line endings and NUL bytes, and
repository text files for trailing whitespace and final newlines. It is not a
full clang-format restyling gate; existing C trailing-space/indentation debt is
not silently presented as clang-format clean.
Repository C layout is heterogeneous and source churn is out of scope. Static
analysis uses Clang directly, not the machine-specific/stale compilation database;
the target iterates production translation units and fails at the first file with
findings. A failed run is not evidence that later files were analyzed.
No category-wide suppression is permitted.

Cleanup is an infrastructure safety gate: exact repository artifact paths only,
no swap deletion, recursive discovery/deletion, or executable-name wildcards.
Use the non-destructive clean preview and validator before proposing execution.
Do not execute cleanup without explicit authorization.

Hosted workflow syntax can be checked locally, but hosted runner dependencies,
download availability, CodeQL access, and displayed check names require a real
GitHub run. Unverified remote execution is not a passing local result. Exceptions
for non-critical gates require written maintainer approval, rationale, bounded
expiry, and a linked follow-up; agents cannot grant exceptions.
