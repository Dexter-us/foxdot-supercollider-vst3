#include "../player_line_edit.h"
#include "../live_player_controls.h"
#include "../editor_catalog.h"
#include "../user_synth_controls.h"
#include "../user_synth_control_state.h"
#include "../airwindows_control_smoothing.h"
#include "../mic_loop_capture.h"
#include "../player_effect_chain.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>
#include <string>

using namespace dexter::editor;

int main() {
    assert(playerEffectFeedbackControlSlot("DexterMultiTapDelayFX") == 4);
    assert(playerEffectFeedbackControlSlot("DexterFeedbackDelayFX") == 2);
    assert(playerEffectFeedbackControlSlot("JPverb") == -1);
    {
        std::array<float, 8> previousValues{};
        previousValues[1] = 0.73f;
        previousValues[4] = 0.21f;
        std::array<float, 8> pendingValues{};
        pendingValues[4] = 0.84f;
        std::array<float, 8> nextValues{};
        int nextDefinition = -1;
        std::uint8_t nextMask = 0;

        // A rerun of the same external SynthDef keeps its live values and
        // folds in a slider move that was still queued when Run was pressed.
        dexter::preserveUserSynthControlOverrides(
            60, 60, 58, 2, 0x12, previousValues, 0x10, pendingValues,
            nextDefinition, nextMask, nextValues);
        assert(nextDefinition == 2);
        assert(nextMask == 0x12);
        assert(std::abs(nextValues[1] - 0.73f) < 1e-6f);
        assert(std::abs(nextValues[4] - 0.84f) < 1e-6f);

        // Different SynthDefs and built-in synths use their own defaults.
        nextDefinition = -1;
        nextMask = 0;
        nextValues.fill(0.0f);
        dexter::preserveUserSynthControlOverrides(
            60, 61, 58, 2, 0x12, previousValues, 0x10, pendingValues,
            nextDefinition, nextMask, nextValues);
        assert(nextDefinition == -1);
        assert(nextMask == 0);
        assert(std::all_of(nextValues.begin(), nextValues.end(),
                           [](float value) { return value == 0.0f; }));

        dexter::preserveUserSynthControlOverrides(
            20, 20, 58, -1, 0xff, previousValues, 0xff, pendingValues,
            nextDefinition, nextMask, nextValues);
        assert(nextDefinition == -1);
        assert(nextMask == 0);
    }
    assert(isSimpleIdentifier("CustomPluck"));
    assert(!isSimpleIdentifier("Airwindows-Echojam"));
    assert(clampEditorPlayerControl(EditorPlayerControl::Amplitude, 1.5f) ==
           1.0f);
    assert(clampEditorPlayerControl(EditorPlayerControl::Pan, -2.0f) == -1.0f);
    assert(clampEditorPlayerControl(EditorPlayerControl::Cutoff, 0.0f) ==
           20.0f);
    assert(clampEditorPlayerControl(EditorPlayerControl::EffectMix, 0.4f) ==
           0.4f);
    assert(clampEditorPlayerControl(EditorPlayerControl::BitDepth, -1.0f) ==
           0.0f);
    assert(clampEditorPlayerControl(EditorPlayerControl::BitDepth, 32.0f) ==
           24.0f);
    assert(clampEditorPlayerControl(EditorPlayerControl::CrushRate, 0.0f) ==
           1.0f);
    assert(clampEditorPlayerControl(EditorPlayerControl::CrushRate, 256.0f) ==
           128.0f);
    assert(clampEditorPlayerControl(EditorPlayerControl::PShift, -30.0f) ==
           -24.0f);
    assert(clampEditorPlayerControl(EditorPlayerControl::PShift, 30.0f) ==
           24.0f);
    assert(!editorPlayerControlAvailable(
        EditorPlayerControl::BitDepth, false, false));
    assert(editorPlayerControlAvailable(
        EditorPlayerControl::BitDepth, false, true));
    assert(editorPlayerControlAvailable(
        EditorPlayerControl::CrushRate, false, true));
    assert(!editorPlayerControlAvailable(
        EditorPlayerControl::PShift, false, false, false));
    assert(editorPlayerControlAvailable(
        EditorPlayerControl::PShift, false, false, true));
    assert(editorPlayerControlVisible(
        EditorPlayerControl::PShift, true, false, false, false) == false);
    assert(editorPlayerControlVisible(
        EditorPlayerControl::PShift, true, true, false, false) == false);
    assert(editorPlayerControlVisible(
        EditorPlayerControl::PShift, true, true, false, true));
    assert(!editorPlayerControlVisible(
        EditorPlayerControl::PShift, false, true, false, true));
    assert(editorPlayerControlVisible(
        EditorPlayerControl::CrushRate, true, false, false));
    assert(!editorPlayerControlVisible(
        EditorPlayerControl::CrushRate, true, true, false));
    assert(editorPlayerControlVisible(
        EditorPlayerControl::CrushRate, true, true, true));
    assert(smoothEditorPlayerControl(0.0f, 12.0f, 0.25f) == 3.0f);
    assert(smoothEditorPlayerControl(12.0f, 0.0f, 1.0f) == 0.0f);
    assert(!editorPlayerControlAvailable(
        EditorPlayerControl::EffectMix, false, true));
    {
        std::vector<dexter::PortableUserSynthControlSpec> controls;
        std::string error;
        assert(dexter::parsePortableUserSynthControls(
            "# sliders are opt-in\nbrightness 0 1 0.6\n"
            "resonance 100 12000 1800 log\n",
            controls, error));
        assert(controls.size() == 2);
        assert(controls[0].name == "brightness");
        assert(std::abs(controls[0].map(0.25f) - 0.25f) < 1e-6f);
        assert(std::abs(controls[0].defaultNormalized() - 0.6f) < 1e-6f);
        assert(controls[1].logarithmic);
        assert(std::abs(controls[1].map(0.5f) -
                        std::sqrt(100.0f * 12000.0f)) < 0.1f);
        assert(std::abs(controls[1].normalize(1800.0f) -
                        controls[1].defaultNormalized()) < 1e-6f);
        const float smoothStep =
            smoothAirwindowsFxControl(controls[0].defaultNormalized(), 1.0f,
                                      0.005);
        assert(smoothStep > controls[0].defaultNormalized());
        assert(smoothStep < 1.0f);
        assert(controls[0].map(-1.0f) == controls[0].minimum);
        assert(controls[0].map(2.0f) == controls[0].maximum);

        assert(!dexter::parsePortableUserSynthControls(
            "freq 20 20000 440\n", controls, error));
        assert(!dexter::parsePortableUserSynthControls(
            "Amp 0 1 0.5\n", controls, error));
        assert(!dexter::parsePortableUserSynthControls(
            "fx_mix 0 1 0.5\n", controls, error));
        assert(!dexter::parsePortableUserSynthControls(
            "bad-name 0 1 0.5\n", controls, error));
        assert(!dexter::parsePortableUserSynthControls(
            "shape 1 1 1\n", controls, error));
        assert(!dexter::parsePortableUserSynthControls(
            "shape 0 10 2 log\n", controls, error));
        assert(!dexter::parsePortableUserSynthControls(
            "shape 0 1 nan\n", controls, error));
        assert(!dexter::parsePortableUserSynthControls(
            "shape 0 1 0.5 cubic\n", controls, error));
        assert(!dexter::parsePortableUserSynthControls(
            "shape 0 1 0.5 extra field\n", controls, error));
        assert(!dexter::parsePortableUserSynthControls(
            std::string("shape 0 1 0.5\n") + '\0', controls, error));
        assert(!dexter::parsePortableUserSynthControls(
            "shape 0 1 0.5\nshape 0 1 0.5\n", controls, error));
        assert(dexter::parsePortableUserSynthControls(
            "pulsewidth 0.02 0.98 0.5\nwaveform 0 2 0\n", controls,
            error));
        assert(controls.size() == 2 &&
               controls[0].name == "pulsewidth" &&
               std::abs(controls[1].maximum - 2.0f) < 1e-6f);
        assert(dexter::parsePortableUserSynthControls(
            "form1freq 100 5000 700 log\nform2freq 100 8000 1400 log\n"
            "shape -1 1 0\n",
            controls, error));
        assert(controls.size() == 3 && controls[0].logarithmic &&
               controls[2].minimum == -1.0f);
        assert(!dexter::parsePortableUserSynthControls(
            std::string(dexter::kMaxPortableUserSynthControlFileBytes + 1,
                        'x'),
            controls, error));

        std::string tooMany;
        for (int index = 0; index < 8; ++index)
            tooMany += "control" + std::to_string(index) + " 0 1 0.5\n";
        assert(!dexter::parsePortableUserSynthControls(
            tooMany, controls, error));
        assert(controls.empty());
    }
    assert(std::abs(smoothEditorPlayerControl(0.0f, 1.0f, 0.25f) - 0.25f) <
           1e-6f);
    {
        std::vector<std::string> embedded{
            "sine", "square", "pluck", "sample", "sawbass", "keys",
            "klank", "marimba", "bell", "glass", "gong"};
        std::vector<std::string> external{
            "CustomPluck", "CustomTone", "Chorus", "LimutVocoder",
            "scl_keyboards", "scl_organ",
            "FMRhodes1", "FMRhodes2", "cheapPiano1", "cs80leadMH",
            "defaultB", "everythingRhodes", "harpsichord1",
            "harpsichord2", "organDonor", "organReed",
            "organTonewheel0", "organTonewheel1", "organTonewheel2",
            "organTonewheel3", "organTonewheel4",
            "KickDrum", "JazzKitBrushKick", "PortedAnalogBassDrum",
            "PortedAnalogSnareDrum", "PortedAnalogFoldOsc", "PortedBLOsc",
            "PortedNeoVarSawOsc", "PortedStringVoice", "PortedVosimOsc",
            "PortedZOsc", "PortedRongs", "PortedPhasorModal",
            "PortedResonator", "PortedResonatorFX", "PortedFverbFX",
            "PortedAnalogTapeFX", "PortedAnalogChewFX",
            "PortedAnalogDegradeFX", "PortedAnalogLossFX",
            "PortedAnalogPhaserFX", "PortedAnalogVintageDistortionFX",
            "PortedLockhartWavefolderFX", "PortedDCompressorFX",
            "DexterGranularFX", "DexterMultiTapDelayFX",
            "DexterFeedbackDelayFX", "AVLiveErhu", "AVLiveGuzheng",
            "AVLiveKoto", "AVLivePipa", "AVLiveShakuhachi",
            "AVLiveHandpan", "AVLiveTabla", "AVLiveTaiko",
            "AVLiveReese", "AVLiveHooverBass", "AVLiveKickGabber",
            "AVLiveSnareGated", "AVLivePlateFX", "AVLiveSpringFX",
            "AVLiveMoogFilterFX", "AVLiveMS20FilterFX",
            "AVLiveLadderFilterFX"};
        const auto instruments = makeInstrumentCatalog(embedded, external);
        assert(std::is_sorted(instruments.begin(), instruments.end(),
            [](const auto& left, const auto& right) {
                return std::make_tuple(
                           left.category, left.subcategory,
                           catalogLower(left.label)) <
                       std::make_tuple(
                           right.category, right.subcategory,
                           catalogLower(right.label));
            }));
        assert(std::any_of(instruments.begin(), instruments.end(),
            [](const auto& entry) {
                return entry.name == "sawbass" &&
                       entry.category == "Bass" &&
                       entry.subcategory == "Saw bass";
            }));
        for (const auto* name : {"PortedRongs", "PortedPhasorModal",
                                 "PortedResonator"}) {
            assert(std::any_of(instruments.begin(), instruments.end(),
                [&](const auto& entry) {
                    return entry.name == name &&
                           entry.category == "Keys & Mallets" &&
                           entry.subcategory == "Bells and resonators";
                }));
        }
        for (const auto* name : {
                 "AVLiveErhu", "AVLiveGuzheng", "AVLiveKoto", "AVLivePipa",
                 "AVLiveShakuhachi", "AVLiveHandpan", "AVLiveTabla",
                 "AVLiveTaiko", "AVLiveReese", "AVLiveHooverBass",
                 "AVLiveKickGabber", "AVLiveSnareGated"}) {
            assert(std::any_of(instruments.begin(), instruments.end(),
                [&](const auto& entry) {
                    return entry.name == name &&
                           entry.category != "User Synths" &&
                           entry.about.find("GPL-3.0") != std::string::npos;
                }));
        }
        assert(std::any_of(instruments.begin(), instruments.end(),
            [](const auto& entry) {
                return entry.name == "play" &&
                       entry.category == "Drums & Percussion" &&
                       entry.subcategory == "WAV sample player";
            }));
        for (const auto* name : {"keys", "klank", "marimba", "bell", "glass",
                                 "gong"}) {
            assert(std::any_of(instruments.begin(), instruments.end(),
                [&](const auto& entry) {
                    return entry.name == name &&
                           entry.category == "Keys & Mallets";
                }));
        }
        for (const auto* name : {
                 "scl_keyboards", "scl_organ", "FMRhodes1", "FMRhodes2",
                 "cheapPiano1", "cs80leadMH", "defaultB", "everythingRhodes",
                 "harpsichord1", "harpsichord2", "organDonor", "organReed",
                 "organTonewheel0", "organTonewheel1", "organTonewheel2",
                 "organTonewheel3", "organTonewheel4"}) {
            assert(std::any_of(instruments.begin(), instruments.end(),
                [&](const auto& entry) {
                    return entry.name == name && entry.category == "Piano";
                }));
        }
        assert(std::any_of(instruments.begin(), instruments.end(),
            [](const auto& entry) {
                return entry.kind == CatalogKind::Tool &&
                       entry.name == "MicrophoneLoop" &&
                       entry.category == "Tools" &&
                       entry.subcategory == "Microphone and loop tools";
            }));
        {
            std::string source = "p1 >> pluck(P[0, 3, 7])\n";
            const auto before = source;
            std::string failure;
            const auto microphone = std::find_if(
                instruments.begin(), instruments.end(), [](const auto& entry) {
                    return entry.name == "MicrophoneLoop";
                });
            assert(microphone != instruments.end());
            assert(!applyCatalogEntry(source, 0, *microphone, failure));
            assert(!failure.empty() && source == before);
            assert(catalogOneLineSnippet(*microphone).find("# Microphone loop") == 0);
        }
        assert(std::none_of(instruments.begin(), instruments.end(),
            [](const auto& entry) {
                return entry.name == "PortedResonatorFX" ||
                       entry.name == "PortedFverbFX" ||
                       entry.name == "PortedAnalogTapeFX" ||
                       entry.name == "PortedAnalogChewFX" ||
                       entry.name == "PortedAnalogDegradeFX" ||
                       entry.name == "PortedAnalogLossFX" ||
                       entry.name == "PortedAnalogPhaserFX" ||
                       entry.name == "PortedAnalogVintageDistortionFX" ||
                       entry.name == "PortedLockhartWavefolderFX" ||
                       entry.name == "PortedDCompressorFX";
            }));
        assert(std::none_of(instruments.begin(), instruments.end(),
            [](const auto& entry) { return entry.name == "square"; }));
        assert(std::any_of(instruments.begin(), instruments.end(),
            [](const auto& entry) { return entry.name == "pulse"; }));
        const auto chorus = std::find_if(instruments.begin(), instruments.end(),
            [](const auto& entry) { return entry.name == "Chorus"; });
        assert(chorus == instruments.end());
        const auto vocoder = std::find_if(
            instruments.begin(), instruments.end(), [](const auto& entry) {
                return entry.name == "LimutVocoder";
            });
        assert(vocoder == instruments.end());
        const auto custom = std::find_if(instruments.begin(), instruments.end(),
            [](const auto& entry) { return entry.name == "CustomPluck"; });
        assert(custom != instruments.end() &&
               custom->kind == CatalogKind::UserSynth &&
               custom->category == "Plucked & Stringed" &&
               custom->subcategory == "Custom plucked voices");
        const auto customTone = std::find_if(
            instruments.begin(), instruments.end(), [](const auto& entry) {
                return entry.name == "CustomTone";
            });
        assert(customTone != instruments.end() &&
               customTone->kind == CatalogKind::UserSynth &&
               customTone->category == "Waveforms" &&
               customTone->subcategory == "Custom oscillator voices");
        const auto kickSynth = std::find_if(
            instruments.begin(), instruments.end(), [](const auto& entry) {
                return entry.name == "KickDrum";
            });
        assert(kickSynth != instruments.end() &&
               kickSynth->category == "Drums & Percussion");
        const auto brushKick = std::find_if(
            instruments.begin(), instruments.end(), [](const auto& entry) {
                return entry.name == "JazzKitBrushKick";
            });
        assert(brushKick != instruments.end() &&
               brushKick->category == "Drums & Percussion" &&
               brushKick->subcategory == "Jazz Kit" &&
               brushKick->label == "Brush kick");
        const auto portedKick = std::find_if(
            instruments.begin(), instruments.end(), [](const auto& entry) {
                return entry.name == "PortedAnalogBassDrum";
            });
        assert(portedKick != instruments.end() &&
               portedKick->kind == CatalogKind::UserSynth &&
               portedKick->category == "Drums & Percussion" &&
               portedKick->subcategory == "Kick" &&
               portedKick->label == "Analog bass drum");
        const auto portedOsc = std::find_if(
            instruments.begin(), instruments.end(), [](const auto& entry) {
                return entry.name == "PortedBLOsc";
            });
        assert(portedOsc != instruments.end() &&
               portedOsc->kind == CatalogKind::UserSynth &&
               portedOsc->category == "Waveforms" &&
               portedOsc->subcategory == "Ported oscillators" &&
               portedOsc->label == "Band-limited oscillator");
        const auto portedString = std::find_if(
            instruments.begin(), instruments.end(), [](const auto& entry) {
                return entry.name == "PortedStringVoice";
            });
        assert(portedString != instruments.end() &&
               portedString->kind == CatalogKind::UserSynth &&
               portedString->category == "Plucked & Stringed" &&
               portedString->subcategory == "String voices");
        const auto effects = makeEffectCatalog(external);
        assert(effects.size() >= 36);
        assert(std::is_sorted(effects.begin(), effects.end(),
            [](const auto& left, const auto& right) {
                return std::make_tuple(
                           left.category, left.subcategory,
                           catalogLower(left.label)) <
                       std::make_tuple(
                           right.category, right.subcategory,
                           catalogLower(right.label));
            }));
        assert(std::any_of(effects.begin(), effects.end(),
            [](const auto& entry) {
                return entry.name == "AirwindowsEchojam" &&
                       entry.category == "Delay" &&
                       entry.subcategory == "Multi-tap echo";
            }));
        assert(std::any_of(effects.begin(), effects.end(),
            [](const auto& entry) {
                return entry.name == "PortedResonatorFX" &&
                       entry.label == "Resonator (Ported)" &&
                       entry.category == "Resonators" &&
                       entry.subcategory == "Resonant body" &&
                       entry.available;
            }));
        assert(std::any_of(effects.begin(), effects.end(),
            [](const auto& entry) {
                return entry.name == "PortedFverbFX" &&
                       entry.label == "Fverb (Ported)" &&
                       entry.category == "Reverb" &&
                       entry.subcategory == "Fverb / Dattorro" &&
                       entry.available;
            }));
        const auto expectPortedEffect = [&](const char* name,
                                            const char* category,
                                            const char* subcategory) {
            const auto entry = std::find_if(
                effects.begin(), effects.end(), [name](const auto& item) {
                    return item.name == name;
                });
            assert(entry != effects.end() && entry->available &&
                   entry->category == category &&
                   entry->subcategory == subcategory);
            const auto specs = playerEffectControlSpecs(name);
            assert(!specs.empty() && specs.front().name == "fx_mix" &&
                   playerEffectMixControlIndex(name) == 0);
        };
        expectPortedEffect("PortedAnalogTapeFX", "Tape and lo-fi",
                           "Tape saturation");
        expectPortedEffect("PortedAnalogChewFX", "Tape and lo-fi",
                           "Tape chew");
        expectPortedEffect("PortedAnalogDegradeFX", "Tape and lo-fi",
                           "Tape wear");
        expectPortedEffect("PortedAnalogLossFX", "Tape and lo-fi",
                           "Tape head loss");
        expectPortedEffect("PortedAnalogPhaserFX", "Modulation and rhythm",
                           "Analog phaser");
        expectPortedEffect("PortedAnalogVintageDistortionFX",
                           "Distortion and reduction",
                           "Vintage EQ and distortion");
        expectPortedEffect("PortedLockhartWavefolderFX",
                           "Distortion and reduction", "Wavefolding");
        expectPortedEffect("PortedDCompressorFX", "Dynamics",
                           "Self-keyed compression");
        const auto loadedChorus = std::find_if(effects.begin(), effects.end(),
            [](const auto& entry) { return entry.name == "Chorus"; });
        const auto unloadedJPverb = std::find_if(effects.begin(), effects.end(),
            [](const auto& entry) { return entry.name == "JPverb"; });
        assert(loadedChorus != effects.end() && loadedChorus->available);
        assert(unloadedJPverb != effects.end() && !unloadedJPverb->available);
        const auto granularEffect = std::find_if(
            effects.begin(), effects.end(), [](const auto& entry) {
                return entry.name == "DexterGranularFX";
            });
        assert(granularEffect != effects.end() &&
               granularEffect->kind == CatalogKind::ExternalEffect &&
               granularEffect->available &&
               granularEffect->category == "Granular" &&
               granularEffect->subcategory ==
                   "Cloud / Slicer / Freeze / Live" &&
               granularEffect->label == "Granular FX");
        const auto granularControls =
            playerEffectControlSpecs("DexterGranularFX");
        assert(granularControls.size() == 7 &&
               granularControls[0].name == "fx_mix" &&
               granularControls[1].name == "fx_mode" &&
               granularControls[1].minimum == 0.0f &&
               granularControls[1].maximum == 3.0f &&
               granularControls[2].name == "fx_density" &&
               granularControls[2].minimum == 1.0f &&
               granularControls[2].maximum == 40.0f);
        const auto expectAVLiveEffect = [&](const char* name,
                                            const char* category,
                                            const char* subcategory,
                                            std::size_t controlCount) {
            const auto entry = std::find_if(
                effects.begin(), effects.end(), [name](const auto& item) {
                    return item.name == name;
                });
            assert(entry != effects.end() && entry->available &&
                   entry->kind == CatalogKind::ExternalEffect &&
                   entry->category == category &&
                   entry->subcategory == subcategory &&
                   entry->about.find("GPL-3.0") != std::string::npos);
            const auto controls = playerEffectControlSpecs(name);
            assert(controls.size() == controlCount &&
                   controls.front().name == "fx_mix" &&
                   playerEffectMixControlIndex(name) == 0);
        };
        expectAVLiveEffect("AVLivePlateFX", "Reverb", "Plate-style", 3);
        expectAVLiveEffect("AVLiveSpringFX", "Reverb", "Spring-style", 2);
        expectAVLiveEffect("AVLiveMoogFilterFX", "Filters", "Moog-style", 4);
        expectAVLiveEffect("AVLiveMS20FilterFX", "Filters", "MS-20-style", 4);
        expectAVLiveEffect("AVLiveLadderFilterFX", "Filters", "Ladder-style", 4);
        for (const auto* name : {"DexterMultiTapDelayFX",
                                 "DexterFeedbackDelayFX"}) {
            const auto found = std::find_if(effects.begin(), effects.end(),
                [&](const auto& entry) { return entry.name == name; });
            assert(found != effects.end() && found->available &&
                   found->category == "Delay" &&
                   playerEffectControlSpecs(name).size() == 7);
        }
        const auto pitchDelayControls =
            playerEffectControlSpecs("DexterFeedbackDelayFX");
        assert(pitchDelayControls[4].name == "fx_pitch" &&
               pitchDelayControls[4].minimum == 0.5f &&
               pitchDelayControls[4].maximum == 2.0f);
        const auto timedDelayControls =
            playerEffectControlSpecs("DexterFeedbackDelayFX");
        assert(timedDelayControls[5].name == "fx_interval" &&
               timedDelayControls[5].minimum == 0.1f &&
               timedDelayControls[5].maximum == 60.0f);
        const auto chorusControls = playerEffectControlSpecs("Chorus");
        assert(chorusControls.size() == 7);
        assert(chorusControls[0].name == "fx_mix" &&
               chorusControls[0].minimum == 0.0f &&
               chorusControls[0].maximum == 1.0f);
        assert(chorusControls[3].name == "fx_delay" &&
               chorusControls[3].minimum == 0.005f &&
               chorusControls[3].maximum == 0.04f);
        const auto duckControls = playerEffectControlSpecs("LimutDuck");
        assert(duckControls.size() == 5 &&
               duckControls[1].name == "fx_period" &&
               duckControls[1].minimum == 0.05f &&
               duckControls[1].maximum == 8.0f);
        const auto tapeControls =
            playerEffectControlSpecs("AirwindowsTapeDelay2");
        assert(tapeControls.size() == 7 &&
               tapeControls[0].name == "fx_mix" &&
               tapeControls[0].minimum == 0.0f &&
               tapeControls[0].maximum == 1.0f &&
               tapeControls[0].controlIndex == 5 &&
               tapeControls[1].controlIndex == 0 &&
               tapeControls[6].controlIndex == 6);
        assert(playerEffectMixControlIndex("AirwindowsTapeDelay2") == 5);
        assert(playerEffectMixControlIndex("AirwindowsEchojam") == 5);
        assert(playerEffectMixControlIndex("Chorus") == 0);
        assert(playerEffectMixControlIndex("not-an-effect") == -1);
        const auto echojamControls =
            playerEffectControlSpecs("AirwindowsEchojam");
        assert(echojamControls.size() == 5 &&
               echojamControls[0].name == "fx_mix" &&
               echojamControls[0].minimum == 0.0f &&
               echojamControls[0].maximum == 1.0f &&
               echojamControls[0].controlIndex == 5 &&
               echojamControls[4].controlIndex == 6);
        const auto reverbControls = playerEffectControlSpecs("JPverb");
        assert(reverbControls.size() == 7 &&
               reverbControls[1].name == "fx_t60" &&
               reverbControls[1].minimum == 0.1f &&
               reverbControls[1].maximum == 60.0f);
        const auto resonatorControls =
            playerEffectControlSpecs("PortedResonatorFX");
        assert(resonatorControls.size() == 5 &&
               resonatorControls[0].name == "fx_mix" &&
               resonatorControls[1].name == "fx_freq" &&
               resonatorControls[1].minimum == 35.0f &&
               resonatorControls[1].maximum == 6000.0f &&
               playerEffectMixControlIndex("PortedResonatorFX") == 0);
        const auto fverbControls = playerEffectControlSpecs("PortedFverbFX");
        assert(fverbControls.size() == 5 &&
               fverbControls[0].name == "fx_mix" &&
               fverbControls[1].name == "fx_predelay" &&
               fverbControls[1].minimum == 0.0f &&
               fverbControls[1].maximum == 10.0f &&
               fverbControls[2].name == "fx_decay" &&
               fverbControls[2].maximum == 100.0f &&
               fverbControls[3].name == "fx_damping" &&
               fverbControls[3].minimum == 10.0f &&
               fverbControls[3].maximum == 20000.0f &&
               fverbControls[4].name == "fx_mod_depth" &&
               playerEffectMixControlIndex("PortedFverbFX") == 0);
        const auto analogTapeControls =
            playerEffectControlSpecs("PortedAnalogTapeFX");
        const auto phaserControls =
            playerEffectControlSpecs("PortedAnalogPhaserFX");
        const auto vintageControls =
            playerEffectControlSpecs("PortedAnalogVintageDistortionFX");
        const auto wavefolderControls =
            playerEffectControlSpecs("PortedLockhartWavefolderFX");
        const auto compressorControls =
            playerEffectControlSpecs("PortedDCompressorFX");
        assert(analogTapeControls.size() == 4 &&
               analogTapeControls[1].name == "fx_bias" &&
               analogTapeControls[1].maximum == 1.0f);
        assert(phaserControls.size() == 6 &&
               phaserControls[2].name == "fx_skew" &&
               phaserControls[2].minimum == -1.0f &&
               phaserControls[2].maximum == 1.0f);
        assert(vintageControls.size() == 6 &&
               vintageControls[5].name == "fx_shelvingfreq" &&
               vintageControls[5].maximum == 20000.0f);
        assert(wavefolderControls.size() == 3 &&
               wavefolderControls[2].name == "fx_pregain" &&
               wavefolderControls[2].maximum == 20.0f);
        assert(compressorControls.size() == 7 &&
               compressorControls[2].name == "fx_threshold" &&
               compressorControls[2].minimum == -80.0f &&
               compressorControls[2].maximum == 0.0f);
    }
    {
        const auto kick = sampleCategoryForFilename("00-test-kick.wav");
        const auto snare = sampleCategoryForFilename("00-Test-Snare.wav");
        const auto hat = sampleCategoryForFilename("test-hihat.ogg");
        const auto other = sampleCategoryForFilename("test-chirp.wav");
        assert(kick.first == "Drums & Percussion" && kick.second == "Kick");
        assert(snare.first == "Drums & Percussion" &&
               snare.second == "Snare");
        assert(hat.first == "Drums & Percussion" &&
               hat.second == "Hi-hat");
        assert(other.first == "Other Samples" &&
               other.second == "Tonal and FX");
    }
    {
        const auto effects = makeEffectCatalog(
            {"AirwindowsEchojam", "AirwindowsTapeDelay2", "Chorus"});
        for (const auto* name : {"AirwindowsEchojam", "AirwindowsTapeDelay2"}) {
            const auto entry = std::find_if(
                effects.begin(), effects.end(), [name](const auto& item) {
                    return item.name == name;
                });
            assert(entry != effects.end() && entry->available);
            assert(entry->arguments.empty());
            std::string source = "p1 >> pluck(P[0, 4])\n";
            std::string failure;
            assert(applyCatalogEntry(source, 0, *entry, failure));
            assert(source.find("effect=\"" + std::string(name) + "\"") !=
                   std::string::npos);
            assert(source.find("fx_mix") == std::string::npos);
        }
        const auto chorus = std::find_if(
            effects.begin(), effects.end(), [](const auto& item) {
                return item.name == "Chorus";
            });
        assert(chorus != effects.end());
        assert(catalogOneLineSnippet(*chorus) ==
               "effect=\"Chorus\", fx_mix=0.25");
        std::string source = "p1 >> pluck(P[0, 4])\n";
        std::string failure;
        assert(applyCatalogEntry(source, 0, *chorus, failure));
        assert(source.find("effect=\"Chorus\"") != std::string::npos);
        assert(source.find("fx_mix=0.25") != std::string::npos);
        CatalogEntry pluck{CatalogKind::Instrument, "pluck", "Pluck",
                           "Built-in instrument"};
        assert(catalogOneLineSnippet(pluck) ==
               "pluck(P[0, 2, 4, 7], dur=0.5, amp=0.25)");
    }
    {
        const auto effects = makeEffectCatalog({"AVLiveSpringFX"});
        const auto spring = std::find_if(
            effects.begin(), effects.end(), [](const auto& item) {
                return item.name == "AVLiveSpringFX";
            });
        assert(spring != effects.end() && spring->available);
        assert(catalogOneLineSnippet(*spring).find("fx_decay=1.5") !=
               std::string::npos);
        std::string source = "p1 >> userSynth(\"AVLiveKoto\", P[0, 4])\n";
        std::string failure;
        assert(applyCatalogEntry(source, 0, *spring, failure));
        assert(source.find("effect=\"AVLiveSpringFX\"") != std::string::npos);
        assert(source.find("fx_mix=0.25") != std::string::npos);
        assert(playerEffectControlSpecs("AVLiveSpringFX").size() == 2);
    }
    {
        assert(isEditorScaleName("major"));
        assert(isEditorScaleName("minor"));
        assert(isEditorScaleName("majorPentatonic"));
        assert(isEditorScaleName("bebop_mel_min"));
        assert(!isEditorScaleName("not_a_scale"));

        std::string source =
            "Scale.default = Scale.major  # selected from the editor\n"
            "p1 >> pluck(P[0, 2, 4])\n";
        const auto scalePosition = source.find("Scale.major") + 7;
        assert(scaleContextTargetAt(source, scalePosition));
        assert(scaleDefaultNameAt(source, scalePosition) == "major");
        assert(currentEditorScale(source) == "major");
        assert(setEditorScaleAt(source, scalePosition, "minor"));
        assert(source.find(
                   "Scale.default = Scale.minor  # selected from the editor") !=
               std::string::npos);
        assert(currentEditorScale(source) == "minor");

        std::string setForm = "Scale.default.set(\"dorian\")\n";
        assert(currentEditorScale(setForm) == "dorian");
        assert(setEditorScaleAt(setForm, setForm.find("dorian"), "blues"));
        assert(setForm == "Scale.default = Scale.blues\n");

        std::string noScale = "p1 >> pluck(P[0, 2, 4])\n";
        assert(!scaleContextTargetAt(noScale, noScale.find("pluck")));
        assert(setEditorScaleAt(noScale, 0, "major"));
        assert(noScale.find("Scale.default = Scale.major\n") == 0);

        const auto unchanged = noScale;
        assert(!setEditorScaleAt(noScale, 0, "not_a_scale"));
        assert(noScale == unchanged);
    }
    {
        dexter::MicLoopCapture loop;
        float left = 1.0f;
        float right = 1.0f;
        loop.processFrame(0.0f, 0.0f, left, right);
        assert(loop.state() == dexter::MicLoopState::Empty);
        assert(left == 0.0f && right == 0.0f);

        loop.requestRecordToggle();
        loop.processFrame(0.1f, -0.1f, left, right);
        assert(loop.state() == dexter::MicLoopState::Recording);
        assert(left == 0.0f && right == 0.0f);
        loop.processFrame(0.4f, -0.4f, left, right);
        loop.finishBlock();
        assert(std::abs(loop.inputPeak() - 0.4f) < 1e-6f);

        loop.requestRecordToggle();
        loop.processFrame(0.0f, 0.0f, left, right);
        assert(loop.state() == dexter::MicLoopState::Ready);
        assert(loop.recordedFrames() == 2);

        loop.requestPlay();
        loop.processFrame(0.0f, 0.0f, left, right);
        assert(loop.state() == dexter::MicLoopState::Playing);
        assert(std::abs(left - 0.1f) < 1e-6f);
        assert(std::abs(right + 0.1f) < 1e-6f);
        loop.processFrame(0.0f, 0.0f, left, right);
        assert(std::abs(left - 0.4f) < 1e-6f);
        assert(std::abs(right + 0.4f) < 1e-6f);
        loop.processFrame(0.0f, 0.0f, left, right);
        assert(std::abs(left - 0.1f) < 1e-6f);

        loop.requestStop();
        loop.processFrame(0.0f, 0.0f, left, right);
        assert(loop.state() == dexter::MicLoopState::Ready);
        assert(left == 0.0f && right == 0.0f);

        dexter::MicLoopCapture bounded;
        bounded.prepare(8000.0);
        bounded.requestRecordToggle();
        for (std::size_t frame = 0; frame <= 8 * 8000; ++frame)
            bounded.processFrame(0.05f, 0.05f, left, right);
        assert(bounded.state() == dexter::MicLoopState::Ready);
        assert(bounded.recordedFrames() == 8 * 8000);
        bounded.requestPlay();
        bounded.processFrame(std::numeric_limits<float>::quiet_NaN(),
                             std::numeric_limits<float>::infinity(),
                             left, right);
        assert(std::abs(left - 0.05f) < 1e-6f);
        assert(std::abs(right - 0.05f) < 1e-6f);
    }
    {
        std::string source = "# blank player\np3 >>\n";
        PlayerAssignment assignment;
        assert(findPlayerLineAt(source, source.find(">>") + 2,
                                assignment, true));
        CatalogEntry instrument{CatalogKind::Instrument, "pluck", "pluck",
                                "built-in", {}, true};
        std::string error;
        assert(applyCatalogEntry(source, source.find("p3"), instrument, error));
        assert(source.find("p3 >> pluck(P[0, 2, 4, 7], dur=0.5, amp=0.25)") !=
               std::string::npos);
    }
    {
        std::string source = "p3 >>\n";
        CatalogEntry chorus{CatalogKind::ExternalEffect, "Chorus", "Chorus",
                            "loaded", {{"fx_mix", "0.25"}}, true};
        std::string error;
        assert(applyCatalogEntry(source, 1, chorus, error));
        assert(source.find("sine(P[0, 2, 4, 7], dur=0.5, amp=0.25, "
                           "effect=\"Chorus\", fx_mix=0.25)") !=
               std::string::npos);
    }
    {
        std::string source =
            "p3 >> sine(P[0, 2, 4], effects=[(\"Chorus\", {})])\n";
        PlayerAssignment assignment;
        assert(findPlayerAssignmentAt(source, 1, assignment));
        CatalogEntry flanger{CatalogKind::ExternalEffect, "Flanger", "Flanger",
                             "loaded", {{"fx_mix", "0.25"}}, true};
        std::string error;
        assert(applyCatalogEntry(source, 1, flanger, error));
        assert(source.find("P[0, 2, 4], effects=[(\"Chorus\", {}), "
                           "(\"Flanger\", {})]") != std::string::npos);
    }
    {
        std::string source =
            "p2 >> sine(0, effects=[(\"Chorus\", {\"fx_mix\": 0.25}), "
            "(\"Flanger\", {})])\n";
        PlayerAssignment assignment;
        assert(findPlayerAssignmentAt(source, 1, assignment));
        assert(setPlayerEffectControl(source, assignment, 1, "fx_rate", "0.8"));
        assert(source.find("(\"Flanger\", {\"fx_rate\": 0.8})") !=
               std::string::npos);
        assert(source.find("\"fx_mix\": 0.25") != std::string::npos);
        assert(findPlayerAssignmentAt(source, 1, assignment));
        assert(setPlayerEffectControl(source, assignment, 0, "fx_mix", "0.6"));
        assert(source.find("\"fx_mix\": 0.6") != std::string::npos);
        const auto unchanged = source;
        assert(!setPlayerEffectControl(source, assignment, 1, "amp", "0.4"));
        assert(!setPlayerEffectControl(source, assignment, 4, "fx_mix", "0.4"));
        assert(source == unchanged);
        const auto chorusControls = playerEffectControlSpecs("Chorus");
        const auto echoControls = playerEffectControlSpecs("AirwindowsEchojam");
        const auto sclorkPhazerControls =
            playerEffectControlSpecs("SCLOrkPhazerFX");
        const auto sclorkDecimatorControls =
            playerEffectControlSpecs("SCLOrkDecimatorFX");
        const auto sclorkCrossoverControls =
            playerEffectControlSpecs("SCLOrkCrossoverDistortionFX");
        const auto pingPongControls = playerEffectControlSpecs("LimutPingPong");
        const auto duckControls = playerEffectControlSpecs("LimutDuck");
        const auto disperserControls =
            playerEffectControlSpecs("LimutDisperser");
        const auto fuzzControls = playerEffectControlSpecs("LimutFuzz");
        assert(chorusControls.size() == 7);
        assert(echoControls.size() == 5 &&
               echoControls.front().name == "fx_mix");
        assert(sclorkPhazerControls.size() == 7);
        assert(sclorkDecimatorControls.size() == 5);
        assert(sclorkCrossoverControls.size() == 4);
        assert(sclorkDecimatorControls[2].name == "fx_bits" &&
               sclorkDecimatorControls[2].minimum == 1.0f &&
               sclorkDecimatorControls[2].maximum == 16.0f);
        assert(pingPongControls.size() == 3 && duckControls.size() == 5);
        assert(disperserControls.size() == 4 && fuzzControls.size() == 3);
        assert(disperserControls[1].name == "fx_frequency" &&
               disperserControls[1].minimum == 30.0f &&
               disperserControls[1].maximum == 18000.0f);
        assert(fuzzControls[1].name == "fx_drive" &&
               fuzzControls[1].minimum == 0.0f &&
               fuzzControls[1].maximum == 36.0f);
        assert(pingPongControls[1].name == "fx_time" &&
               pingPongControls[1].minimum == 0.01f &&
               pingPongControls[1].maximum == 2.0f);
        assert(duckControls[1].name == "fx_period" &&
               duckControls[1].minimum == 0.05f &&
               duckControls[1].maximum == 8.0f);
        const auto limutCatalog =
            makeEffectCatalog(
                {"LimutPingPong", "LimutDuck", "LimutDisperser", "LimutFuzz"});
        const auto findEffect = [&](const std::string& name) {
            return std::find_if(limutCatalog.begin(), limutCatalog.end(),
                [&](const auto& item) { return item.name == name; });
        };
        const auto pingPong = findEffect("LimutPingPong");
        const auto duck = findEffect("LimutDuck");
        assert(pingPong != limutCatalog.end() && pingPong->available);
        assert(duck != limutCatalog.end() && duck->available);
        const auto disperser = findEffect("LimutDisperser");
        const auto fuzz = findEffect("LimutFuzz");
        assert(disperser != limutCatalog.end() && disperser->available);
        assert(fuzz != limutCatalog.end() && fuzz->available);
        assert(pingPong->category == "Delay" && pingPong->arguments.size() == 3);
        assert(duck->category == "Duck" && duck->arguments.size() == 5);
        assert(disperser->category == "Phase" &&
               disperser->arguments.size() == 4);
        assert(fuzz->category == "Distortion and reduction" &&
               fuzz->arguments.size() == 3);
        const auto sclorkCatalog = makeEffectCatalog(
            {"SCLOrkPhazerFX", "SCLOrkDecimatorFX",
             "SCLOrkCrossoverDistortionFX"});
        const auto findSCLOrkEffect = [&](const std::string& name) {
            return std::find_if(sclorkCatalog.begin(), sclorkCatalog.end(),
                [&](const auto& item) { return item.name == name; });
        };
        const auto sclorkPhazer = findSCLOrkEffect("SCLOrkPhazerFX");
        const auto sclorkDecimator = findSCLOrkEffect("SCLOrkDecimatorFX");
        const auto sclorkCrossover =
            findSCLOrkEffect("SCLOrkCrossoverDistortionFX");
        assert(sclorkPhazer != sclorkCatalog.end() && sclorkPhazer->available);
        assert(sclorkDecimator != sclorkCatalog.end() &&
               sclorkDecimator->available);
        assert(sclorkCrossover != sclorkCatalog.end() &&
               sclorkCrossover->available);
        assert(sclorkPhazer->category == "Modulation and rhythm" &&
               sclorkPhazer->arguments.size() == 7);
        assert(sclorkDecimator->category == "Distortion and reduction" &&
               sclorkDecimator->arguments.size() == 5);
        assert(sclorkCrossover->category == "Distortion and reduction" &&
               sclorkCrossover->arguments.size() == 4);
        assert(disperserControls.size() == 4 &&
               disperserControls[1].name == "fx_frequency" &&
               disperserControls[1].minimum == 30.0f &&
               disperserControls[1].maximum == 18000.0f &&
               disperserControls[3].name == "fx_stages" &&
               disperserControls[3].minimum == 1.0f &&
               disperserControls[3].maximum == 24.0f);
        assert(fuzzControls.size() == 3 &&
               fuzzControls[1].name == "fx_drive" &&
               fuzzControls[1].minimum == 0.0f &&
               fuzzControls[1].maximum == 36.0f &&
               fuzzControls[2].name == "fx_tone" &&
               fuzzControls[2].minimum == 200.0f &&
               fuzzControls[2].maximum == 16000.0f);
        assert(firstConfiguredEffectSlot({{-1, 23, 24, -1}}) == 1);
        assert(firstConfiguredEffectSlot({{-1, -1, -1, -1}}) == -1);
        assert(chorusControls[1].name == "fx_rate" &&
               chorusControls[1].minimum == 0.05f &&
               chorusControls[1].maximum == 5.0f);
        assert(playerEffectControlSpecs("MissingEffect").empty());
    }
    {
        std::string source =
            "p1 >> pluck(P[0, 4], effect=\"Chorus\", fx_mix=0.2)\n";
        PlayerAssignment assignment;
        assert(findPlayerAssignmentAt(source, 1, assignment));
        assert(setPlayerEffectControl(source, assignment, 0, "fx_rate", "0.6"));
        assert(source.find("effect=\"Chorus\", fx_mix=0.2, fx_rate=0.6") !=
               std::string::npos);
    }
    {
        std::string source =
            "p1 >> sine(0, effects=[(\"Chorus\", {}), (\"Flanger\", {}), "
            "(\"Phaser\", {}), (\"Tremolo\", {})])\n";
        const auto original = source;
        CatalogEntry chorus{CatalogKind::ExternalEffect, "JPverb", "JPverb",
                            "loaded", {{"fx_mix", "0.25"}}, true};
        std::string error;
        assert(!applyCatalogEntry(source, 1, chorus, error));
        assert(source == original);
        assert(error.find("four effect") != std::string::npos);
    }
    float level = 0.0f;
    const float smoothing = 1.0f - std::exp(-1.0f / (44100.0f * 0.01f));
    for (int index = 0; index < 4410; ++index) {
        const float next = smoothEditorPlayerControl(level, 1.0f, smoothing);
        assert(next >= level && next - level < 0.003f);
        level = next;
    }
    assert(level > 0.999f);
    {
        const std::string source =
            "p1 >> saw(P[0, 2], dur=var([0.25, 0.5], 4))\n"
            "p9 >> sine(0)\n"
            "player >> pluck(0)\n";
        PlayerAssignment assignment;
        assert(findPlayerAssignmentAt(source, 7, assignment));
        assert(assignment.playerIndex == 0);
        assert(!findPlayerAssignmentAt(source, source.find("p9"), assignment));
        assert(!findPlayerAssignmentAt(source, source.find("player"), assignment));
    }
    {
        // Scintilla positions and the player parser both use UTF-8 byte offsets.
        const std::string source =
            "# \xE2\x99\xAB\np2 >> saw(P[0, 2], dur=0.5)\n";
        PlayerAssignment assignment;
        const auto caret = source.find("saw");
        assert(findPlayerAssignmentAt(source, caret, assignment));
        assert(assignment.playerIndex == 1);
    }
    {
        std::string source = "p2 >> saw(P[0, 2], dur=2, pan=0.25)  # keep\n";
        PlayerAssignment assignment;
        assert(findPlayerAssignmentAt(source, 5, assignment));
        assert(replacePlayerSynth(source, assignment, "triangle"));
        assert(source.find("p2 >> triangle(") == 0);
        assert(source.find("dur=2, pan=0.25") != std::string::npos);
        assert(source.find("# keep") != std::string::npos);
    }
    {
        std::string source =
            "p1 >> saw(P[0, 2], dur=var([0.25, 0.5], 4), amp=var([0.2, 0.4], 2))\n";
        PlayerAssignment assignment;
        assert(findPlayerAssignmentAt(source, 2, assignment));
        assert(setPlayerArgument(source, assignment, "amp", "0.65"));
        assert(source.find("amp=0.65") != std::string::npos);
        assert(source.find("dur=var([0.25, 0.5], 4)") != std::string::npos);
        assert(source.find("var([0.2, 0.4], 2)") == std::string::npos);
    }
    {
        std::string source = "p3 >> pluck(P[0, 4], dur=1)\n";
        PlayerAssignment assignment;
        assert(findPlayerAssignmentAt(source, 0, assignment));
        assert(setPlayerArgument(source, assignment, "cutoff", "1800"));
        assert(source.find("dur=1, cutoff=1800") != std::string::npos);
    }
    {
        std::string source =
            "p2 >> saw(P[0, 3], bits=var([0, 10, 6], 4), "
            "crush=var([1, 4, 12], 4))\n";
        PlayerAssignment assignment;
        assert(findPlayerAssignmentForIndex(source, 1, assignment));
        assert(setPlayerArgument(source, assignment, "bits", "8"));
        assert(source.find("bits=8") != std::string::npos);
        assert(source.find("bits=var(") == std::string::npos);
        assert(source.find("crush=var([1, 4, 12], 4)") != std::string::npos);
        assert(findPlayerAssignmentForIndex(source, 1, assignment));
        assert(setPlayerArgument(source, assignment, "crush", "6"));
        assert(source.find("crush=6") != std::string::npos);
        assert(source.find("bits=8") != std::string::npos);
    }
    {
        std::string source = "p1 >> saw(P[0, 2], effect=\"Phaser\", fx_mix=0.2)\n";
        PlayerAssignment assignment;
        assert(findPlayerAssignmentAt(source, 0, assignment));
        assert(setPlayerEffect(source, assignment, "Tremolo"));
        assert(source.find("effect=\"Tremolo\"") != std::string::npos);
        assert(source.find("fx_mix=0.2") != std::string::npos);
    }
    {
        std::string source = "p1 >> saw(P[0], effects=[])\n";
        PlayerAssignment assignment;
        assert(findPlayerAssignmentAt(source, 0, assignment));
        assert(setPlayerEffect(source, assignment, "Phaser"));
        assert(source.find("effects=[(\"Phaser\", {})]") != std::string::npos);
        assert(findPlayerAssignmentAt(source, 0, assignment));
        assert(setPlayerEffect(source, assignment, "Tremolo"));
        assert(source.find("(\"Phaser\", {}), (\"Tremolo\", {})") !=
               std::string::npos);
    }
    {
        std::string source =
            "p1 >> saw(0, effects=[(\"Chorus\", {})])\n";
        PlayerAssignment assignment;
        assert(findPlayerAssignmentAt(source, 0, assignment));
        assert(setPlayerEffectMix(source, assignment, "0.72"));
        assert(source.find("{\"fx_mix\": 0.72}") != std::string::npos);
    }
    {
        std::string source =
            "p1 >> saw(0, effects=[(\"Chorus\", {\"fx_rate\": 2})])\n";
        PlayerAssignment assignment;
        assert(findPlayerAssignmentAt(source, 0, assignment));
        assert(setPlayerEffectMix(source, assignment, "0.4"));
        assert(source.find("{\"fx_rate\": 2, \"fx_mix\": 0.4}") !=
               std::string::npos);
        assert(findPlayerAssignmentAt(source, 0, assignment));
        assert(setPlayerEffectMix(source, assignment, "0.8"));
        assert(source.find("{\"fx_rate\": 2, \"fx_mix\": 0.8}") !=
               std::string::npos);
    }
    {
        std::string source =
            "p1 >> saw(0, effects=[(\"A\", {}), (\"B\", {}), "
            "(\"C\", {}), (\"D\", {})])\n";
        PlayerAssignment assignment;
        assert(findPlayerAssignmentAt(source, 0, assignment));
        assert(!setPlayerEffect(source, assignment, "Tremolo"));
        assert(source.find("(\"Tremolo\", {})") == std::string::npos);
    }
    {
        std::string source =
            "p1 >> pluck(P[0, 4],\n    dur=0.5,\n)\n";
        PlayerAssignment assignment;
        assert(findPlayerAssignmentAt(source, 0, assignment));
        assert(setPlayerArgument(source, assignment, "amp", "0.4"));
        assert(source.find("amp=0.4)") != std::string::npos);
        assert(source.find(", ,") == std::string::npos);
    }
    {
        std::string source =
            "p1 >> saw(0, effects=[('Chorus', {'fx_mix': var([0.2, 0.8], 4), "
            "'fx_rate': 2}), ('Tremolo', {'fx_mix': 0.9})])\n";
        PlayerAssignment assignment;
        assert(findPlayerAssignmentAt(source, 0, assignment));
        assert(setPlayerEffectMix(source, assignment, "0.5"));
        assert(source.find("'fx_mix': 0.5, 'fx_rate': 2") !=
               std::string::npos);
        assert(source.find("('Tremolo', {'fx_mix': 0.9})") !=
               std::string::npos);
    }
    {
        std::string source =
            "p1 >> saw(0, effects=[('Chorus', {'fx_rate': 2,}),])\n";
        PlayerAssignment assignment;
        assert(findPlayerAssignmentAt(source, 0, assignment));
        assert(setPlayerEffectMix(source, assignment, "0.5"));
        assert(source.find("'fx_rate': 2, \"fx_mix\": 0.5") !=
               std::string::npos);
        assert(findPlayerAssignmentAt(source, 0, assignment));
        assert(setPlayerEffect(source, assignment, "Tremolo"));
        assert(source.find("}), (\"Tremolo\", {})]") !=
               std::string::npos);
    }
    {
        std::string source = "p1 >> saw(0)\n";
        PlayerAssignment assignment;
        assert(findPlayerAssignmentAt(source, 0, assignment));
        assert(!setPlayerEffect(source, assignment, "Bad Name"));
    }
    return 0;
}
