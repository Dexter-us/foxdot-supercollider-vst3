// SPDX-License-Identifier: GPL-3.0
// AV-Live selected SynthDef adaptations for Dexter/FoxDot.
// Upstream: https://github.com/electron-rare/AV-Live
// Original source paths are listed in AVLive-ATTRIBUTION.txt.
// Adaptations route through `out`, use player-local stereo inputs for inserts,
// omit AV-Live's global sidechain/master-bus wiring, and leave node lifetime
// to the host. All definitions use stock SuperCollider UGens.
(
var outputDirectory = "AVLIVE_OUTPUT_DIRECTORY";

// World instruments: adapted from sound_algo/synth/world/.
SynthDef(\AVLiveErhu, {
    |out=0, freq=440, gate=1, cutoff=2500, rq=0.4,
     vibratoRate=5.5, vibratoDepth=0.015, attack=0.05, decay=0.1,
     sustain=0.6, release=0.3, drive=1.3, amp=0.18, pan=0|
    var safeFreq = freq.clip(20, SampleRate.ir * 0.45);
    var vibPhase = EnvGen.kr(Env([0, 0, 1], [0.1, 0.3])) * pi;
    var vibFreq = safeFreq * (1 + (SinOsc.kr(vibratoRate.clip(0.1, 12),
        vibPhase) * vibratoDepth.clip(0, 0.08)));
    var sig = (Saw.ar(vibFreq) * 0.6) +
        (Pulse.ar(vibFreq * 1.005, 0.4) * 0.4);
    var env = EnvGen.kr(Env.adsr(attack, decay, sustain, release), gate);
    sig = RLPF.ar(sig, cutoff.clip(40, SampleRate.ir * 0.45),
        rq.clip(0.05, 1));
    sig = (sig * drive.clip(0.2, 4)).tanh / drive.clip(0.2, 4).sqrt;
    Out.ar(out, Pan2.ar(sig * env * amp, pan));
}).writeDefFile(outputDirectory);

SynthDef(\AVLiveGuzheng, {
    |out=0, freq=220, gate=1, bendAmt=0.025, bendTime=0.3,
     cutoff=5500, attack=0.001, decay=0.05, sustain=0, release=1.5,
     drive=1.1, amp=0.22, pan=0|
    var safeFreq = freq.clip(20, SampleRate.ir * 0.45);
    var bentFreq = safeFreq * (1 + EnvGen.kr(
        Env([bendAmt.clip(0, 0.12), 0], [bendTime.clip(0.01, 1)], -2)));
    var exciter = WhiteNoise.ar(0.6) * EnvGen.kr(Env.perc(0.0005, 0.003));
    var ks = LeakDC.ar(CombC.ar(exciter, 0.05,
        bentFreq.reciprocal.clip(0.00005, 0.05), 4));
    var harm = LeakDC.ar(CombC.ar(exciter * 0.25, 0.05,
        (bentFreq * 1.5).reciprocal.clip(0.00005, 0.05), 2));
    var sig = LPF.ar(ks + harm, cutoff.clip(40, SampleRate.ir * 0.45));
    var env = EnvGen.kr(Env.adsr(attack, decay, sustain, release), gate);
    sig = (sig * drive.clip(0.2, 4)).tanh / drive.clip(0.2, 4).sqrt;
    Out.ar(out, Pan2.ar(sig * env * amp, pan));
}).writeDefFile(outputDirectory);

SynthDef(\AVLiveKoto, {
    |out=0, freq=220, gate=1, cutoff=6000, attack=0.001, decay=0.04,
     sustain=0, release=0.6, drive=1.2, amp=0.22, pan=0|
    var safeFreq = freq.clip(20, SampleRate.ir * 0.45);
    var exciter = WhiteNoise.ar(0.6) * EnvGen.kr(Env.perc(0.0005, 0.003));
    var ks = LeakDC.ar(CombC.ar(exciter, 0.05,
        safeFreq.reciprocal.clip(0.00005, 0.05), 3));
    var harm = LeakDC.ar(CombC.ar(exciter * 0.3, 0.05,
        (safeFreq * 2).reciprocal.clip(0.00005, 0.05), 1.5));
    var sig = LPF.ar(ks + harm, cutoff.clip(40, SampleRate.ir * 0.45));
    var env = EnvGen.kr(Env.adsr(attack, decay, sustain, release), gate);
    sig = (sig * drive.clip(0.2, 4)).tanh / drive.clip(0.2, 4).sqrt;
    Out.ar(out, Pan2.ar(sig * env * amp, pan));
}).writeDefFile(outputDirectory);

SynthDef(\AVLivePipa, {
    |out=0, freq=330, gate=1, bendAmt=0.04, bendTime=0.08,
     cutoff=4500, attack=0.001, decay=0.06, sustain=0, release=0.4,
     drive=1.5, amp=0.22, pan=0|
    var safeFreq = freq.clip(20, SampleRate.ir * 0.45);
    var bentFreq = safeFreq * (1 + EnvGen.kr(
        Env([bendAmt.clip(0, 0.15), 0], [bendTime.clip(0.01, 0.5)], -3)));
    var exciter = WhiteNoise.ar(0.7) * EnvGen.kr(Env.perc(0.0005, 0.004));
    var ks = LeakDC.ar(CombC.ar(exciter, 0.05,
        bentFreq.reciprocal.clip(0.00005, 0.05), 1.8));
    var sig = LPF.ar(ks, cutoff.clip(40, SampleRate.ir * 0.45));
    var env = EnvGen.kr(Env.adsr(attack, decay, sustain, release), gate);
    sig = (sig * drive.clip(0.2, 4)).tanh;
    Out.ar(out, Pan2.ar(sig * env * amp, pan));
}).writeDefFile(outputDirectory);

SynthDef(\AVLiveShakuhachi, {
    |out=0, freq=440, gate=1, breathAmt=0.25, vibratoRate=4.5,
     vibratoDepth=0.018, cutoff=3000, attack=0.12, decay=0.1,
     sustain=0.7, release=0.4, drive=1, amp=0.18, pan=0|
    var safeFreq = freq.clip(20, SampleRate.ir * 0.45);
    var bendEnv = EnvGen.kr(Env([0.97, 1], [0.08], -2));
    var vibPhase = EnvGen.kr(Env([0, 0, 1], [0.3, 0.4])) * pi;
    var vibFreq = safeFreq * bendEnv *
        (1 + (SinOsc.kr(vibratoRate.clip(0.1, 12), vibPhase) *
            vibratoDepth.clip(0, 0.08)));
    var body = SinOsc.ar(vibFreq) +
        (SinOsc.ar(vibFreq * 2) * 0.18) +
        (SinOsc.ar(vibFreq * 3) * 0.06);
    var breath = HPF.ar(WhiteNoise.ar, 2000) *
        breathAmt.clip(0, 1) * EnvGen.kr(Env([0.4, 1, 0.5], [0.05, 0.5]));
    var sig = LPF.ar(body + breath, cutoff.clip(40, SampleRate.ir * 0.45));
    var env = EnvGen.kr(Env.adsr(attack, decay, sustain, release), gate);
    sig = (sig * drive.clip(0.2, 4)).tanh;
    Out.ar(out, Pan2.ar(sig * env * amp, pan));
}).writeDefFile(outputDirectory);

SynthDef(\AVLiveHandpan, {
    |out=0, freq=220, gate=1, cutoff=5000, attack=0.001, decay=0.05,
     sustain=0, release=1.5, drive=1.1, amp=0.22, pan=0|
    var safeFreq = freq.clip(20, SampleRate.ir * 0.45);
    var partials = [1, 2, 3, 4];
    var sig = Mix.fill(partials.size, { |i|
        SinOsc.ar(safeFreq * partials[i]) *
            (1 / ((i * 1.5) + 1)) *
            EnvGen.kr(Env.perc(0.001,
                release.clip(0.05, 4) * (1 - (i * 0.15)), 1, -4));
    });
    var env = EnvGen.kr(Env.adsr(attack, decay, sustain, release), gate);
    sig = LPF.ar(sig, cutoff.clip(40, SampleRate.ir * 0.45));
    sig = LeakDC.ar((sig * drive.clip(0.2, 4)).tanh);
    Out.ar(out, Pan2.ar(sig * env * amp, pan));
}).writeDefFile(outputDirectory);

SynthDef(\AVLiveTabla, {
    |out=0, freq=220, decay=0.18, drive=1.3, amp=0.4, pan=0|
    var safeFreq = freq.clip(20, SampleRate.ir * 0.45);
    var pEnv = EnvGen.kr(Env([safeFreq * 3, safeFreq], [0.02], -4));
    var body = SinOsc.ar(pEnv) + (SinOsc.ar(pEnv * 1.5) * 0.2);
    var slap = HPF.ar(WhiteNoise.ar, 2500) *
        EnvGen.kr(Env.perc(0.001, 0.012));
    var sig = body + (slap * 0.5);
    var env = EnvGen.kr(Env.perc(0.002, decay.clip(0.02, 1), curve: -4));
    sig = LeakDC.ar((sig * drive.clip(0.2, 4)).tanh) * env * amp;
    Out.ar(out, Pan2.ar(sig, pan));
}).writeDefFile(outputDirectory);

SynthDef(\AVLiveTaiko, {
    |out=0, freq=70, decay=0.6, drive=1.4, amp=0.5, pan=0|
    var safeFreq = freq.clip(20, SampleRate.ir * 0.45);
    var pEnv = EnvGen.kr(Env([safeFreq * 1.5, safeFreq], [0.04], -3));
    var body = SinOsc.ar(pEnv) + (Saw.ar(pEnv) * 0.15);
    var skin = HPF.ar(WhiteNoise.ar, 800) *
        EnvGen.kr(Env.perc(0.001, 0.04));
    var sig = body + (skin * 0.4);
    var env = EnvGen.kr(Env.perc(0.003, decay.clip(0.03, 2), curve: -3));
    sig = LeakDC.ar((sig * drive.clip(0.2, 4)).tanh) * env * amp;
    Out.ar(out, Pan2.ar(sig, pan));
}).writeDefFile(outputDirectory);

// Electronic voices: adapted from sound_algo/synth/bass/ and /drums/.
SynthDef(\AVLiveReese, {
    |out=0, freq=55, gate=1, detune=0.012, cutoff=800, rq=0.4,
     attack=0.005, decay=0.1, sustain=0.7, release=0.2,
     drive=2.5, amp=0.35, pan=0|
    var safeFreq = freq.clip(20, SampleRate.ir * 0.45);
    var spread = detune.clip(0, 0.05);
    var sig = (Saw.ar(safeFreq * (1 - spread)) * 0.5) +
        (Saw.ar(safeFreq * (1 + spread)) * 0.5) +
        (Saw.ar(safeFreq * 0.5) * 0.3);
    var env = EnvGen.kr(Env.adsr(attack, decay, sustain, release), gate);
    sig = RLPF.ar(sig, cutoff.clip(40, SampleRate.ir * 0.45),
        rq.clip(0.05, 1));
    sig = LeakDC.ar((sig * drive.clip(0.2, 8)).tanh /
        drive.clip(0.2, 8).sqrt) * env * amp;
    Out.ar(out, Pan2.ar(sig, pan));
}).writeDefFile(outputDirectory);

SynthDef(\AVLiveHooverBass, {
    |out=0, freq=110, gate=1, detune=0.012, cutoff=3500, rq=0.4,
     attack=0.001, decay=0.1, sustain=0.7, release=0.2,
     drive=1.6, amp=0.22, pan=0|
    var safeFreq = freq.clip(20, SampleRate.ir * 0.45);
    var spread = detune.clip(0, 0.05);
    var pwm = LFTri.kr(0.3).range(0.3, 0.7);
    var voices = [
        Saw.ar(safeFreq * (1 - spread)) * 0.4,
        Saw.ar(safeFreq * (1 + spread)) * 0.4,
        Pulse.ar(safeFreq * 0.5, pwm) * 0.3,
        Pulse.ar(safeFreq * 2 * (1 + (spread * 1.5)), pwm) * 0.2
    ];
    var sig = RLPF.ar(Mix(voices),
        cutoff.clip(40, SampleRate.ir * 0.45), rq.clip(0.05, 1));
    var env = EnvGen.kr(Env.adsr(attack, decay, sustain, release), gate);
    sig = LeakDC.ar((sig * drive.clip(0.2, 8)).tanh /
        drive.clip(0.2, 8).sqrt) * env * amp;
    Out.ar(out, Pan2.ar(sig, pan));
}).writeDefFile(outputDirectory);

SynthDef(\AVLiveKickGabber, {
    |out=0, freq=50, decay=0.32, drive=6, click=0.4, amp=0.55, pan=0|
    var safeFreq = freq.clip(20, SampleRate.ir * 0.45);
    var pEnv = EnvGen.kr(Env([safeFreq * 4, safeFreq], [0.04], -3));
    var body = SinOsc.ar(pEnv) + (Saw.ar(pEnv) * 0.3);
    var sub = SinOsc.ar(safeFreq * 0.5);
    var clickSig = HPF.ar(WhiteNoise.ar, 4000) *
        EnvGen.kr(Env.perc(0.0005, 0.005));
    var sig = body + (sub * 0.4) +
        (clickSig * click.clip(0, 1));
    var env = EnvGen.kr(Env.perc(0.001, decay.clip(0.02, 1), curve: -3));
    sig = (sig * drive.clip(0.5, 12)).clip(-1, 1);
    sig = LeakDC.ar((sig * 1.4).tanh * env * amp);
    Out.ar(out, Pan2.ar(sig, pan));
}).writeDefFile(outputDirectory);

SynthDef(\AVLiveSnareGated, {
    |out=0, freq=200, decay=0.2, gateTime=0.15, amp=0.5, pan=0|
    var safeFreq = freq.clip(40, SampleRate.ir * 0.45);
    var tone = SinOsc.ar(safeFreq) * EnvGen.kr(Env.perc(0.001, 0.04));
    var noise = HPF.ar(WhiteNoise.ar, 1200) *
        EnvGen.kr(Env.perc(0.001, decay.clip(0.02, 1)));
    var sig = (tone * 0.4) + (noise * 0.6);
    var reverbGate = EnvGen.kr(Env([0, 1, 1, 0],
        [0.001, gateTime.clip(0.02, 1), 0.005]));
    var env = EnvGen.kr(Env.linen(0.001, gateTime.clip(0.02, 1), 0.005));
    sig = sig + (CombC.ar(sig, 0.05, 0.04, 0.3) * reverbGate);
    sig = LeakDC.ar((sig * 1.4).tanh * env * amp);
    Out.ar(out, Pan2.ar(sig, pan));
}).writeDefFile(outputDirectory);

// New per-player insert effects. AV-Live's global bus I/O is adapted to the
// Dexter chain ABI: out, inbus, then the declared fx_* controls.
SynthDef(\AVLivePlateFX, {
    |out=0, inbus=0, fx_mix=0.4, fx_decay=2.5, fx_damp=0.3|
    var dry = In.ar(inbus, 2);
    var mix = Lag.kr(fx_mix.clip(0, 1), 0.025);
    var decay = Lag.kr(fx_decay.clip(0.5, 5), 0.04);
    var damp = Lag.kr(fx_damp.clip(0, 1), 0.04);
    var room = decay.linlin(0.5, 5, 0.7, 0.95);
    var wet = FreeVerb2.ar(dry[0], dry[1], 1, room, damp);
    wet = HPF.ar(wet, 80);
    Out.ar(out, XFade2.ar(dry, wet, (mix * 2) - 1));
}).writeDefFile(outputDirectory);

SynthDef(\AVLiveSpringFX, {
    |out=0, inbus=0, fx_mix=0.4, fx_decay=1.5|
    var dry = In.ar(inbus, 2);
    var mix = Lag.kr(fx_mix.clip(0, 1), 0.025);
    var decay = Lag.kr(fx_decay.clip(0.1, 8), 0.04);
    var wet = dry;
    [0.013, 0.029, 0.041, 0.067, 0.089].do { |time|
        wet = AllpassN.ar(wet, 0.1, time, decay);
    };
    wet = LPF.ar(HPF.ar(LeakDC.ar(wet), 200), 4500);
    Out.ar(out, XFade2.ar(dry, wet, (mix * 2) - 1));
}).writeDefFile(outputDirectory);

SynthDef(\AVLiveMoogFilterFX, {
    |out=0, inbus=0, fx_mix=1, fx_freq=1500, fx_gain=2, fx_drive=1|
    var dry = In.ar(inbus, 2);
    var mix = Lag.kr(fx_mix.clip(0, 1), 0.025);
    var freq = Lag.kr(fx_freq.clip(40, SampleRate.ir * 0.45), 0.03);
    var gain = Lag.kr(fx_gain.clip(0, 4), 0.03);
    var drive = Lag.kr(fx_drive.clip(0.5, 4), 0.03);
    var wet = MoogFF.ar(dry * drive, freq, gain);
    Out.ar(out, XFade2.ar(dry, wet, (mix * 2) - 1));
}).writeDefFile(outputDirectory);

SynthDef(\AVLiveMS20FilterFX, {
    |out=0, inbus=0, fx_mix=1, fx_freq=1500, fx_q=1.5, fx_drive=1.2|
    var dry = In.ar(inbus, 2);
    var mix = Lag.kr(fx_mix.clip(0, 1), 0.025);
    var freq = Lag.kr(fx_freq.clip(40, SampleRate.ir * 0.45), 0.03);
    var q = Lag.kr(fx_q.clip(0.5, 8), 0.03);
    var drive = Lag.kr(fx_drive.clip(0.5, 4), 0.03);
    var wet = RLPF.ar((dry * drive).tanh, freq, q.reciprocal.clip(0.05, 1.5));
    wet = (wet * 1.3).tanh;
    Out.ar(out, XFade2.ar(dry, wet, (mix * 2) - 1));
}).writeDefFile(outputDirectory);

SynthDef(\AVLiveLadderFilterFX, {
    |out=0, inbus=0, fx_mix=1, fx_freq=1500, fx_q=1, fx_drive=1|
    var dry = In.ar(inbus, 2);
    var mix = Lag.kr(fx_mix.clip(0, 1), 0.025);
    var freq = Lag.kr(fx_freq.clip(40, SampleRate.ir * 0.45), 0.03);
    var q = Lag.kr(fx_q.clip(0.5, 8), 0.03);
    var drive = Lag.kr(fx_drive.clip(0.5, 4), 0.03);
    var shaped = dry * drive;
    var wet = LPF.ar(LPF.ar(shaped, freq), freq);
    wet = wet + (RHPF.ar(wet, freq,
        q.reciprocal.clip(0.1, 2)) * (q * 0.3));
    Out.ar(out, XFade2.ar(dry, wet, (mix * 2) - 1));
}).writeDefFile(outputDirectory);
)
