#!/usr/bin/env python3
"""Compile the curated AV-Live SynthDefs without rebuilding SuperCollider."""
from pathlib import Path
import json
import os
import argparse
import re
import shutil
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
SYNTHDEFS = ROOT / "spikes" / "vst3-callback" / "Portable" / "SynthDefs"
SOURCE = SYNTHDEFS / "AVLive-Definitions.scd"
NAMES = (
    "AVLiveErhu",
    "AVLiveGuzheng",
    "AVLiveKoto",
    "AVLivePipa",
    "AVLiveShakuhachi",
    "AVLiveHandpan",
    "AVLiveTabla",
    "AVLiveTaiko",
    "AVLiveReese",
    "AVLiveHooverBass",
    "AVLiveKickGabber",
    "AVLiveSnareGated",
    "AVLivePlateFX",
    "AVLiveSpringFX",
    "AVLiveMoogFilterFX",
    "AVLiveMS20FilterFX",
    "AVLiveLadderFilterFX",
)
DEFAULT_TIMEOUT_SECONDS = 300
MAX_TIMEOUT_SECONDS = 600


def _output_text(value):
    if value is None:
        return ""
    if isinstance(value, bytes):
        return value.decode("utf-8", errors="replace")
    return str(value)


def make_build_script(output_dir, source_path=SOURCE):
    """Create a file-based sclang script with progress around every SynthDef."""
    source_lines = Path(source_path).read_text(encoding="utf-8").splitlines()
    script_lines = []
    found = []
    active = None

    for line in source_lines:
        match = re.match(r"^\s*SynthDef\(\\([A-Za-z0-9_]+)\s*,", line)
        if match:
            if active:
                raise ValueError(
                    f"{active} has no matching writeDefFile call before "
                    f"{match.group(1)}")
            name = match.group(1)
            if name not in NAMES:
                raise ValueError(f"Unexpected AV-Live SynthDef: {name}")
            found.append(name)
            active = name
            script_lines.append(
                f'("[DEXTER_AVLIVE_BEGIN:{name}]").postln;')

        script_lines.append(line)
        if active and line.rstrip().endswith(
                ".writeDefFile(outputDirectory);"):
            script_lines.append(
                f'("[DEXTER_AVLIVE_DONE:{active}]").postln;')
            active = None

    if active:
        raise ValueError(f"{active} has no matching writeDefFile call")
    if tuple(found) != NAMES:
        raise ValueError(
            "AV-Live SynthDef source order/names changed: "
            f"expected {NAMES}, found {tuple(found)}")

    expression = "\n".join(script_lines)
    placeholder = '"AVLIVE_OUTPUT_DIRECTORY"'
    if expression.count(placeholder) != 1:
        raise ValueError("AV-Live source must contain one output-directory marker")
    expression = expression.replace(
        placeholder,
        json.dumps(Path(output_dir).resolve().as_posix()),
    )
    return expression + "\n0.exit;\n"


def compile_bundle(output_dir, sclang, timeout_seconds):
    Path(output_dir).mkdir(parents=True, exist_ok=True)
    env = dict(
        os.environ,
        QT_QPA_PLATFORM="minimal",
        QT_QUICK_BACKEND="software",
        QT_OPENGL="software",
        QTWEBENGINE_DISABLE_SANDBOX="1",
    )
    build_file = Path(output_dir) / "build-avlive-synthdefs.scd"
    build_file.write_text(
        make_build_script(output_dir),
        encoding="utf-8",
    )
    try:
        result = subprocess.run(
            [str(sclang), str(build_file)],
            capture_output=True,
            text=True,
            env=env,
            cwd=str(Path(sclang).resolve().parent),
            timeout=timeout_seconds,
        )
    except subprocess.TimeoutExpired as exc:
        stdout = _output_text(exc.stdout or exc.output)
        stderr = _output_text(exc.stderr)
        if stdout:
            print("Partial sclang stdout before timeout:\n" + stdout)
        if stderr:
            print("Partial sclang stderr before timeout:\n" + stderr,
                  file=sys.stderr)
        raise RuntimeError(
            f"pinned sclang did not compile the AV-Live definitions within "
            f"{timeout_seconds} seconds; partial output is shown above"
        ) from exc
    output = result.stdout + result.stderr
    if output:
        print(output, end="" if output.endswith("\n") else "\n", flush=True)
    if result.returncode or "ERROR:" in output:
        raise RuntimeError("sclang failed to compile AV-Live definitions:\n" +
                           output[-8000:])
    return output


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--sclang", default=shutil.which("sclang"))
    parser.add_argument("--output", type=Path, default=SYNTHDEFS)
    parser.add_argument(
        "--timeout-seconds", type=int, default=DEFAULT_TIMEOUT_SECONDS,
        help=f"bounded sclang session timeout (max {MAX_TIMEOUT_SECONDS})")
    args = parser.parse_args()
    if not args.sclang:
        raise SystemExit("sclang is needed only to rebuild this SynthDef pack")
    if not 1 <= args.timeout_seconds <= MAX_TIMEOUT_SECONDS:
        raise SystemExit(
            f"--timeout-seconds must be between 1 and {MAX_TIMEOUT_SECONDS}")
    with tempfile.TemporaryDirectory(prefix="dexter-avlive-synthdefs-") as temp:
        compiled = Path(temp)
        print(
            f"Compiling {len(NAMES)} AV-Live SynthDefs in one pinned sclang "
            f"script-file session (timeout {args.timeout_seconds}s).",
            flush=True)
        compile_bundle(compiled, args.sclang, args.timeout_seconds)
        missing = [
            name for name in NAMES
            if not (compiled / f"{name}.scsyndef").is_file()
        ]
        if missing:
            raise RuntimeError("sclang did not emit: " + ", ".join(missing))
        unexpected = sorted(
            path.name for path in compiled.glob("*.scsyndef")
            if path.stem not in NAMES
        )
        if unexpected:
            raise RuntimeError("Unexpected SynthDefs: " + ", ".join(unexpected))
        args.output.mkdir(parents=True, exist_ok=True)
        for name in NAMES:
            source = compiled / f"{name}.scsyndef"
            data = source.read_bytes()
            if not data.startswith(b"SCgf") or len(data) < 128:
                raise RuntimeError(f"{source.name} is not a valid SynthDef file")
        for name in NAMES:
            target = args.output / f"{name}.scsyndef"
            shutil.copy2(compiled / target.name, target)
            print(f"{target.name}: {target.stat().st_size} bytes")


if __name__ == "__main__":
    main()
