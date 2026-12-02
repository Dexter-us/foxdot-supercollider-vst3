# Example 254: compare three AV-Live-derived resonant filter styles.
# Select one player at a time to compare the timbre at the same notes.
Clock.bpm = 104
Scale.default = Scale.minor

p1 >> userSynth(
    "AVLiveReese", P[0, 3, 7, 10], dur=0.5, oct=2, amp=0.08,
    effects=[("AVLiveMoogFilterFX", {
        "fx_mix": 0.65, "fx_freq": 900, "fx_gain": 2.4, "fx_drive": 1.2
    })],
)

p2 >> userSynth(
    "AVLiveReese", P[0, 3, 7, 10], dur=0.5, oct=2, amp=0.08,
    effects=[("AVLiveMS20FilterFX", {
        "fx_mix": 0.65, "fx_freq": 900, "fx_q": 2.5, "fx_drive": 1.2
    })],
)

p3 >> userSynth(
    "AVLiveReese", P[0, 3, 7, 10], dur=0.5, oct=2, amp=0.08,
    effects=[("AVLiveLadderFilterFX", {
        "fx_mix": 0.65, "fx_freq": 900, "fx_q": 2.0, "fx_drive": 1.2
    })],
)
