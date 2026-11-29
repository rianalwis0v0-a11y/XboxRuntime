# FATX and XDVDFS DLL-to-driver conversion

## Scope

The existing `modules/fatx` and `modules/xdvdfs` DLLs are functional user-mode implementations. They are the reference behavior and must not be replaced by stub drivers. This port creates two distinct filesystem drivers:

- FATX: writable volume driver (writes must be gated and tested; never enable writes on an Xbox system disk by default).
- XDVDFS: read-only optical filesystem driver.

## Important architecture distinction

A kernel filesystem driver (FSD) is not a device-control driver. It must register with the Windows I/O Manager as a filesystem, recognize volume/device mount requests, create volume objects, handle filesystem IRPs (create, close, cleanup, read, query information, directory enumeration, volume information, etc.), and coordinate with the storage stack. The current `XboxXdvdfsReader` prototype only exposes a raw-sector IOCTL and is **not** an FSD.

## Existing DLL API-to-driver work map

### FATX reference (`modules/fatx/include/fatx.cpp`)

- `FATX_OpenVolumeW`: replace HANDLE/file-based backend with volume/device attachment and bounded block reads.
- `FATX_OpenImageReadWriteW`: user-mode image convenience API; not a kernel driver entry point.
- `FATX_GetInfo`: volume information IRP.
- `FATX_ListDirectoryW`: directory enumeration IRPs / internal directory iterator.
- `FATX_ReadFileW`: IRP_MJ_READ and file-offset handling.
- `FATX_CreateFileW`, `FATX_CreateDirectoryW`: create IRP and directory-entry mutation.
- `FATX_DeleteFileW`, `FATX_RemoveDirectoryW`: cleanup/delete semantics and metadata updates.
- `FATX_RenameW`: rename/link-information handling and FATX metadata transaction.
- `FATX_TruncateFileW`, `FATX_WriteFileW`: end-of-file and write IRPs, allocation-chain updates.
- Preserve the upstream FATX validation behavior, corruption checks, overflow checks, and cache flush ordering.

### XDVDFS reference (`modules/xdvdfs/xdvdfs.cpp`)

- `XDVDFS_OpenImage`: mount validation against the volume's sector device, not a host image file.
- Descriptor validation and directory-tree parser: port into kernel-safe C routines with no stdlib containers/streams.
- `XDVDFS_GetFileInfo`: internal lookup used by create/query-information.
- `XDVDFS_ReadFile`: IRP_MJ_READ with read-only enforcement.
- Directory-tree index: bounded kernel allocations, deterministic cleanup, and validated offset/range arithmetic.
- No write, delete, rename, or format operations are exposed.

## Porting constraints

- Do not include `windows.h`, `fstream`, `std::mutex`, STL containers, or user-mode handles in kernel sources.
- Use kernel primitives, pool allocation with explicit size limits, and storage IRPs/appropriate block-device interfaces.
- All externally controlled offsets, lengths, cluster/sector values, names, and chain traversal must be validated.
- No raw disk writes until FATX mutation is implemented with crash-consistency protections and tested against disposable images.
- Keep parser tests in user mode and add kernel-driver test coverage; tests against real media are opt-in and must not write to media.

## Acceptance criteria (not yet satisfied)

1. Each driver has its own WDK project, entry/registration, device/volume lifecycle, and INF.
2. FATX mounts a test FATX image/partition and supports tested file/dir operations.
3. XDVDFS mounts a test XISO/disc and supports directory traversal and reads only.
4. Both pass regression tests from existing DLL/parser behavior, malformed-image tests, and I/O boundary tests.
5. CI builds drivers on a WDK-equipped runner; binary artifacts are produced only by a successful build.
6. Installation and test procedure uses a disposable VM and correctly signed packages; do not disable Windows security on the user's everyday PC.

## Current status

The current branch contains only the experimental XDVDFS raw-sector bridge plus a diagnostic sector-read client. The actual FATX and XDVDFS filesystem-driver ports are not implemented or compiled yet. This document is the port map and acceptance checklist, not a claim that the conversion is finished.
