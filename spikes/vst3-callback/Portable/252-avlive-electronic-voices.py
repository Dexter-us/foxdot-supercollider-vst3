# Example 252: AV-Live Reese/Hoover basses and gated kick/snare.
# The voices are intentionally quiet; raise amp gradually if needed.
Clock.bpm = 108
Scale.default = Scale.minor

p1 >> userSynth("AVLiveReese", P[0, 0, 3, 5], dur=1, oct=2,
                amp=0.09, pan=-0.2)
p2 >> userSynth("AVLiveHooverBass", P[7, 5, 3, 2], dur=0.5, oct=2,
                amp=0.07, pan=0.2)
p3 >> userSynth("AVLiveKickGabber", P[0, 0, 0, 0], dur=1, oct=2,
                amp=0.06, pan=0)
p4 >> userSynth("AVLiveSnareGated", P[0, 0, 0, 0], dur=1, oct=4,
                amp=0.05, pan=0.1)
