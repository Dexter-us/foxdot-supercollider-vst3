# Example 253: compare the AV-Live-derived spring and plate-style inserts.
# Insert order is left to right. Both effects are stock-SC SynthDefs.
Clock.bpm = 92
Scale.default = Scale.minor

p1 >> userSynth(
    "AVLiveKoto", P[0, 4, 7, 11], dur=0.5, oct=5, amp=0.08,
    effects=[
        ("AVLiveSpringFX", {"fx_mix": 0.22, "fx_decay": 1.5}),
        ("AVLivePlateFX", {"fx_mix": 0.12, "fx_decay": 2.5,
                           "fx_damp": 0.3}),
    ],
)

# Use effects=[] to compare the same notes without the reverb chain.
