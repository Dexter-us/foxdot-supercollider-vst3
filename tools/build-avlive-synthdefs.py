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
DEFAULT_BATCH_SIZE = 4
MAX_BATCH_SIZE = 8
MAX_FAILURE_OUTPUT_CHARS = 8000


def _output_text(value):
    if value is None:
        return ""
    if isinstance(value, bytes):
        return value.decode("utf-8", errors="replace")
    return str(value)


def make_build_script(output_dir, source_path=SOURCE, names=NAMES):
    """Create a file-based sclang script for one ordered subset of SynthDefs."""
    source_lines = Path(source_path).read_text(encoding="utf-8").splitlines()
    requested = tuple(names)
    if not requested or len(set(requested)) != len(requested):
        raise ValueError("Each AV-Live compile batch must contain unique definitions")
    if any(name not in NAMES for name in requested):
        raise ValueError(f"Unexpected AV-Live compile batch: {requested}")
    if requested != tuple(name for name in NAMES if name in requested):
        raise ValueError("AV-Live compile batches must preserve source order")

    prefix = []
    suffix = []
    blocks = {}
    found = []
    active_name = None
    active_lines = []
    pending_lines = []

    for line in source_lines:
        match = re.match(r"^\s*SynthDef\(\\([A-Za-z0-9_]+)\s*,", line)
        if match:
            if active_name:
                raise ValueError(
                    f"{active_name} has no matching writeDefFile call before "
                    f"{match.group(1)}")
            name = match.group(1)
            if name not in NAMES:
                raise ValueError(f"Unexpected AV-Live SynthDef: {name}")
            found.append(name)
            active_name = name
            active_lines = [line]
            pending_lines = []
            continue

        if active_name:
            active_lines.append(line)
            if line.rstrip().endswith(".writeDefFile(outputDirectory);"):
                blocks[active_name] = active_lines
                active_name = None
                active_lines = []
            continue

        if found:
            pending_lines.append(line)
        else:
            prefix.append(line)

    if active_name:
        raise ValueError(f"{active_name} has no matching writeDefFile call")
    if tuple(found) != NAMES:
        raise ValueError(
            "AV-Live SynthDef source order/names changed: "
            f"expected {NAMES}, found {tuple(found)}")
    if not any(line.strip() == ")" for line in pending_lines):
        raise ValueError("AV-Live SynthDef source is missing its closing wrapper")
    suffix = pending_lines

    script_lines = list(prefix)
    for name in requested:
        script_lines.append(f'("[DEXTER_AVLIVE_BEGIN:{name}]").postln;')
        script_lines.extend(blocks[name])
        script_lines.append(f'("[DEXTER_AVLIVE_DONE:{name}]").postln;')
    script_lines.extend(suffix)
    closing_index = next(
        (index for index in range(len(script_lines) - 1, -1, -1)
         if script_lines[index].strip() == ")"),
        None,
    )
    if closing_index is None:
        raise ValueError("AV-Live SynthDef source is missing its closing wrapper")
    script_lines.insert(closing_index, "0.exit;")

    expression = "\n".join(script_lines)
    placeholder = '"AVLIVE_OUTPUT_DIRECTORY"'
    if expression.count(placeholder) != 1:
        raise ValueError("AV-Live source must contain one output-directory marker")
    expression = expression.replace(
        placeholder,
        json.dumps(Path(output_dir).resolve().as_posix()),
    )
    return expression + "\n"


def _progress_markers(output):
    return [
        line.strip() for line in output.splitlines()
        if re.fullmatch(
            r"\[DEXTER_AVLIVE_(?:BEGIN|DONE):[A-Za-z0-9_]+\]",
            line.strip())
    ]


def _print_failure_output(stdout, stderr):
    for label, text in (("sclang stdout", stdout), ("sclang stderr", stderr)):
        if text:
            print(
                f"Last {label} output before failure:\n"
                f"{text[-MAX_FAILURE_OUTPUT_CHARS:]}",
                file=sys.stderr if label.endswith("stderr") else sys.stdout,
                flush=True)


