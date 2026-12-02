#!/usr/bin/env python3
"""Validate the AV-Live port's compiled names, controls, and core-UGen ABI."""
from pathlib import Path
import struct
import sys


EXPECTED = {
    "AVLiveErhu": ("out freq gate cutoff rq vibratoRate vibratoDepth attack decay sustain release drive amp pan",
                   {"Out", "Pan2", "Saw", "Pulse", "RLPF", "EnvGen"}),
    "AVLiveGuzheng": ("out freq gate bendAmt bendTime cutoff attack decay sustain release drive amp pan",
                      {"Out", "Pan2", "CombC", "WhiteNoise", "EnvGen"}),
    "AVLiveKoto": ("out freq gate cutoff attack decay sustain release drive amp pan",
                   {"Out", "Pan2", "CombC", "WhiteNoise", "EnvGen"}),
    "AVLivePipa": ("out freq gate bendAmt bendTime cutoff attack decay sustain release drive amp pan",
                   {"Out", "Pan2", "CombC", "WhiteNoise", "EnvGen"}),
    "AVLiveShakuhachi": ("out freq gate breathAmt vibratoRate vibratoDepth cutoff attack decay sustain release drive amp pan",
                         {"Out", "Pan2", "SinOsc", "WhiteNoise", "EnvGen"}),
    "AVLiveHandpan": ("out freq gate cutoff attack decay sustain release drive amp pan",
                      {"Out", "Pan2", "SinOsc", "EnvGen"}),
    "AVLiveTabla": ("out freq decay drive amp pan",
                    {"Out", "Pan2", "SinOsc", "WhiteNoise", "EnvGen"}),
    "AVLiveTaiko": ("out freq decay drive amp pan",
                    {"Out", "Pan2", "SinOsc", "Saw", "WhiteNoise", "EnvGen"}),
    "AVLiveReese": ("out freq gate detune cutoff rq attack decay sustain release drive amp pan",
                    {"Out", "Pan2", "Saw", "RLPF", "EnvGen"}),
    "AVLiveHooverBass": ("out freq gate detune cutoff rq attack decay sustain release drive amp pan",
                         {"Out", "Pan2", "Saw", "Pulse", "RLPF", "EnvGen"}),
    "AVLiveKickGabber": ("out freq decay drive click amp pan",
                         {"Out", "Pan2", "SinOsc", "Saw", "WhiteNoise", "EnvGen"}),
    "AVLiveSnareGated": ("out freq decay gateTime amp pan",
                         {"Out", "Pan2", "SinOsc", "WhiteNoise", "CombC", "EnvGen"}),
    "AVLivePlateFX": ("out inbus fx_mix fx_decay fx_damp",
                      {"In", "Out", "FreeVerb2", "XFade2", "Lag"}),
    "AVLiveSpringFX": ("out inbus fx_mix fx_decay",
                       {"In", "Out", "AllpassN", "XFade2", "Lag"}),
    "AVLiveMoogFilterFX": ("out inbus fx_mix fx_freq fx_gain fx_drive",
                           {"In", "Out", "MoogFF", "XFade2", "Lag"}),
    "AVLiveMS20FilterFX": ("out inbus fx_mix fx_freq fx_q fx_drive",
                           {"In", "Out", "RLPF", "XFade2", "Lag"}),
    "AVLiveLadderFilterFX": ("out inbus fx_mix fx_freq fx_q fx_drive",
                             {"In", "Out", "LPF", "RHPF", "XFade2", "Lag"}),
}

STOCK_UGENS = {
    "AllpassN", "BinaryOpUGen", "Clip", "CombC", "Control", "EnvGen",
    "FreeVerb2", "HPF", "In", "LPF", "LFTri", "Lag", "LeakDC",
    "MulAdd", "MoogFF", "Out", "Pan2", "Pulse", "RHPF", "RLPF",
    "SampleRate", "Saw", "SinOsc", "Sum4", "UnaryOpUGen", "WhiteNoise",
    "XFade2",
}


def inspect(path):
    data = path.read_bytes()
    offset = 4
    assert data[:4] == b"SCgf", path

    def read(fmt):
        nonlocal offset
        value = struct.unpack_from(fmt, data, offset)[0]
        offset += struct.calcsize(fmt)
        return value

    def string():
        nonlocal offset
        length = read(">B")
        value = data[offset:offset + length].decode("utf-8")
        offset += length
        return value

    assert read(">i") == 2 and read(">H") == 1
    name = string()
    constants = read(">i")
    offset += constants * 4
    defaults = [read(">f") for _ in range(read(">i"))]
    controls = {}
    for _ in range(read(">i")):
        key = string()
        controls[key] = read(">i")
    units = set()
    out_units = []
    for _ in range(read(">i")):
        unit_name = string()
        units.add(unit_name)
        calculation_rate = read(">B")
        inputs, outputs = read(">i"), read(">i")
        read(">h")
        if unit_name == "Out":
            out_units.append((calculation_rate, inputs, outputs))
        offset += inputs * 8 + outputs
    assert read(">H") == 0 and offset == len(data)
    return name, controls, defaults, units, out_units


def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: test-avlive-synthdefs.py plugin-directory")
    defs = Path(sys.argv[1]).resolve() / "Portable" / "SynthDefs"
    source = (defs / "AVLive-Definitions.scd").read_text(encoding="utf-8")
    attribution = (defs / "AVLive-ATTRIBUTION.txt").read_text(encoding="utf-8")
    assert "GPL-3.0" in source and "GPL-3.0" in attribution
    assert "doneAction: 2" not in source

    for name, (control_text, required_units) in EXPECTED.items():
        path = defs / f"{name}.scsyndef"
        assert path.is_file(), f"missing {path.name}"
        synth_name, controls, defaults, units, out_units = inspect(path)
        names = control_text.split()
        assert synth_name == name, (name, synth_name)
        assert controls == {key: index for index, key in enumerate(names)}, (
            name, controls)
        assert len(defaults) == len(names), (name, len(defaults))
        assert required_units <= units, (name, sorted(required_units - units))
        assert units <= STOCK_UGENS, (name, sorted(units - STOCK_UGENS))
        assert "Out" in units, name
        assert out_units and all(
            rate == 2 and input_count == 3
            for rate, input_count, _ in out_units
        ), (name, out_units)
        if name.endswith("FX"):
            assert {"In", "Out", "XFade2"} <= units, name
        print(f"PASS {name}: {len(names)} controls, stock-UGen SynthDef")


if __name__ == "__main__":
    main()
