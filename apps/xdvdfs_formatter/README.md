# XboxRuntime XDVDFS Formatter

Windows desktop utility for creating XDVDFS/XISO images from a selected folder.

## Scope (initial implementation)

- Select a source folder and output image path.
- Use the upstream `xdvdfs-cli pack` command to author a valid Xbox XDVDFS image.
- Show command output and completion status.
- Does **not** claim to format blank optical media directly; DVD burning/finalization is a separate future feature.
- Does not modify or replace the existing XDVDFS reader module or kernel driver work.

## Build

Requires Windows and .NET 8 SDK:

```powershell
dotnet build .\XboxRuntime.XdvdfsFormatter.csproj
dotnet run --project .\XboxRuntime.XdvdfsFormatter.csproj
```

## Runtime dependency

The initial GUI expects `xdvdfs-cli.exe` (the upstream xdvdfs CLI) to be available on PATH, or beside the formatter executable. It invokes `xdvdfs-cli pack <source-folder> <output-image>` without a shell. The CLI dependency is not bundled yet.

Upstream CLI documentation: https://github.com/antangelo/xdvdfs

## Safety

- Image creation only; no destructive optical-drive operations in this initial version.
- Output image must be outside the source folder.
- Existing output files require explicit confirmation before overwrite.
- Use only files you have rights to copy or create.
