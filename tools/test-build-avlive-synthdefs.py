#!/usr/bin/env python3
"""Regression tests for the bounded AV-Live SynthDef build script."""
from pathlib import Path
import contextlib
import importlib.util
import io
import struct
import subprocess
import tempfile
import unittest
from unittest.mock import patch


SCRIPT = Path(__file__).with_name("build-avlive-synthdefs.py")
SPEC = importlib.util.spec_from_file_location("build_avlive_synthdefs", SCRIPT)
BUILDER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(BUILDER)

VALIDATOR_SCRIPT = Path(__file__).with_name("test-avlive-synthdefs.py")
VALIDATOR_SPEC = importlib.util.spec_from_file_location(
    "test_avlive_synthdefs", VALIDATOR_SCRIPT)
VALIDATOR = importlib.util.module_from_spec(VALIDATOR_SPEC)
VALIDATOR_SPEC.loader.exec_module(VALIDATOR)


def source_for(names):
    lines = ['(', 'var outputDirectory = "AVLIVE_OUTPUT_DIRECTORY";']
    for name in names:
        lines.extend((
            f"SynthDef(\\{name}, {{",
            "    |out=0| Out.ar(out, Silent.ar(2))",
            "}).writeDefFile(outputDirectory);",
        ))
    lines.append(")")
    return "\n".join(lines)


def synthdef_fixture(version):
    def pstring(value):
        encoded = value.encode("utf-8")
        return struct.pack(">B", len(encoded)) + encoded

    count_format = ">i" if version >= 2 else ">H"
    index_format = ">i" if version >= 2 else ">h"
    graph_body = (
        pstring("Fixture")
        + struct.pack(count_format, 0)  # constant count
        + struct.pack(count_format, 1)  # parameter count
        + struct.pack(">f", 0.5)
        + struct.pack(count_format, 1)  # named control count
        + pstring("out")
        + struct.pack(index_format, 0)
        + struct.pack(count_format, 1)  # UGen count
        + pstring("Out")
        + struct.pack(">B", 2)  # audio rate
        + struct.pack(count_format, 3)  # input count
        + struct.pack(count_format, 0)  # output count
        + struct.pack(">h", 0)  # special index
        + b"".join(
            struct.pack(index_format, source) +
            struct.pack(index_format, output)
            for source, output in ((-1, 0), (-1, 0), (-1, 0))
        )
        + struct.pack(">H", 0)  # variant count
    )
    if version >= 3:
        graph_body += struct.pack(">ii", 0, 0) + struct.pack(">fi", 1.0, 0)
        graph = struct.pack(">i", len(graph_body) + 4) + graph_body
    else:
        graph = graph_body
    return b"SCgf" + struct.pack(">iH", version, 1) + graph


