# XBE loader module

The module is split into a portable format layer and a Windows DLL adapter.

- `xbe_format.cpp/.h`: bounded XBE header/section parsing and image mapping.
- `xbe_loader.cpp/.h`: DLL exports, file I/O, lifecycle, and guest-backend handoff.
- `xbe_loader.def`: undecorated exports expected by the runtime module loader.

## Portable parser tests

The format layer has no Windows dependencies. Build and run its tests with a C++17 compiler:

```sh
c++ -std=c++17 -Wall -Wextra -Wpedantic -Werror \
  tests/xbe_format_tests.cpp modules/xbe_loader/xbe_format.cpp \
  -o xbe_format_tests
./xbe_format_tests
```

## Execution backend contract

The loader deliberately refuses to claim a successful launch unless the kernel
registers an `XBE_EXECUTION_BACKEND`. The backend owns guest virtual-memory
reservation, kernel thunk resolution, guest CPU startup, and shutdown. The
loader maps the validated image into the backend-provided contiguous guest
image window; it never calls an Xbox entry point as a Windows function.

The host starts all modules first, then calls the kernel export
`XBE_GetExecutionBackend(XBE_EXECUTION_BACKEND*)` and passes the returned table
to `XBE_RegisterExecutionBackend`. This avoids a startup-order cycle: the kernel
is initialized before the loader DLL is loaded, but the backend is registered
only after both are ready. TLS metadata and the XBE certificate/library-version and non-kernel-import
directory addresses are passed through unchanged. The parser checks import
descriptor structure and TLS callback targets; actual import binding, per-thread
TLS allocation, and callback invocation remain the backend's responsibility.

The parser validates the XBEH header, versioned certificate extent (including
legacy v1), section table and section ranges and names, retail/debug entry-point
and thunk decoding, bounded kernel thunk-table termination, complete bounded
non-kernel import descriptor/name/thunk lists, TLS directory/template/index
ranges, and null-terminated TLS callback arrays whose targets must be executable.
These checks validate structure only: import binding, per-thread TLS allocation,
callback invocation, section page protection, and lazy section reference-count
semantics still belong to the execution backend.
The Windows integration tests load both a synthetic XBE and an NXDK-built
homebrew XBE through the x64 DLL and a fake ABI v2 backend. The NXDK fixture is
built in CI from the pinned XboxDev/nxdk revision and its `samples/hello`
source; the generated `default.xbe` is passed to `LoadXbe`. These tests check
real-file parsing, exact-base reservation requests, section mapping, backend
handoff, and stop/release ordering. The fake backend does not execute Xbox
instructions, so this is not a guest CPU execution test or a retail game boot. The 256-byte RSA signature is retained in the mapped header but is not
cryptographically verified by this module. Header-digest verification,
certificate policy (region/media type), and the Xbox secure-boot decision are
also not implemented; the loader must not treat a structurally valid XBE as
authenticated or retail-compatible.
