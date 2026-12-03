#!/usr/bin/env python3
"""Regression tests for the bounded AV-Live SynthDef build script."""
from pathlib import Path
import contextlib
import importlib.util
import io
import subprocess
import tempfile
import unittest
from unittest.mock import patch


SCRIPT = Path(__file__).with_name("build-avlive-synthdefs.py")
SPEC = importlib.util.spec_from_file_location("build_avlive_synthdefs", SCRIPT)
BUILDER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(BUILDER)


def source_for(names):
    lines = ['(', 'var outputDirectory = "AVLIVE_OUTPUT_DIRECTORY";']
    lines.extend(
        f"SynthDef(\\{name}, {{ |out=0| Out.ar(out, Silent.ar(2)) "
        f"}}).writeDefFile(outputDirectory);"
        for name in names
    )
    lines.append(")")
    return "\n".join(lines)


class AVLiveSynthDefBuilderTests(unittest.TestCase):
    def test_build_script_uses_file_payload_and_marks_each_definition(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp) / "source.scd"
            source.write_text(source_for(BUILDER.NAMES), encoding="utf-8")
            output = Path(temp) / "portable" / "SynthDefs"
            script = BUILDER.make_build_script(output, source)

        self.assertIn(output.resolve().as_posix(), script)
        self.assertTrue(script.endswith("0.exit;\n"))
        self.assertEqual(script.count("DEXTER_AVLIVE_BEGIN:"), len(BUILDER.NAMES))
        self.assertEqual(script.count("DEXTER_AVLIVE_DONE:"), len(BUILDER.NAMES))
        positions = [
            script.index(f"DEXTER_AVLIVE_BEGIN:{name}")
            for name in BUILDER.NAMES
        ]
        self.assertEqual(positions, sorted(positions))

    def test_build_script_rejects_missing_or_reordered_definitions(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp) / "source.scd"
            source.write_text(source_for(BUILDER.NAMES[:-1]), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "source order/names changed"):
                BUILDER.make_build_script(Path(temp) / "out", source)

    def test_sclang_is_invoked_with_script_path_and_bounded_timeout(self):
        with tempfile.TemporaryDirectory() as temp:
            output = Path(temp) / "out"
            completed = subprocess.CompletedProcess(
                args=["sclang.exe"], returncode=0,
                stdout="compiled\n", stderr="")
            with patch.object(
                    BUILDER.subprocess, "run", return_value=completed) as run:
                log = BUILDER.compile_bundle(output, "sclang.exe", 300)

        run.assert_called_once()
        args = run.call_args.args[0]
        self.assertEqual(args[0], "sclang.exe")
        self.assertEqual(Path(args[1]).name, "build-avlive-synthdefs.scd")
        self.assertNotIn("input", run.call_args.kwargs)
        self.assertEqual(run.call_args.kwargs["timeout"], 300)
        self.assertEqual(log, "compiled\n")

    def test_timeout_surfaces_last_synthdef_progress_marker(self):
        error = subprocess.TimeoutExpired(
            cmd=["sclang.exe"], timeout=42,
            output=b"[DEXTER_AVLIVE_BEGIN:AVLiveKickGabber]\n",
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

        self.assertIn("DEXTER_AVLIVE_BEGIN:AVLiveKickGabber", stdout.getvalue())
        self.assertIn("warning before stall", stderr.getvalue())


if __name__ == "__main__":
    unittest.main()
