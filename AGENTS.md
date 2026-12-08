# Agent instructions for XboxRuntime

## Mission
Build a correct, testable Original Xbox compatibility runtime. Prioritize observable compatibility and measured performance over export counts or unverified code.

## Required workflow
1. Read the relevant module, headers, callers, tests, and CI workflow before editing.
2. Check the current ownership and dependencies of shared files before changing them.
3. Keep changes narrowly scoped. Coordinate shared headers, public interfaces, ABI tables, and CMake changes.
4. Add a regression test for each behavior change. Tests must assert observable results, not merely successful compilation.
5. Run relevant tests and report exact commands and outcomes. Do not claim a test passed unless CI or a local run confirms it.
6. Open pull requests against `main`. Keep unfinished work on feature branches until integrated.

## Engineering rules
- No placeholders, fake success paths, or silent no-op implementations. Unsupported guest APIs and GPU commands must fail explicitly and diagnostically.
- Do not describe an ordinal as supported merely because it has a dispatch route. Correct semantics and tests are required.
- For NV2A, translate commands, state, and shaders to host-GPU operations where supported. Keep CPU work focused on decoding, validation, synchronization, and necessary fallback paths. Do not claim GPU acceleration without profiling evidence.
- Xbox vertex microcode translation is runtime translation; do not rebuild or rewrite the guest XBE as a substitute.
- Preserve guest ABI details: 32-bit pointers, alignment, calling conventions, register semantics, and guest memory bounds.
- Avoid heavyweight dependencies without a measured need.
- Preserve upstream notices and comply with third-party licenses.
- Never commit ROMs, copyrighted game assets, EEPROM dumps, credentials, API keys, tokens, or private user data.

## Free-service constraint
- Do not configure paid model providers, paid APIs, paid runners, or billing-backed services.
- Never add provider keys or other secrets to the repository, workflow files, logs, or pull requests.

## Build and test
Read the current GitHub Actions workflow before assuming a command or target is valid. Run the narrowest relevant test locally, then verify CI on the PR. Report failures honestly; do not mark skipped tests as passed.

## Pull request requirements
Every PR must state:
- the behavior changed and modules touched;
- shared interface or ABI changes;
- tests added and exact commands run;
- CI run link and result;
- known limitations and unsupported cases;
- performance measurements when claiming an optimization.

Keep PRs small enough to review. Integration owns cross-module changes and resolves conflicts; tests must pass before merge.