class AVLiveSynthDefBuilderTests(unittest.TestCase):
    def test_build_script_uses_file_payload_and_marks_each_definition(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp) / "source.scd"
            source.write_text(source_for(BUILDER.NAMES), encoding="utf-8")
            output = Path(temp) / "portable" / "SynthDefs"
            script = BUILDER.make_build_script(output, source)

        self.assertIn(output.resolve().as_posix(), script)
        self.assertTrue(script.endswith("0.exit;\n)\n"))
        self.assertEqual(script.count("DEXTER_AVLIVE_BEGIN:"), len(BUILDER.NAMES))
        self.assertEqual(script.count("DEXTER_AVLIVE_DONE:"), len(BUILDER.NAMES))
        positions = [
            script.index(f"DEXTER_AVLIVE_BEGIN:{name}")
            for name in BUILDER.NAMES
        ]
        self.assertEqual(positions, sorted(positions))

    def test_build_script_contains_only_the_requested_batch(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp) / "source.scd"
            source.write_text(source_for(BUILDER.NAMES), encoding="utf-8")
            output = Path(temp) / "portable" / "SynthDefs"
            batch = BUILDER.NAMES[4:8]
            script = BUILDER.make_build_script(output, source, batch)

        for name in batch:
            self.assertIn(f"DEXTER_AVLIVE_BEGIN:{name}", script)
            self.assertIn(f"DEXTER_AVLIVE_DONE:{name}", script)
            self.assertIn(f"SynthDef(\\{name}", script)
        for name in BUILDER.NAMES[:4] + BUILDER.NAMES[8:]:
            self.assertNotIn(f"DEXTER_AVLIVE_BEGIN:{name}", script)
            self.assertNotIn(f"SynthDef(\\{name}", script)
        self.assertTrue(script.endswith("0.exit;\n)\n"))

    def test_build_script_rejects_missing_or_reordered_definitions(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp) / "source.scd"
            source.write_text(source_for(BUILDER.NAMES[:-1]), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "source order/names changed"):
                BUILDER.make_build_script(Path(temp) / "out", source)

    def test_abi_checker_parses_synthdef_v2_and_v3(self):
        expected = (
            "Fixture",
            {"out": 0},
            [0.5],
            {"Out"},
            [(2, 3, 0)],
        )
        for version in (2, 3):
            with self.subTest(version=version):
                self.assertEqual(
                    VALIDATOR.inspect_data(synthdef_fixture(version)),
                    expected)

    def test_compiles_small_batches_and_limits_success_output_to_markers(self):
        with tempfile.TemporaryDirectory() as temp:
            output = Path(temp) / "out"
            scripts = []

            def fake_run(args, **kwargs):
                script = Path(args[2]).read_text(encoding="utf-8")
                scripts.append(script)
                names = [
                    name for name in BUILDER.NAMES
                    if f"DEXTER_AVLIVE_BEGIN:{name}" in script
                ]
                markers = [
                    marker
                    for name in names
                    for marker in (
                        f"[DEXTER_AVLIVE_BEGIN:{name}]",
                        f"[DEXTER_AVLIVE_DONE:{name}]",
                    )
                ]
                return subprocess.CompletedProcess(
                    args=args,
                    returncode=0,
                    stdout="routine sclang noise\n" + "\n".join(markers),
                    stderr="",
                )

            stdout = io.StringIO()
            with patch.object(BUILDER.subprocess, "run", side_effect=fake_run) as run, \
                    contextlib.redirect_stdout(stdout):
                log = BUILDER.compile_bundle(
                    output, "sclang.exe", 300, batch_size=4)

        self.assertEqual(run.call_count, 5)
        self.assertEqual(len(scripts), 5)
        self.assertEqual(scripts[0].count("DEXTER_AVLIVE_BEGIN:"), 4)
        self.assertEqual(scripts[-1].count("DEXTER_AVLIVE_BEGIN:"), 1)
        self.assertNotIn("routine sclang noise", stdout.getvalue())
        self.assertEqual(len(log.splitlines()), 2 * len(BUILDER.NAMES))
        self.assertIn("batch 5/5", stdout.getvalue())

    def test_sclang_is_invoked_with_script_path_and_bounded_timeout(self):
        with tempfile.TemporaryDirectory() as temp:
            output = Path(temp) / "out"

            def fake_run(args, **kwargs):
                script = Path(args[2]).read_text(encoding="utf-8")
                names = [
                    name for name in BUILDER.NAMES
                    if f"DEXTER_AVLIVE_BEGIN:{name}" in script
                ]
                markers = [
                    marker
                    for name in names
                    for marker in (
                        f"[DEXTER_AVLIVE_BEGIN:{name}]",
                        f"[DEXTER_AVLIVE_DONE:{name}]",
                    )
                ]
                return subprocess.CompletedProcess(
                    args=args,
                    returncode=0,
                    stdout="\n".join(markers) + "\n",
                    stderr="",
                )

            with patch.object(
                    BUILDER.subprocess, "run", side_effect=fake_run) as run:
                log = BUILDER.compile_bundle(
                    output, "sclang.exe", 300, batch_size=4)

        self.assertEqual(run.call_count, 5)
        args = run.call_args.args[0]
        self.assertEqual(args[0], "sclang.exe")
        self.assertEqual(args[1], "-D")
        self.assertEqual(Path(args[2]).name, "build-avlive-synthdefs.scd")
        self.assertNotIn("input", run.call_args.kwargs)
        self.assertEqual(run.call_args.kwargs["timeout"], 300)
        self.assertEqual(len(log.splitlines()), 2 * len(BUILDER.NAMES))

    def test_timeout_surfaces_last_synthdef_progress_marker(self):
        error = subprocess.TimeoutExpired(
            cmd=["sclang.exe"], timeout=42,
            output=b"[DEXTER_AVLIVE_BEGIN:AVLiveErhu]\n",
            stderr=b"warning before stall\n")
        stdout = io.StringIO()
        stderr = io.StringIO()
        with tempfile.TemporaryDirectory() as temp:
            with patch.object(BUILDER.subprocess, "run", side_effect=error):
                with contextlib.redirect_stdout(stdout), \
                        contextlib.redirect_stderr(stderr):
                    with self.assertRaisesRegex(RuntimeError, "42 seconds"):
                        BUILDER.compile_bundle(
                            Path(temp) / "out", "sclang.exe", 42)

        self.assertIn("DEXTER_AVLIVE_BEGIN:AVLiveErhu", stdout.getvalue())
        self.assertIn("warning before stall", stderr.getvalue())


if __name__ == "__main__":
    unittest.main()
