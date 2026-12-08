# XboxRuntime

XboxRuntime is an experimental, modular Original Xbox compatibility runtime for Windows. It is under active development; passing smoke tests does not imply compatibility with retail games.

## Project layout

| Path | Responsibility |
| --- | --- |
| `.github/workflows/` | Continuous integration and build validation |
| `boot/` | Boot and launch experiments |
| `docs/` | Architecture notes, integration plans, and subsystem manifests |
| `guest32/` | 32-bit Xbox guest execution process and guest-side compatibility |
| `main/` | Host runtime and application entry points |
| `modules/` | Pluggable runtime subsystems (loader, kernel compatibility, graphics, audio, storage, networking) |
| `tests/` | Unit, ABI, smoke, and integration tests |
| `third_party/` | Upstream or externally derived code, with its required notices |

## Build and test

There is not necessarily one root-level build command. Follow the CMake project and workflow for the subsystem being changed. The GitHub Actions workflows under `.github/workflows/` are the authoritative record of automated build and test coverage.

Before submitting changes:

1. Build the affected host and guest targets.
2. Run the subsystem's unit and ABI tests.
3. Run the relevant end-to-end smoke fixture.
4. Record any known failures explicitly; do not describe a smoke test as retail-game compatibility.

## Architecture boundaries

- The host runtime and 32-bit guest are separate components. Keep their interface explicit and versioned.
- Guest kernel APIs are compatibility implementations in user mode; they are not a replacement Xbox kernel.
- NV2A graphics translation must keep guest memory, command submission, GPU state, and host graphics translation boundaries explicit.
- Storage, networking, and audio should remain independently testable modules.
- Avoid adding a host kernel driver unless the project explicitly changes scope to require one.

## Branch and contribution policy

- `main` is the canonical integration branch.
- Feature work should be integrated into `main` through reviewed, tested changes.
- Do not merge branches solely because they exist. Check ancestry, overlapping file changes, dependencies, licensing, and CI first.
- Keep experimental or unfinished work clearly marked until it is integrated and tested.
- Delete a feature branch only after its unique changes are present in `main` and its pull request is resolved.

## Licensing

Check the license and provenance of each imported source file before copying or modifying it. The repository's top-level license does not override third-party license obligations. Preserve upstream notices and source attribution.
