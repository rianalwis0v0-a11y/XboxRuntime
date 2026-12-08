# XboxRuntime

XboxRuntime is an experimental, modular Original Xbox compatibility runtime for Windows. It is under active development; passing smoke tests does not imply compatibility with retail games.

## Project layout on `main`

| Path | Responsibility |
| --- | --- |
| `.github/workflows/` | CI workflows; currently includes XBE loader tests |
| `boot/` | Boot and launch experiments |
| `docs/` | Architecture notes and subsystem documentation |
| `guest32/` | 32-bit guest-side execution and compatibility code |
| `main/` | Host runtime/application code |
| `modules/fatx/` | FATX filesystem module |
| `modules/xbe_loader/` | XBE loading module |
| `modules/module_api.h` | Shared module interface |
| `tests/` | Test sources and fixtures |
| `chat.txt` | Historical development transcript; reference only, not build input |

This table describes the current `main` branch, not the more advanced feature branches.

## Build and test

There is no confirmed single root-level build command on the current `main` tree. Follow the CMake project and workflow for the subsystem being changed. The workflows under `.github/workflows/` are the authoritative record of automated build and test coverage.

Before submitting changes:

1. Build the affected host and guest targets.
2. Run the subsystem's unit and ABI tests.
3. Run the relevant end-to-end smoke fixture.
4. Record known failures explicitly. A smoke test is not proof of retail-game compatibility.

## Architecture boundaries

- Keep host runtime and 32-bit guest interfaces explicit and versioned.
- Guest kernel APIs are user-mode compatibility implementations, not a replacement Xbox kernel.
- Keep NV2A guest memory, command submission, GPU state, and host graphics translation boundaries explicit.
- Keep storage, networking, audio, and graphics independently testable.
- Do not add a host kernel driver unless project scope explicitly requires one.

## Branch and contribution policy

- `main` is the canonical integration branch.
- Integrate feature work through reviewed, tested changes.
- Do not merge branches solely because they exist. Check ancestry, overlapping files, dependencies, licensing, and CI first.
- Keep unfinished work clearly marked until integrated and tested.
- Delete a feature branch only after its unique changes are present in `main` and its pull request is resolved.

## Licensing

Check the license and provenance of every imported source file before copying or modifying it. The top-level license does not override third-party license obligations. Preserve upstream notices and attribution.
