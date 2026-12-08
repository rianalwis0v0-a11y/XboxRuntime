# Live USB boot and guest drive namespace

## Target boot flow

XboxRuntime is packaged as one portable directory on a WinPE USB device:

```text
USB:\XboxRuntime\
  StartXboxRuntime.cmd
  boot.exe
  main.dll
  nv2a.dll
  fatx.dll
  input.dll
  xdvdfs.dll
  xbe_loader.dll
  xbe_guest32.exe
  assets\
```

Copy `deployment/winpe/startnet.cmd` into the WinPE image as
`Windows\\System32\\startnet.cmd`. After `wpeinit`, it locates the physical
USB volume and runs `XboxRuntime\\StartXboxRuntime.cmd` automatically. The script identifies the
USB volume from its own path, identifies an internal fixed disk containing
`dashboard.xbe` or `xboxdash.xbe`, and passes those roots to the guest through
environment variables.

## Xbox guest drive letters

These are **guest namespace mappings**, not Windows host drive-letter changes:

| Xbox guest path | Host backing root |
| --- | --- |
| `C:\` | Internal fixed-disk folder containing the dashboard XBE |
| `D:\` / `\\Device\\Cdrom0` | Current title directory (disc extraction directory for the future optical path) |
| `X:\` | Root of the USB device containing the XboxRuntime package |

The guest path translator reads `XBOX_RUNTIME_DASHBOARD_ROOT` and
`XBOX_RUNTIME_BOOT_ROOT`. Windows drive letters are left untouched. This is
important in WinPE because Windows commonly uses `X:\` for its RAM disk; the
physical USB device may have a different Windows letter.

## Current implementation in this branch

- `boot.exe` now locates `main.dll` beside itself.
- `main.dll` now locates runtime modules beside itself.
- Guest path translation maps `C:\` and
  `\\Device\\Harddisk0\\Partition2` to the dashboard root, `D:\` and
  `\\Device\\Cdrom0` to the current title directory, and `X:\` to the
  USB root.
- `StartXboxRuntime.cmd` sets the two backing roots and starts the portable
  launcher.

## Not yet implemented / not accepted

This is a boot-layout and namespace milestone, **not a finished live-USB
console replacement**:

1. The launcher now automatically selects a dashboard XBE from an internal fixed disk and no longer opens the XBE file picker.
2. The launcher now forwards Windows device-arrival notifications and checks
   physical optical drives for an XDVDFS volume containing root `default.xbe`.
3. The XDVDFS reader can open a raw optical-device path, perform sector-aligned
   reads, and extract the disc tree to an HDD-backed cache before launching the
   extracted `default.xbe`; the guest then resolves `D:` against that title tree.
4. Physical-disc support still needs a real Xbox DVD test. Drive firmware,
   media layout, unreadable sectors, and extraction capacity can still prevent
   launch; no physical XDVD has passed acceptance yet.
5. The WinPE image/USB creation workflow and clean-machine boot test are not
   yet supplied.
6. Fullscreen host presentation and title rendering still need end-to-end
   validation; a fullscreen boot window alone does not prove game output.

The leaked kernel is used only to check expected Xbox drive/device semantics.
The implementation remains clean-room and does not copy leaked kernel code.
