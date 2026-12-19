#!/usr/bin/env python3
"""Hash-keyed XboxRecomp AOT source-generation driver for XboxRuntime.

This intentionally stops at generated C. It does not claim to produce a
loadable XboxRuntime title DLL until the upstream runtime is adapted to the
static_recomp plugin ABI and the Xbox address-space contract is implemented.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
from datetime import datetime, timezone

PINNED_XBOXRECOMP = "343b6d8901723b37ce568b2418c5df4e1fe1d223"


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def run_step(label: str, command: list[str], cwd: Path) -> None:
    print(f"\n== {label} ==", flush=True)
    print("+ " + subprocess.list2cmdline(command), flush=True)
    subprocess.run(command, cwd=cwd, check=True)


def require_file(path: Path, label: str) -> None:
    if not path.is_file() or path.stat().st_size == 0:
        raise RuntimeError(f"{label} was not produced: {path}")


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Generate hash-bound XboxRecomp C sources for XboxRuntime."
    )
    parser.add_argument("xbe", type=Path, help="Original Xbox default.xbe")
    parser.add_argument("--xboxrecomp", type=Path,
                        default=Path("third_party/xboxrecomp"),
                        help="Pinned xboxrecomp checkout/submodule")
    parser.add_argument("--output", type=Path, default=Path("build/static-recomp"),
                        help="Output root (a SHA-256 subdirectory is created)")
    parser.add_argument("--game-name", default=None)
    parser.add_argument("--split", type=int, default=500)
    parser.add_argument("--max-funcs", type=int, default=None,
                        help="Optional development limit; omit for all functions")
    parser.add_argument("--python", default=sys.executable)
    args = parser.parse_args()

    xbe = args.xbe.resolve()
    recomp = args.xboxrecomp.resolve()
    output_root = args.output.resolve()
    if not xbe.is_file():
        parser.error(f"XBE does not exist: {xbe}")
    if args.split < 1:
        parser.error("--split must be positive")
    if not (recomp / "tools" / "recomp" / "__main__.py").is_file():
        parser.error(f"not an xboxrecomp checkout: {recomp}")

    xbe_hash = sha256_file(xbe)
    work = output_root / xbe_hash
    disasm_dir = work / "disasm"
    func_id_dir = work / "func_id"
    abi_dir = work / "abi"
    recomp_dir = work / "generated"
    for directory in (disasm_dir, func_id_dir, abi_dir, recomp_dir):
        directory.mkdir(parents=True, exist_ok=True)

    py = args.python
    common = [py, "-m"]
    run_step("1/4 XBE disassembly", common + [
        "tools.disasm", str(xbe), "--output", str(disasm_dir), "--force"
    ], recomp)
    functions = disasm_dir / "functions.json"
    strings = disasm_dir / "strings.json"
    xrefs = disasm_dir / "xrefs.json"
    for p, name in ((functions, "function database"),
                    (strings, "string database"), (xrefs, "xref database")):
        require_file(p, name)

    run_step("2/4 function classification", common + [
        "tools.func_id", str(xbe),
        "--functions", str(functions),
        "--strings", str(strings),
        "--xrefs", str(xrefs),
        "--output", str(func_id_dir),
    ], recomp)
    identified = func_id_dir / "identified_functions.json"
    require_file(identified, "function classification")

    run_step("3/4 ABI analysis", common + [
        "tools.abi_analysis", str(xbe),
        "--disasm-dir", str(disasm_dir),
        "--func-id-dir", str(func_id_dir),
        "--output-dir", str(abi_dir),
    ], recomp)
    abi = abi_dir / "abi_functions.json"
    require_file(abi, "ABI analysis")

    command = common + [
        "tools.recomp", str(xbe), "--all",
        "--split", str(args.split),
        "--gen-dir", str(recomp_dir),
        "--output-dir", str(work / "recomp-metadata"),
        "--disasm-dir", str(disasm_dir),
        "--func-id-dir", str(func_id_dir),
        "--abi-dir", str(abi_dir),
        "--header",
    ]
    if args.game_name:
        command += ["--game-name", args.game_name]
    if args.max_funcs is not None:
        command += ["--max-funcs", str(args.max_funcs)]
    run_step("4/4 x86-to-C translation", command, recomp)

    generated = sorted(recomp_dir.glob("*.c"))
    header = recomp_dir / "recomp_funcs.h"
    if not generated:
        raise RuntimeError("recompiler produced no C source files")
    require_file(header, "generated function header")

    manifest = {
        "format": "xboxruntime-static-recomp-source-v1",
        "status": "generated-c-only-not-loadable",
        "xbe": xbe.name,
        "xbe_sha256": xbe_hash,
        "xboxrecomp_revision_required": PINNED_XBOXRECOMP,
        "xboxrecomp_path": str(recomp),
        "generated_at_utc": datetime.now(timezone.utc).isoformat(),
        "pipeline": [
            "tools.disasm", "tools.func_id", "tools.abi_analysis",
            "tools.recomp --all",
        ],
        "outputs": [str(p.relative_to(work)) for p in generated] +
                   [str(header.relative_to(work))],
        "source_count": len(generated),
        "split_functions": args.split,
        "max_functions_limit": args.max_funcs,
        "limitations": [
            "This is generated C, not a title DLL.",
            "No XboxRuntime plugin adapter is emitted yet.",
            "No native x64 Xbox kernel import/data bridge is emitted yet.",
            "No exact Xbox virtual-address map is reserved by this tool.",
            "Do not load or execute this output as a game.",
        ],
    }
    manifest_path = work / "static-recomp-manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n",
                             encoding="utf-8")
    print(f"\nGenerated {len(generated)} C files.")
    print(f"XBE SHA-256: {xbe_hash}")
    print(f"Manifest: {manifest_path}")
    print("STATUS: source generation only; not executable in XboxRuntime.")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except subprocess.CalledProcessError as exc:
        print(f"ERROR: pipeline step failed with exit code {exc.returncode}",
              file=sys.stderr)
        raise SystemExit(exc.returncode or 1)
    except (OSError, RuntimeError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        raise SystemExit(1)
