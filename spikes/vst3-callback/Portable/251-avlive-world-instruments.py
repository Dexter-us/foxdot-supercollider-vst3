# Example 251: curated AV-Live world-instrument voices.
# Change one line at a time to compare the plucked, bowed, wind, and drum sounds.
Clock.bpm = 92
Scale.default = Scale.minor

p1 >> userSynth("AVLiveErhu", P[0, 2, 4, 7], dur=1, oct=5,
               amp=0.09, pan=-0.55)
p2 >> userSynth("AVLiveGuzheng", P[0, 7, 3, 10], dur=0.5, oct=5,
               amp=0.08, pan=-0.25)
p3 >> userSynth("AVLiveKoto", P[0, 4, 7, 11], dur=0.5, oct=5,
               amp=0.07, pan=0.2)
p4 >> userSynth("AVLivePipa", P[7, 4, 2, 0], dur=1, oct=4,
               amp=0.08, pan=0.5)
p5 >> userSynth("AVLiveShakuhachi", P[0, 2, 5, 7], dur=2, oct=5,
               amp=0.08, pan=0.35)
p6 >> userSynth("AVLiveHandpan", P[0, 3, 7, 10], dur=1, oct=4,
               amp=0.07, pan=-0.4)
p7 >> userSynth("AVLiveTabla", P[0, 2, 0, 3], dur=1, oct=4,
               amp=0.08, pan=-0.2)
p8 >> userSynth("AVLiveTaiko", P[0, 0, 3, 0], dur=2, oct=3,
               amp=0.07, pan=0.25)