def compile_bundle(output_dir, sclang, timeout_seconds,
                   batch_size=DEFAULT_BATCH_SIZE):
    Path(output_dir).mkdir(parents=True, exist_ok=True)
    if not 1 <= batch_size <= MAX_BATCH_SIZE:
        raise ValueError(
            f"batch_size must be between 1 and {MAX_BATCH_SIZE}")
    env = dict(
        os.environ,
        QT_QPA_PLATFORM="minimal",
        QT_QUICK_BACKEND="software",
        QT_OPENGL="software",
        QTWEBENGINE_DISABLE_SANDBOX="1",
    )
    build_file = Path(output_dir) / "build-avlive-synthdefs.scd"
    batches = [
        NAMES[index:index + batch_size]
        for index in range(0, len(NAMES), batch_size)
    ]
    all_markers = []
    for batch_number, names in enumerate(batches, start=1):
        build_file.write_text(
            make_build_script(output_dir, names=names),
            encoding="utf-8",
        )
        label = f"batch {batch_number}/{len(batches)} ({', '.join(names)})"
        print(
            f"Compiling AV-Live {label}; timeout {timeout_seconds}s.",
            flush=True)
        try:
            result = subprocess.run(
                [str(sclang), "-D", str(build_file)],
                capture_output=True,
                text=True,
                env=env,
                cwd=str(Path(sclang).resolve().parent),
                timeout=timeout_seconds,
            )
        except subprocess.TimeoutExpired as exc:
            stdout = _output_text(exc.stdout or exc.output)
            stderr = _output_text(exc.stderr)
            all_markers.extend(_progress_markers(stdout))
            if all_markers:
                print("\n".join(all_markers), flush=True)
            _print_failure_output(stdout, stderr)
            raise RuntimeError(
                f"pinned sclang timed out compiling AV-Live {label} "
                f"after {timeout_seconds} seconds"
            ) from exc

        stdout = _output_text(result.stdout)
        stderr = _output_text(result.stderr)
        output = stdout + stderr
        markers = _progress_markers(output)
        all_markers.extend(markers)
        if markers:
            print("\n".join(markers), flush=True)
        if result.returncode or "ERROR:" in output:
            _print_failure_output(stdout, stderr)
            raise RuntimeError(
                f"sclang failed compiling AV-Live {label} "
                f"(exit code {result.returncode})")
        expected_markers = [
            marker
            for name in names
            for marker in (
                f"[DEXTER_AVLIVE_BEGIN:{name}]",
                f"[DEXTER_AVLIVE_DONE:{name}]",
            )
        ]
        if markers != expected_markers:
            _print_failure_output(stdout, stderr)
            raise RuntimeError(
                f"sclang exited without completing AV-Live {label}; "
                "definition progress markers were incomplete or out of order")
    return "\n".join(all_markers)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--sclang", default=shutil.which("sclang"))
    parser.add_argument("--output", type=Path, default=SYNTHDEFS)
    parser.add_argument(
        "--timeout-seconds", type=int, default=DEFAULT_TIMEOUT_SECONDS,
        help=f"bounded timeout per sclang batch (max {MAX_TIMEOUT_SECONDS})")
    parser.add_argument(
        "--batch-size", type=int, default=DEFAULT_BATCH_SIZE,
        help=f"SynthDefs per sclang session (max {MAX_BATCH_SIZE})")
    args = parser.parse_args()
    if not args.sclang:
        raise SystemExit("sclang is needed only to rebuild this SynthDef pack")
    if not 1 <= args.timeout_seconds <= MAX_TIMEOUT_SECONDS:
        raise SystemExit(
            f"--timeout-seconds must be between 1 and {MAX_TIMEOUT_SECONDS}")
    if not 1 <= args.batch_size <= MAX_BATCH_SIZE:
        raise SystemExit(
            f"--batch-size must be between 1 and {MAX_BATCH_SIZE}")
    with tempfile.TemporaryDirectory(prefix="dexter-avlive-synthdefs-") as temp:
        compiled = Path(temp)
        compile_bundle(
            compiled, args.sclang, args.timeout_seconds, args.batch_size)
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
