#include "python_runtime.h"
#include "lifecycle_trace.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <fstream>
#include <mutex>
#include <sstream>
#include <utility>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace {
std::atomic<unsigned long long> gScriptNumber{0};
constexpr std::size_t kEmbeddedSynthCount = 58;

#if defined(_WIN32)
using PySetPythonHome = void(__cdecl*)(const wchar_t*);
using PyInitializeEx = void(__cdecl*)(int);
using PyIsInitialized = int(__cdecl*)();
using PyEvalSaveThread = void*(__cdecl*)();
using PyRunSimpleStringFlags = int(__cdecl*)(const char*, void*);
using PyGilStateEnsure = int(__cdecl*)();
using PyGilStateRelease = void(__cdecl*)(int);

struct PythonApi {
    HMODULE module = nullptr;
    PySetPythonHome setPythonHome = nullptr;
    PyInitializeEx initializeEx = nullptr;
    PyIsInitialized isInitialized = nullptr;
    PyEvalSaveThread evalSaveThread = nullptr;
    PyRunSimpleStringFlags runSimpleStringFlags = nullptr;
    PyGilStateEnsure gilStateEnsure = nullptr;
    PyGilStateRelease gilStateRelease = nullptr;
};

PythonApi gPython;
std::mutex gPythonMutex;

template <typename T>
bool loadFunction(HMODULE module, const char* name, T& function) {
    function = reinterpret_cast<T>(GetProcAddress(module, name));
    return function != nullptr;
}
#endif

std::string pythonLiteral(const std::string& value) {
    std::string result = "'";
    result.reserve(value.size() + 2);
    for (const char character : value) {
        switch (character) {
        case '\\':
            result += "\\\\";
            break;
        case '\'':
            result += "\\'";
            break;
        case '\n':
            result += "\\n";
            break;
        case '\r':
            result += "\\r";
            break;
        default:
            result += character;
            break;
        }
    }
    result += '\'';
    return result;
}

std::string pythonStringTuple(const std::vector<std::string>& values) {
    std::ostringstream result;
    result << "(";
    for (std::size_t index = 0; index < values.size(); ++index) {
        if (index != 0)
            result << ", ";
        result << pythonLiteral(values[index]);
    }
    if (values.size() == 1)
        result << ",";
    result << ")";
    return result.str();
}

std::string pathAsUtf8(const std::filesystem::path& path) {
#if defined(_WIN32)
    const auto value = path.u8string();
    return std::string(value.begin(), value.end());
#else
    return path.string();
#endif
}

std::string makeCompatibilityScript(const std::string& sourcePath,
                                    const std::string& reportPath,
                                    const std::vector<std::string>& userSynthNames) {
    static constexpr char compatibilityChecker[] = R"PY(
import ast
import re

_USER_SYNTH_NAMES = globals().get('_USER_SYNTH_NAMES', ())
_COMPAT_CALLS = {
    'abs', 'all', 'any', 'bool', 'dict', 'divmod', 'enumerate', 'filter',
    'float', 'int', 'isinstance', 'len', 'list', 'map', 'max', 'min',
    'range', 'reversed', 'round', 'set', 'slice', 'sorted', 'str', 'sum',
    'tuple', 'zip', 'ValueError', 'TypeError', 'IndexError', 'OverflowError',
    'ZeroDivisionError',
    'tempo', 'scale', 'reverse', 'rotate', 'repeat', 'palindrome', 'stutter',
    'interleave', 'transpose', 'euclid', 'PAlt', 'PStretch', 'PStutter',
    'PShuf', 'PJoin', 'PBeat', 'PDur', 'PDelay', 'PStrum', 'PQuicken', 'PRhythm',
    'PZip', 'PZip2', 'PRand', 'PWhite', 'PWalk', 'PChain', 'PDelta', 'Pvar',
    'P10', 'PBern', 'PSine', 'PTri', 'PSum', 'PIndex', 'PxRand', 'PwRand',
    'PZ12', 'PFibMod',
    'PSquare', 'PSq', 'PRange', 'PStep', 'PEuclid', 'PEuclid2',
    'play', 'sequence', 'saw', 'pulse', 'sine', 'triangle', 'bass', 'varsaw',
    'swim', 'again', 'every', 'sleep', 'ramp',
    'dirt', 'jbass', 'noise', 'dub', 'growl', 'soprano', 'crunch', 'lazer', 'rave',
    'bell', 'gong', 'marimba', 'pluck', 'twang', 'donk', 'squish',
    'charm', 'spark', 'blip', 'scatter', 'orient', 'zap', 'fuzz', 'bug',
    'ripple', 'viola', 'nylon', 'arpy', 'dab', 'sawbass', 'dbass',
    'prophet', 'pads', 'pasha', 'ambi', 'sinepad', 'keys', 'klank',
    'feel', 'glass', 'soft', 'quin', 'space', 'scratch', 'creep',
    'snick', 'swell', 'razz', 'sitar', 'star', 'karp',
    'var', 'linvar', 'beats', 'seconds', 'bars', 'riser', 'drop', 'wow', 'tg',
    'Clock', 'Seed', 'Scale', 'Root', 'PGroup',
    'Player', 'PlayerPattern', 'Group', 'Master', 'MouseX', 'MouseY', 'userSynth', 'DiskIn', 'VDiskIn', 'DiskOut',
    '__build_class__'
}
_COMPAT_PATTERN_METHODS = {
    'reverse', 'rotate', 'mirror', 'accum', 'swap', 'repeat', 'duplicate',
    'iter', 'stretch',
    'loop', 'shuffle', 'deep_shuffle', 'sample', 'true_shuffle', 'shufflets',
    'invert', 'arp', 'splice',
    'sort', 'unduplicate', 'undup', 'replace', 'trim', 'ltrim', 'compress',
    'select', 'normalise',
    'norm', 'choose', 'zip', 'zipx', 'deepzip', 'deeprzip', 'map', 'pivot', 'layer',
    'stutter', 'palindrome', 'count', 'index', 'submap', 'concat',
    'add', 'abs', 'all', 'startswith', 'limit', 'every', 'copy',
    'asGroup', 'group', 'flatten', 'int', 'float', 'str', 'append', 'extend',
    'insert', 'pop', 'remove', 'set', 'alt', 'string', 'items', 'getitem',
    'getslice', 'setitem', 'eq', 'ne', 'i_rotate', 'i_reverse', 'i_sort',
    'i_shuf', 'transform', 'true_copy', 'convert_data', 'get_data',
    'get_methods', 'help', 'new', 'make', 'get_behaviour'
}
_COMPAT_PATTERN_CALLS = {
    'PAlt', 'PStretch', 'PStutter', 'PShuf', 'PJoin', 'PBeat', 'PDur',
    'PDelay', 'PStrum', 'PQuicken', 'PRhythm', 'PZip', 'PZip2', 'PRand',
    'PWhite', 'PWalk', 'PChain', 'PDelta', 'Pvar', 'PZ12', 'PFibMod',
    'PSquare', 'PSq',
    'PRange', 'PStep', 'PEuclid', 'PEuclid2', 'P10', 'PBern', 'PSine',
    'PTri', 'PSum', 'PIndex', 'PxRand', 'PwRand', 'reverse', 'rotate', 'repeat',
    'palindrome', 'stutter', 'interleave', 'transpose', 'euclid', 'ramp'
}
_COMPAT_WAVES = {'saw', 'pulse', 'sine', 'triangle', 'bass', 'varsaw', 'dirt',
                 'jbass', 'noise', 'dub', 'growl', 'soprano', 'crunch', 'lazer', 'rave',
                 'bell', 'gong', 'marimba', 'pluck', 'twang', 'donk', 'squish',
                 'charm', 'spark', 'blip', 'scatter', 'orient', 'zap',
                 'fuzz', 'bug', 'ripple', 'viola', 'nylon', 'arpy', 'dab',
                 'sawbass', 'dbass', 'prophet', 'pads', 'pasha', 'ambi',
                 'sinepad', 'keys', 'klank', 'feel', 'glass', 'soft', 'quin',
                 'space', 'scratch', 'creep', 'snick', 'swell', 'razz',
                 'sitar', 'star', 'karp'}
_COMPAT_WAVE_KEYWORDS = {
    'notes', 'dur', 'oct', 'sus', 'scale', 'root', 'amp', 'pan', 'cutoff', 'echo', 'decay',
    'span', 'until', 'chance', 'loaf', 'on',
    'delay', 'delaytime', 'echomix', 'feedback', 'velocity', 'rate', 'atk', 'rel', 'reverb', 'room', 'mix', 'damp', 'revtime', 'spread', 'lpf', 'lpr', 'hpf', 'hpr', 'bpf', 'bpr', 'bpnoise', 'swell', 'strum',
    'vib', 'depth', 'vibdepth', 'slide', 'slidefrom', 'slidedelay',
    'bend', 'benddelay', 'pshift', 'bits', 'crush', 'lforate', 'lfowidth', 'rq', 'fmod', 'blur',
    'shape', 'drive', 'chop', 'spin', 'cut', 'coarse', 'formant', 'effect', 'fx_event', 'fx_event_mix', 'fx_vib', 'fx_depth',
    'fx_lforate', 'fx_lfowidth', 'fx_rq', 'fx_blur', 'fx_mix', 'fx_t60',
    'fx_damp', 'fx_size', 'fx_earlydiff', 'fx_moddepth', 'fx_modfreq',
    'fx_delay', 'fx_diff', 'fx_feedback', 'fx_rate', 'fx_spread', 'fx_tone',
    'fx_center', 'fx_shape', 'fx_phase', 'fx_time', 'fx_period',
    'fx_length', 'fx_attack', 'fx_frequency', 'fx_q', 'fx_stages',
    'fx_drive', 'fx_ratio', 'fx_window', 'fx_room', 'fx_threshold',
    'fx_hold', 'fx_release', 'fx_knee', 'fx_bits',
    'fx_freq', 'fx_gain', 'fx_structure', 'fx_brightness', 'fx_damping',
    'fx_predelay', 'fx_decay', 'fx_mod_depth',
    'fx_taps', 'fx_probability', 'fx_bpm', 'fx_character', 'fx_interval'
}
_USER_SYNTH_KEYWORDS = {
    'notes', 'dur', 'oct', 'sus', 'scale', 'root', 'amp', 'pan', 'cutoff',
    'span', 'until', 'chance', 'loaf', 'on',
    'echo', 'decay', 'delay', 'delaytime', 'echomix', 'feedback', 'velocity',
    'rate', 'atk', 'rel', 'reverb', 'room', 'mix', 'damp', 'revtime',
    'spread', 'lpf', 'lpr', 'hpf', 'hpr', 'bpf', 'bpr', 'bpnoise', 'swell',
    'strum', 'vib', 'depth', 'vibdepth', 'slide', 'slidefrom', 'slidedelay',
    'bend', 'benddelay', 'pshift', 'bits', 'crush', 'lforate', 'lfowidth', 'rq', 'fmod', 'blur',
    'shape', 'drive', 'chop', 'spin', 'cut', 'coarse', 'formant', 'effect', 'fx_event', 'fx_event_mix', 'fx_vib', 'fx_depth',
    'fx_lforate', 'fx_lfowidth', 'fx_rq', 'fx_blur', 'fx_mix', 'fx_t60',
    'fx_damp', 'fx_size', 'fx_earlydiff', 'fx_moddepth', 'fx_modfreq',
    'fx_delay', 'fx_diff', 'fx_feedback', 'fx_rate', 'fx_spread', 'fx_tone',
    'fx_center', 'fx_shape', 'fx_phase', 'fx_time', 'fx_period',
    'fx_length', 'fx_attack', 'fx_frequency', 'fx_q', 'fx_stages',
    'fx_drive', 'fx_ratio', 'fx_window', 'fx_room', 'fx_threshold',
    'fx_hold', 'fx_release', 'fx_knee', 'fx_bits',
    'fx_freq', 'fx_structure', 'fx_brightness', 'fx_damping',
    'fx_predelay', 'fx_decay', 'fx_mod_depth',
    'fx_taps', 'fx_probability', 'fx_bpm', 'fx_character', 'fx_interval',
}
_COMPAT_SEQUENCE_KEYWORDS = {
    'notes', 'step', 'duration', 'velocity', 'offset', 'degrees', 'synth',
    'span', 'until', 'chance', 'loaf', 'on',
    'amp', 'pan', 'cutoff', 'echo', 'decay', 'delay', 'delaytime', 'echomix', 'feedback', 'atk', 'rel', 'reverb', 'room', 'mix', 'damp', 'revtime', 'spread', 'lpf', 'lpr', 'hpf', 'hpr', 'bpf', 'bpr', 'bpnoise', 'swell', 'root', 'strum', 'rate',
    'shape', 'drive', 'vib', 'depth', 'vibdepth', 'slide', 'slidefrom',
    'slidedelay', 'bend', 'benddelay', 'pshift', 'bits', 'crush', 'chop', 'spin', 'cut', 'coarse', 'formant', 'effect', 'fx_event', 'fx_event_mix',
    'fx_vib', 'fx_depth', 'fx_lforate', 'fx_lfowidth', 'fx_rq',
    'fx_blur', 'fx_mix', 'fx_t60', 'fx_damp', 'fx_size',
    'fx_earlydiff', 'fx_moddepth', 'fx_modfreq', 'fx_delay', 'fx_diff',
    'fx_feedback', 'fx_rate', 'fx_spread', 'fx_tone', 'fx_center',
    'fx_shape', 'fx_phase', 'fx_time', 'fx_period', 'fx_length', 'fx_attack',
    'fx_frequency', 'fx_q', 'fx_stages', 'fx_drive', 'fx_ratio',
    'fx_window', 'fx_room', 'fx_threshold', 'fx_hold', 'fx_release',
    'fx_knee', 'fx_bits', 'fx_freq', 'fx_structure', 'fx_brightness',
    'fx_damping', 'fx_predelay', 'fx_decay', 'fx_mod_depth',
    'fx_taps', 'fx_probability', 'fx_bpm', 'fx_character', 'fx_interval'
}
_COMPAT_NOTE_PLAY_KEYWORDS = {'notes', 'step', 'duration', 'velocity', 'offset', 'degrees', 'span', 'until', 'chance', 'loaf', 'on', 'strum', 'pshift', 'bits', 'crush', 'shape', 'drive', 'chop', 'spin', 'cut', 'coarse', 'formant', 'effect', 'effects', 'fx_event', 'fx_event_mix', 'fx_vib', 'fx_depth', 'fx_lforate', 'fx_lfowidth', 'fx_rq', 'fx_blur', 'fx_mix', 'fx_t60', 'fx_damp', 'fx_size', 'fx_earlydiff', 'fx_moddepth', 'fx_modfreq', 'fx_delay', 'fx_diff', 'fx_feedback', 'fx_rate', 'fx_spread', 'fx_tone', 'fx_center', 'fx_shape', 'fx_phase', 'fx_time', 'fx_period', 'fx_length', 'fx_attack', 'fx_frequency', 'fx_q', 'fx_stages', 'fx_drive', 'fx_ratio', 'fx_window', 'fx_room', 'fx_threshold', 'fx_hold', 'fx_release', 'fx_knee', 'fx_bits', 'fx_freq', 'fx_structure', 'fx_brightness', 'fx_damping', 'fx_predelay', 'fx_decay', 'fx_mod_depth', 'fx_taps', 'fx_probability', 'fx_bpm', 'fx_character', 'fx_interval'}
_COMPAT_PLAYER_EFFECT_CONTROLS = {
    'AirwindowsTapeDelay2': {
        'fx_mix', 'fx_vib', 'fx_depth', 'fx_lforate',
        'fx_lfowidth', 'fx_rq', 'fx_blur'},
    'AirwindowsEchojam': {
        'fx_mix', 'fx_vib', 'fx_depth', 'fx_lforate', 'fx_blur'},
    'JPverb': {
        'fx_mix', 'fx_t60', 'fx_damp', 'fx_size', 'fx_earlydiff',
        'fx_moddepth', 'fx_modfreq'},
    'Greyhole': {
        'fx_mix', 'fx_delay', 'fx_damp', 'fx_size', 'fx_diff',
        'fx_feedback', 'fx_moddepth'},
    'Chorus': {
        'fx_mix', 'fx_rate', 'fx_depth', 'fx_delay', 'fx_spread',
        'fx_feedback', 'fx_tone'},
    'Flanger': {
        'fx_mix', 'fx_rate', 'fx_depth', 'fx_delay', 'fx_spread',
        'fx_feedback', 'fx_tone'},
    'Phaser': {
        'fx_mix', 'fx_rate', 'fx_depth', 'fx_center', 'fx_spread',
        'fx_feedback', 'fx_tone'},
    'Tremolo': {
        'fx_mix', 'fx_rate', 'fx_depth', 'fx_shape', 'fx_spread',
        'fx_phase', 'fx_tone'},
    'SCLOrkPhazerFX': {
        'fx_mix', 'fx_rate', 'fx_depth', 'fx_center', 'fx_spread',
        'fx_q', 'fx_tone'},
    'SCLOrkDecimatorFX': {
        'fx_mix', 'fx_rate', 'fx_bits', 'fx_drive', 'fx_tone'},
    'SCLOrkCrossoverDistortionFX': {
        'fx_mix', 'fx_drive', 'fx_shape', 'fx_tone'},
    'LimutPingPong': {'fx_mix', 'fx_time', 'fx_feedback'},
    'LimutDuck': {
        'fx_mix', 'fx_period', 'fx_depth', 'fx_length', 'fx_attack'},
    'LimutDisperser': {
        'fx_mix', 'fx_frequency', 'fx_q', 'fx_stages'},
    'LimutFuzz': {'fx_mix', 'fx_drive', 'fx_tone'},
    'LimutShifter': {'fx_mix', 'fx_ratio', 'fx_window'},
    'LimutShimmer': {
        'fx_mix', 'fx_ratio', 'fx_window', 'fx_room', 'fx_damp'},
    'LimutGatedVerb': {
        'fx_mix', 'fx_room', 'fx_damp', 'fx_threshold', 'fx_hold',
        'fx_attack', 'fx_release'},
    'LimutCompressor': {
        'fx_mix', 'fx_threshold', 'fx_ratio', 'fx_attack', 'fx_release',
        'fx_knee'},
    'PortedResonatorFX': {
        'fx_mix', 'fx_freq', 'fx_structure', 'fx_brightness', 'fx_damping'},
    'PortedFverbFX': {
        'fx_mix', 'fx_predelay', 'fx_decay', 'fx_damping', 'fx_mod_depth'},
    'PortedAnalogTapeFX': {
        'fx_mix', 'fx_bias', 'fx_saturation', 'fx_drive'},
    'PortedAnalogChewFX': {
        'fx_mix', 'fx_depth', 'fx_frequency', 'fx_variance'},
    'PortedAnalogDegradeFX': {
        'fx_mix', 'fx_depth', 'fx_amount', 'fx_variance', 'fx_envelope'},
    'PortedAnalogLossFX': {
        'fx_mix', 'fx_gap', 'fx_thick', 'fx_space', 'fx_speed'},
    'PortedAnalogPhaserFX': {
        'fx_mix', 'fx_rate', 'fx_skew', 'fx_feedback', 'fx_modulation',
        'fx_stages'},
    'PortedAnalogVintageDistortionFX': {
        'fx_mix', 'fx_drivegain', 'fx_bias', 'fx_lowgain', 'fx_highgain',
        'fx_shelvingfreq'},
    'PortedLockhartWavefolderFX': {
        'fx_mix', 'fx_bias', 'fx_pregain'},
    'PortedDCompressorFX': {
        'fx_mix', 'fx_ratio', 'fx_threshold', 'fx_attack', 'fx_release',
        'fx_makeup', 'fx_automakeup'},
    'DexterGranularFX': {
        'fx_mix', 'fx_mode', 'fx_density', 'fx_size',
        'fx_pitch', 'fx_position', 'fx_freeze'},
    'DexterMultiTapDelayFX': {
        'fx_mix', 'fx_mode', 'fx_time', 'fx_taps', 'fx_feedback',
        'fx_probability', 'fx_bpm'},
    'DexterFeedbackDelayFX': {
        'fx_mix', 'fx_time', 'fx_feedback', 'fx_mode', 'fx_pitch',
        'fx_interval', 'fx_probability'},
    'AVLivePlateFX': {'fx_mix', 'fx_decay', 'fx_damp'},
    'AVLiveSpringFX': {'fx_mix', 'fx_decay'},
    'AVLiveMoogFilterFX': {'fx_mix', 'fx_freq', 'fx_gain', 'fx_drive'},
    'AVLiveMS20FilterFX': {'fx_mix', 'fx_freq', 'fx_q', 'fx_drive'},
    'AVLiveLadderFilterFX': {'fx_mix', 'fx_freq', 'fx_q', 'fx_drive'}
}
_PORTED_EFFECT_KEYWORDS = {
    'fx_bias', 'fx_saturation', 'fx_amount', 'fx_variance', 'fx_envelope',
    'fx_gap', 'fx_thick', 'fx_space', 'fx_speed', 'fx_skew',
    'fx_modulation', 'fx_drivegain', 'fx_lowgain', 'fx_highgain',
    'fx_shelvingfreq', 'fx_pregain', 'fx_makeup', 'fx_automakeup'
}
_GRANULAR_EFFECT_KEYWORDS = {
    'fx_mode', 'fx_density', 'fx_size', 'fx_pitch',
    'fx_position', 'fx_freeze'
}
for _effect_keywords in (_COMPAT_WAVE_KEYWORDS, _USER_SYNTH_KEYWORDS,
                         _COMPAT_SEQUENCE_KEYWORDS):
    _effect_keywords.update(_PORTED_EFFECT_KEYWORDS)
    _effect_keywords.update(_GRANULAR_EFFECT_KEYWORDS)
_COMPAT_NOTE_PLAY_KEYWORDS.update(_PORTED_EFFECT_KEYWORDS)
_COMPAT_NOTE_PLAY_KEYWORDS.update(_GRANULAR_EFFECT_KEYWORDS)
for _effect_keywords in (_COMPAT_WAVE_KEYWORDS, _USER_SYNTH_KEYWORDS,
                         _COMPAT_SEQUENCE_KEYWORDS, _COMPAT_NOTE_PLAY_KEYWORDS):
    _effect_keywords.add('effects')
_COMPAT_SAMPLE_PLAY_KEYWORDS = (_COMPAT_SEQUENCE_KEYWORDS - {'notes', 'step', 'duration', 'degrees', 'synth', 'root', 'strum'}) | {'dur', 'sus', 'sample', 'start', 'end', 'loop'}
_COMPAT_PLAY_KEYWORDS = _COMPAT_NOTE_PLAY_KEYWORDS | _COMPAT_SAMPLE_PLAY_KEYWORDS
_COMPAT_SAMPLE_SYMBOLS = 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ&*@^:$=!/#-%+?~\\1234'
_COMPAT_SCALE_NAMES = {
    'chromatic', 'major', 'minor', 'natural_minor', 'aeolian', 'dorian',
    'dorian2', 'mixolydian', 'major_pentatonic', 'majorPentatonic',
    'minor_pentatonic', 'minorPentatonic', 'melodic_minor', 'melodicMinor',
    'melodic_major', 'melodicMajor', 'harmonic_minor', 'harmonicMinor',
    'harmonic_major', 'harmonicMajor', 'diminished', 'egyptian', 'yu', 'zhi',
    'phrygian', 'prometheus', 'indian', 'locrian', 'locrian_major',
    'locrianMajor', 'lydian', 'lydian_minor', 'lydianMinor', 'custom',
    'hungarian_minor', 'hungarianMinor', 'romanian_minor', 'romanianMinor',
    'chinese', 'whole_tone', 'wholeTone', 'half_whole', 'halfWhole',
    'whole_half', 'wholeHalf', 'bebop_maj', 'bebopMaj', 'bebop_dorian',
    'bebopDorian', 'bebop_dom', 'bebopDom', 'bebop_mel_min', 'bebopMelMin',
    'blues', 'min_maj', 'minMaj', 'susb9', 'lydian_aug', 'lydianAug',
    'lydian_dom', 'lydianDom', 'mel_min5th', 'melMin5th', 'half_dim',
    'halfDim', 'altered'
}
_COMPAT_GROUP_CONTROLS = {
    'amp', 'pan', 'cutoff', 'echo', 'delaytime', 'atk', 'rel', 'reverb',
    'room', 'mix', 'damp', 'revtime', 'spread', 'lpf', 'lpr', 'hpf',
    'hpr', 'bpf', 'bpr', 'decay', 'echomix', 'feedback', 'bpnoise', 'swell',
    'degree', 'dur', 'sus', 'oct', 'scale', 'root', 'shape', 'drive',
    'chop', 'spin', 'cut', 'coarse', 'formant'
}
_COMPAT_GROUP_METHODS = {
    'add', 'stop', 'mute', 'unmute', 'solo', 'only',
    'every', 'often', 'sometimes', 'rarely'
}

def _compat_validate_play_string(text):
    pairs = {'[':']', '(' :')', '{':'}', '<':'>'}
    stack = []
    symbols = 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ&*@^:$=!/#-%+?~\\1234'
    index = 0
    while index < len(text):
        character = text[index]
        if character == '|':
            closing = text.find('|', index + 1)
            if closing < 0:
                raise ValueError("missing closing '|' in sample-index selector; use |x1|")
            selector = text[index + 1:closing]
            if (len(selector) != 2 or selector[0] not in symbols or
                    selector[1] not in '0123456789'):
                raise ValueError('sample-index selector must contain one sample symbol and one digit, like |x1|')
            index = closing + 1
            continue
        if character in pairs:
            stack.append((pairs[character], character, index))
            if len(stack) > 8:
                raise ValueError('sample-string nesting is limited to 8 levels')
        elif character in ')]}>':
            if not stack or stack[-1][0] != character:
                raise ValueError('unmatched closing delimiter ' + character + ' in sample string')
            if index == stack[-1][2] + 1:
                raise ValueError('empty group in sample string')
            stack.pop()
        elif not character.isspace() and character not in symbols:
            raise ValueError('unsupported sample-string character ' + repr(character))
        index += 1
    if stack:
        raise ValueError('missing closing delimiter ' + stack[-1][0] + ' in sample string')

class _DexterFoxDotCompatibilityVisitor(ast.NodeVisitor):
    def __init__(self, tree):
        self.diagnostics = []
        self._seen = set()
        self.defined = set()
        self.group_names = {'p_all'}
        self.pattern_names = set()
        self.pvar_names = set()
        self._current_swim = None
        self._swim_condition_depth = 0
        for node in ast.walk(tree):
            if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef)):
                self.defined.add(node.name)
                if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef)):
                    for arg in node.args.posonlyargs + node.args.args + node.args.kwonlyargs:
                        self.defined.add(arg.arg)
                    if node.args.vararg:
                        self.defined.add(node.args.vararg.arg)
                    if node.args.kwarg:
                        self.defined.add(node.args.kwarg.arg)
            elif isinstance(node, ast.Name) and isinstance(node.ctx, ast.Store):
                self.defined.add(node.id)
            if (isinstance(node, ast.Assign) and isinstance(node.value, ast.Call) and
                    isinstance(node.value.func, ast.Name) and
                    node.value.func.id in {'Group', 'Master'}):
                for target in node.targets:
                    if isinstance(target, ast.Name):
                        self.group_names.add(target.id)

    def _is_group_expression(self, node):
        if isinstance(node, ast.Call) and isinstance(node.func, ast.Name):
            return node.func.id in {'Group', 'Master'}
        return isinstance(node, ast.Name) and node.id in self.group_names

    def _is_pvar_expression(self, node):
        if isinstance(node, ast.Call) and isinstance(node.func, ast.Name):
            return node.func.id == 'Pvar'
        return isinstance(node, ast.Name) and node.id in self.pvar_names

    def add(self, line, message):
        item = (int(line or 1), message)
        if item not in self._seen:
            self._seen.add(item)
            self.diagnostics.append(item)

    def _pattern_kind(self, node):
        if isinstance(node, ast.Constant):
            if isinstance(node.value, str):
                return 'sample'
            if node.value is None or (
                    isinstance(node.value, (int, float)) and
                    not isinstance(node.value, bool)):
                return 'numeric'
            return None
        if isinstance(node, ast.Subscript) and isinstance(node.value, ast.Name) and node.value.id == 'P':
            values = node.slice.elts if isinstance(node.slice, ast.Tuple) else [node.slice]
            kinds = {kind for kind in (self._pattern_kind(value) for value in values)
                     if kind is not None}
            if 'mixed' in kinds or len(kinds) > 1:
                return 'mixed'
            return next(iter(kinds)) if kinds else None
        if isinstance(node, (ast.List, ast.Tuple)):
            kinds = {kind for kind in (self._pattern_kind(value) for value in node.elts)
                     if kind is not None}
            if 'mixed' in kinds or len(kinds) > 1:
                return 'mixed'
            return next(iter(kinds)) if kinds else None
        if isinstance(node, ast.BinOp) and isinstance(
                node.op, (ast.BitAnd, ast.BitOr)):
            kinds = {kind for kind in (
                self._pattern_kind(node.left), self._pattern_kind(node.right))
                     if kind is not None}
            if 'mixed' in kinds or len(kinds) > 1:
                return 'mixed'
            return next(iter(kinds)) if kinds else None
        if isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id in {'PZip', 'PZip2'}:
            limit = 8 if node.func.id == 'PZip' else 2
            arguments = list(node.args[:limit])
            arguments.extend(keyword.value for keyword in node.keywords
                             if keyword.arg in {'pat1', 'pat2'})
            kinds = {kind for kind in (self._pattern_kind(value) for value in arguments)
                     if kind is not None}
            if 'mixed' in kinds or len(kinds) > 1:
                return 'mixed'
            return next(iter(kinds)) if kinds else None
        if isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id == 'Pvar':
            values = (node.args[0] if node.args else next(
                (keyword.value for keyword in node.keywords
                 if keyword.arg == 'patterns'), None))
            if values is None:
                return None
            patterns = (values.elts if isinstance(values, (ast.List, ast.Tuple))
                        else [values])
            kinds = {kind for kind in (self._pattern_kind(value) for value in patterns)
                     if kind is not None}
            if 'mixed' in kinds or len(kinds) > 1:
                return 'mixed'
            return next(iter(kinds)) if kinds else None
        if isinstance(node, ast.Call) and isinstance(node.func, ast.Name):
            if node.func.id == 'PIndex':
                return 'numeric'
            if node.func.id in {'PxRand', 'PwRand'}:
                sourceName = 'start' if node.func.id == 'PxRand' else 'values'
                source = (node.args[0] if node.args else next(
                    (keyword.value for keyword in node.keywords
                     if keyword.arg == sourceName), None))
                if source is not None:
                    return self._pattern_kind(source)
            if node.func.id in {'PRange', 'ramp', 'PSq', 'PEuclid', 'P10', 'PBern',
                                'PSine', 'PTri', 'PSum'}:
                return 'numeric'
            if node.func.id in {'PStep', 'PEuclid2'}:
                if node.func.id == 'PStep':
                    value = (node.args[1] if len(node.args) > 1 else next(
                        (keyword.value for keyword in node.keywords
                         if keyword.arg == 'value'), None))
                    default = (node.args[2] if len(node.args) > 2 else next(
                        (keyword.value for keyword in node.keywords
                         if keyword.arg == 'default'), ast.Constant(0)))
                    candidates = (value, default)
                else:
                    low = (node.args[2] if len(node.args) > 2 else next(
                        (keyword.value for keyword in node.keywords
                         if keyword.arg == 'lo'), None))
                    high = (node.args[3] if len(node.args) > 3 else next(
                        (keyword.value for keyword in node.keywords
                         if keyword.arg == 'hi'), None))
                    candidates = (low, high)
                kinds = {kind for kind in (
                    self._pattern_kind(value) for value in candidates)
                         if kind is not None}
                if 'mixed' in kinds or len(kinds) > 1:
                    return 'mixed'
                return next(iter(kinds)) if kinds else None
        if isinstance(node, ast.Call) and isinstance(node.func, ast.Attribute):
            return self._pattern_kind(node.func.value)
        return None

    def _finite_pattern_expression(self, node):
        if isinstance(node, ast.Name):
            return node.id in self.pattern_names
        if isinstance(node, ast.Subscript) and isinstance(
                node.value, ast.Name) and node.value.id == 'P':
            return self._pattern_kind(node) is not None
        if isinstance(node, ast.BinOp) and isinstance(
                node.op, (ast.BitAnd, ast.BitOr)):
            return (self._finite_pattern_expression(node.left) and
                    self._finite_pattern_expression(node.right))
        if isinstance(node, ast.Call):
            if isinstance(node.func, ast.Name):
                return node.func.id in _COMPAT_PATTERN_CALLS
            if (isinstance(node.func, ast.Attribute) and
                    node.func.attr in _COMPAT_PATTERN_METHODS):
                return self._finite_pattern_expression(node.func.value)
        return False

    def _check_pattern_kinds(self, nodes, line, helper_name):
        kinds = {self._pattern_kind(node) for node in nodes}
        kinds.discard(None)
        if 'mixed' in kinds or len(kinds) > 1:
            self.add(line, helper_name +
                     ' cannot mix numeric note patterns with sample-symbol patterns.')

    def _check_fixed_signature(self, node, function_name, parameters,
                               required_count):
        assigned = set(parameters[:len(node.args)])
        if len(node.args) > len(parameters):
            self.add(node.lineno, function_name + ' accepts at most ' +
                     str(len(parameters)) + ' positional arguments.')
        for keyword in node.keywords:
            if keyword.arg is None:
                self.add(keyword.lineno or node.lineno,
                         function_name + ' does not accept dynamic keyword expansion.')
            elif keyword.arg not in parameters:
                self.add(keyword.lineno or node.lineno, function_name +
                         ' does not support keyword ' + keyword.arg + '.')
            elif keyword.arg in assigned:
                self.add(keyword.lineno or node.lineno, function_name +
                         ' received ' + keyword.arg + ' more than once.')
            else:
                assigned.add(keyword.arg)
        missing = [parameter for parameter in parameters[:required_count]
                   if parameter not in assigned]
        if missing:
            self.add(node.lineno, function_name + ' requires ' +
                     ', '.join(missing) + '.')

    def _swim_decorator(self, node):
        decorators = [
            decorator for decorator in node.decorator_list
            if (isinstance(decorator, ast.Name) and decorator.id == 'swim') or
            (isinstance(decorator, ast.Call) and
             isinstance(decorator.func, ast.Name) and
             decorator.func.id == 'swim')
        ]
        if not decorators:
            return False
        if len(decorators) != 1 or len(node.decorator_list) != 1:
            self.add(node.lineno, '@swim must be the function’s only decorator.')
        decorator = decorators[0]
        if isinstance(decorator, ast.Call):
            if decorator.args:
                self.add(node.lineno, '@swim accepts cycles and period as keywords.')
            seen = set()
            for keyword in decorator.keywords:
                if keyword.arg not in {'cycles', 'period', 'periods'} or keyword.arg in seen:
                    self.add(keyword.lineno or node.lineno,
                             '@swim supports only cycles, period, or periods once each.')
                    continue
                seen.add(keyword.arg)
                value = keyword.value
                if keyword.arg == 'cycles':
                    valid = (
                        isinstance(value, ast.Constant) and
                        isinstance(value.value, int) and
                        not isinstance(value.value, bool) and
                        1 <= value.value <= 32)
                    if not valid:
                        self.add(value.lineno or node.lineno,
                                 '@swim cycles must be a literal integer from 1 to 32.')
                elif keyword.arg == 'period':
                    valid = (
                        isinstance(value, ast.Constant) and
                        isinstance(value.value, (int, float)) and
                        not isinstance(value.value, bool) and
                        0.001 <= value.value <= 4096.0)
                    if not valid:
                        self.add(value.lineno or node.lineno,
                                 '@swim period must be a literal from 0.001 to 4096 beats.')
                else:
                    if isinstance(value, ast.Subscript):
                        literal = (
                            isinstance(value.value, ast.Name) and
                            value.value.id == 'P')
                        values = (value.slice.elts
                                  if isinstance(value.slice, ast.Tuple)
                                  else [value.slice])
                    elif isinstance(value, (ast.List, ast.Tuple)):
                        literal = True
                        values = value.elts
                    else:
                        literal = False
                        values = []
                    valid = (
                        literal and 1 <= len(values) <= 32 and
                        all(isinstance(item, ast.Constant) and
                            isinstance(item.value, (int, float)) and
                            not isinstance(item.value, bool) and
                            0.001 <= item.value <= 4096.0
                            for item in values))
                    if not valid:
                        self.add(
                            value.lineno or node.lineno,
                            '@swim periods must be a literal P[...] or list/tuple of 1 to 32 values from 0.001 to 4096 beats.')
            if 'period' in seen and 'periods' in seen:
                self.add(
                    node.lineno,
                    '@swim period and periods cannot be specified together.')
        return True

    def _swim_condition_literal(self, node):
        if (isinstance(node, ast.Constant) and
                isinstance(node.value, int) and
                not isinstance(node.value, bool) and
                abs(node.value) <= 1000000):
            return node.value
        if (isinstance(node, ast.UnaryOp) and
                isinstance(node.op, (ast.UAdd, ast.USub)) and
                isinstance(node.operand, ast.Constant) and
                isinstance(node.operand.value, int) and
                not isinstance(node.operand.value, bool) and
                abs(node.operand.value) <= 1000000):
            value = node.operand.value
            return -value if isinstance(node.op, ast.USub) else value
        return None

    def _swim_every_call_valid(self, node):
        if (not isinstance(node, ast.Call) or
                not isinstance(node.func, ast.Name) or
                node.func.id != 'every' or
                len(node.args) not in (1, 2) or
                any(keyword.arg != 'offset' for keyword in node.keywords) or
                len(node.keywords) > 1):
            return False
        count = self._swim_condition_literal(node.args[0])
        if count is None or not 1 <= count <= 32:
            return False
        if len(node.args) == 2:
            if node.keywords:
                return False
            offset = self._swim_condition_literal(node.args[1])
        elif node.keywords:
            offset = self._swim_condition_literal(node.keywords[0].value)
        else:
            offset = 0
        return offset is not None and 0 <= offset < count

    def _swim_sleep_call_valid(self, node):
        if (not isinstance(node, ast.Call) or
                not isinstance(node.func, ast.Name) or
                node.func.id != 'sleep' or len(node.args) != 1 or
                node.keywords):
            return False
        value = node.args[0]
        if (isinstance(value, ast.Subscript) and
                isinstance(value.value, ast.Name) and
                value.value.id == 'P'):
            values = (value.slice.elts
                      if isinstance(value.slice, ast.Tuple)
                      else [value.slice])
        elif isinstance(value, (ast.List, ast.Tuple)):
            values = value.elts
        else:
            values = [value]
        if not 1 <= len(values) <= 256:
            return False
        for item in values:
            sign = 1
            if isinstance(item, ast.UnaryOp) and isinstance(
                    item.op, (ast.UAdd, ast.USub)):
                sign = -1 if isinstance(item.op, ast.USub) else 1
                item = item.operand
            if (not isinstance(item, ast.Constant) or
                    isinstance(item.value, bool) or
                    not isinstance(item.value, (int, float))):
                return False
            beats = sign * item.value
            if (beats != beats or beats in (float('inf'), float('-inf')) or
                    not 0.0 <= beats <= 4096.0):
                return False
        return True

    def _swim_condition_value(self, node, depth=0, budget=None):
        if budget is None:
            budget = [0]
        budget[0] += 1
        if budget[0] > 32 or depth > 8:
            return False
        if isinstance(node, ast.Name):
            return node.id == 'i' and isinstance(node.ctx, ast.Load)
        if isinstance(node, ast.Call) and isinstance(node.func, ast.Name):
            return self._swim_every_call_valid(node)
        if self._swim_condition_literal(node) is not None:
            return True
        if isinstance(node, ast.UnaryOp) and isinstance(node.op, (ast.UAdd, ast.USub)):
            return self._swim_condition_value(node.operand, depth + 1, budget)
        if isinstance(node, ast.BinOp):
            if not isinstance(node.op, (ast.Add, ast.Sub, ast.Mult,
                                        ast.FloorDiv, ast.Mod)):
                return False
            if isinstance(node.op, (ast.FloorDiv, ast.Mod)):
                divisor = self._swim_condition_literal(node.right)
                if divisor in (None, 0):
                    return False
            return (
                self._swim_condition_value(node.left, depth + 1, budget) and
                self._swim_condition_value(node.right, depth + 1, budget))
        return False

    def _swim_condition_test(self, node, depth=0, budget=None):
        if budget is None:
            budget = [0]
        budget[0] += 1
        if budget[0] > 32 or depth > 8:
            return False
        if isinstance(node, ast.Compare):
            comparisons = (ast.Eq, ast.NotEq, ast.Lt, ast.LtE,
                           ast.Gt, ast.GtE)
            return (
                1 <= len(node.ops) <= 4 and
                len(node.comparators) == len(node.ops) and
                all(isinstance(op, comparisons) for op in node.ops) and
                self._swim_condition_value(node.left, depth + 1, budget) and
                all(self._swim_condition_value(value, depth + 1, budget)
                    for value in node.comparators))
        if isinstance(node, ast.BoolOp):
            return (
                isinstance(node.op, (ast.And, ast.Or)) and
                2 <= len(node.values) <= 4 and
                all(self._swim_condition_test(value, depth + 1, budget)
                    for value in node.values))
        if isinstance(node, ast.UnaryOp) and isinstance(node.op, ast.Not):
            return self._swim_condition_test(node.operand, depth + 1, budget)
        return self._swim_condition_value(node, depth + 1, budget)

    def _swim_statement(self, statement, nesting=0, function_name=None):
        if isinstance(statement, ast.Expr):
            value = statement.value
            if (isinstance(value, ast.BinOp) and
                    isinstance(value.op, ast.RShift) and
                    isinstance(value.left, ast.Name) and
                    re.fullmatch(r'p[1-8]', value.left.id) is not None and
                    isinstance(value.right, ast.Call)):
                return 1
            if (isinstance(value, ast.Call) and
                    isinstance(value.func, ast.Name) and
                    value.func.id == 'again'):
                return 0
            if (isinstance(value, ast.Call) and
                    isinstance(value.func, ast.Name) and
                    value.func.id == 'sleep'):
                return 0
        elif isinstance(statement, ast.Assign):
            if (statement.targets and
                    all(isinstance(target, ast.Name) and
                        target.id not in {
                            'p', 'i', function_name, 'p1', 'p2', 'p3',
                            'p4', 'p5', 'p6', 'p7', 'p8'}
                        for target in statement.targets)):
                return 0
        elif isinstance(statement, ast.If):
            if nesting >= 4:
                self.add(statement.lineno,
                         '@swim conditionals are limited to four nested levels.')
            if not self._swim_condition_test(statement.test):
                self.add(
                    statement.lineno,
                    '@swim conditions may use only bounded integer expressions based on i.')
            sends = 0
            for child in statement.body + statement.orelse:
                sends += self._swim_statement(
                    child, nesting + 1, function_name)
            return sends
        self.add(statement.lineno,
                 '@swim bodies allow local assignments, player sends, bounded if/else, again(), and sleep().')
        return 0

    def visit_FunctionDef(self, node):
        die_decorators = [
            decorator for decorator in node.decorator_list
            if (isinstance(decorator, ast.Name) and decorator.id == 'die') or
            (isinstance(decorator, ast.Call) and
             isinstance(decorator.func, ast.Name) and
             decorator.func.id == 'die')
        ]
        if die_decorators:
            if (len(die_decorators) != 1 or
                    len(node.decorator_list) != 1 or
                    not isinstance(die_decorators[0], ast.Name)):
                self.add(node.lineno,
                         '@die must be the function’s only bare decorator.')
            if node.col_offset != 0:
                self.add(node.lineno, '@die functions must be defined at the top level.')
            if self._current_swim is not None:
                self.add(node.lineno, '@die cannot be nested inside @swim.')
            # @die is a stop directive: Python does not execute this function body.
            return
        if not self._swim_decorator(node):
            self.generic_visit(node)
            return
        if self._current_swim is not None:
            self.add(node.lineno, 'Nested @swim functions are not supported.')
        if node.col_offset != 0:
            self.add(node.lineno, '@swim functions must be defined at the top level.')
        arguments = node.args
        valid_signature = (
            not arguments.posonlyargs and
            [argument.arg for argument in arguments.args] == ['p', 'i'] and
            len(arguments.defaults) == 2 and
            not arguments.vararg and not arguments.kwarg and
            not arguments.kwonlyargs and not arguments.kw_defaults)
        if not valid_signature:
            self.add(node.lineno,
                     '@swim functions must use def name(p=1, i=0).')
        else:
            period_default, iteration_default = arguments.defaults
            if not (
                    isinstance(period_default, ast.Constant) and
                    isinstance(period_default.value, (int, float)) and
                    not isinstance(period_default.value, bool) and
                    0.001 <= period_default.value <= 4096.0):
                self.add(period_default.lineno or node.lineno,
                         '@swim default p must be a literal from 0.001 to 4096 beats.')
            if not (
                    isinstance(iteration_default, ast.Constant) and
                    isinstance(iteration_default.value, int) and
                    not isinstance(iteration_default.value, bool) and
                    -1000000 <= iteration_default.value <= 1000000):
                self.add(iteration_default.lineno or node.lineno,
                         '@swim default i must be an integer from -1000000 to 1000000.')
        if not node.body:
            self.add(node.lineno, '@swim needs at least one player send.')
        swim_ifs = [item for item in ast.walk(node) if isinstance(item, ast.If)]
        if len(swim_ifs) > 32:
            self.add(node.lineno, '@swim supports at most 32 conditional statements.')
        swim_sleeps = [
            item for item in ast.walk(node)
            if (isinstance(item, ast.Call) and
                isinstance(item.func, ast.Name) and item.func.id == 'sleep')
        ]
        if len(swim_sleeps) > 32:
            self.add(node.lineno, '@swim supports at most 32 sleep() calls.')
        for call in swim_sleeps:
            if not self._swim_sleep_call_valid(call):
                self.add(
                    call.lineno,
                    '@swim sleep() requires a beat value or finite P/list/tuple of 1 to 256 literal beat values from 0 to 4096.')
        player_sends = 0
        for statement in node.body:
            player_sends += self._swim_statement(
                statement, function_name=node.name)
        if player_sends == 0:
            self.add(node.lineno, '@swim must contain at least one player send.')
        again_calls = [
            call for call in ast.walk(node)
            if isinstance(call, ast.Call) and
            isinstance(call.func, ast.Name) and call.func.id == 'again'
        ]
        if len(again_calls) > 1:
            self.add(node.lineno, '@swim may call again() at most once per cycle.')
        previous = self._current_swim
        self._current_swim = node.name
        for default in arguments.defaults:
            self.visit(default)
        for statement in node.body:
            self.visit(statement)
        self._current_swim = previous

    def visit_AsyncFunctionDef(self, node):
        if any(
                (isinstance(decorator, ast.Name) and decorator.id == 'die') or
                (isinstance(decorator, ast.Call) and
                 isinstance(decorator.func, ast.Name) and
                 decorator.func.id == 'die')
                for decorator in node.decorator_list):
            self.add(node.lineno, 'Async @die functions are not supported.')
        if self._swim_decorator(node):
            self.add(node.lineno, 'Async @swim functions are not supported.')
        self.generic_visit(node)

    def visit_For(self, node):
        if self._current_swim is not None:
            self.add(node.lineno, 'Loops are not supported inside bounded @swim functions.')
        self.generic_visit(node)

    def visit_While(self, node):
        if self._current_swim is not None:
            self.add(node.lineno, 'Loops are not supported inside bounded @swim functions.')
        self.generic_visit(node)

    def visit_If(self, node):
        if self._current_swim is None:
            self.generic_visit(node)
            return
        self._swim_condition_depth += 1
        self.visit(node.test)
        self._swim_condition_depth -= 1
        for statement in node.body + node.orelse:
            self.visit(statement)

    def visit_ListComp(self, node):
        if self._current_swim is not None:
            self.add(node.lineno,
                     'Comprehensions are not supported inside bounded @swim functions.')
        self.generic_visit(node)

    def visit_SetComp(self, node):
        if self._current_swim is not None:
            self.add(node.lineno,
                     'Comprehensions are not supported inside bounded @swim functions.')
        self.generic_visit(node)

    def visit_DictComp(self, node):
        if self._current_swim is not None:
            self.add(node.lineno,
                     'Comprehensions are not supported inside bounded @swim functions.')
        self.generic_visit(node)

    def visit_GeneratorExp(self, node):
        if self._current_swim is not None:
            self.add(node.lineno,
                     'Comprehensions are not supported inside bounded @swim functions.')
        self.generic_visit(node)

    def visit_Import(self, node):
        self.add(node.lineno, 'Python imports are disabled in the portable editor; use the built-in API.')

    def visit_ImportFrom(self, node):
        self.add(node.lineno, 'Python imports are disabled in the portable editor; use the built-in API.')

    def visit_Call(self, node):
        name = node.func.id if isinstance(node.func, ast.Name) else None
        if name == 'sleep' and self._current_swim is None:
            self.add(node.lineno,
                     'sleep() is supported only inside a bounded @swim function.')
        if name == 'sleep' and self._current_swim is not None:
            if not self._swim_sleep_call_valid(node):
                self.add(
                    node.lineno,
                    '@swim sleep() requires a beat value or finite P/list/tuple of 1 to 256 literal beat values from 0 to 4096.')
        if name == 'every':
            if (self._current_swim is None or
                    self._swim_condition_depth == 0):
                self.add(node.lineno,
                         'every() is supported only in a bounded @swim if condition.')
            if not self._swim_every_call_valid(node):
                self.add(
                    node.lineno,
                    '@swim every() requires a literal count from 1 to 32 and an offset within that count.')
        if name == 'again':
            if self._current_swim is None:
                self.add(node.lineno, 'again() is supported only inside an @swim function.')
            if (len(node.args) != 1 or
                    not isinstance(node.args[0], ast.Name) or
                    node.args[0].id != self._current_swim):
                self.add(node.lineno,
                         'again() must name the current @swim function.')
            seen_keywords = set()
            for keyword in node.keywords:
                if keyword.arg not in {'p', 'i'} or keyword.arg in seen_keywords:
                    self.add(keyword.lineno or node.lineno,
                             'again() supports only p and i once each.')
                if keyword.arg is not None:
                    seen_keywords.add(keyword.arg)
        if name == 'swim' and self._current_swim is not None:
            self.add(node.lineno, 'Nested @swim evaluation is not supported.')
        if (isinstance(node.func, ast.Attribute) and
                self._finite_pattern_expression(node.func.value) and
                node.func.attr not in _COMPAT_PATTERN_METHODS and
                not (node.func.attr == 'expand' and
                     self._is_pvar_expression(node.func.value))):
            self.add(node.lineno, "P pattern method '" + node.func.attr +
                     "()' is not in the embedded API; use a supported P method or built-in helper.")
        if name == 'Group':
            playerNames = [
                argument.id for argument in node.args
                if isinstance(argument, ast.Name)]
            validPlayers = (
                0 <= len(node.args) <= 8 and not node.keywords and
                len(playerNames) == len(node.args) and
                len(set(playerNames)) == len(playerNames) and
                all(re.fullmatch(r'p[1-8]', playerName)
                    for playerName in playerNames))
            if not validPlayers:
                self.add(node.lineno,
                         'Group accepts zero to eight distinct players named p1 through p8.')
        if name == 'Master' and (node.args or node.keywords):
            self.add(node.lineno, 'Master() takes no arguments in the embedded API.')
        if (isinstance(node.func, ast.Attribute) and
                self._is_group_expression(node.func.value)):
            method = node.func.attr
            if method not in _COMPAT_GROUP_METHODS and method not in _COMPAT_GROUP_CONTROLS:
                self.add(node.lineno, 'Group supports shared sound/effect and pitch/timing controls, add(), stop(), mute(), unmute(), solo(), only(), and bounded player scheduling.')
            elif method in _COMPAT_GROUP_CONTROLS:
                self.add(node.lineno, 'Group controls are assigned as attributes, e.g. group.amp = 0.5.')
            elif method in {'stop', 'mute', 'unmute', 'only'} and (
                    node.args or node.keywords):
                self.add(node.lineno, 'Group.' + method + '() takes no arguments.')
            elif method == 'solo' and (
                    len(node.args) > 1 or node.keywords or
                    (node.args and not isinstance(node.args[0], ast.Constant)) or
                    (node.args and not isinstance(node.args[0].value, bool))):
                self.add(node.lineno, 'Group.solo accepts only an optional literal True or False.')
            elif method == 'add' and (
                    len(node.args) != 1 or node.keywords or
                    not isinstance(node.args[0], ast.Name) or
                    not re.fullmatch(r'p[1-8]', node.args[0].id)):
                self.add(node.lineno, 'Group.add accepts one player name from p1 through p8.')
        if name == 'userSynth':
            if not node.args or not isinstance(node.args[0], ast.Constant) or not isinstance(node.args[0].value, str):
                self.add(node.lineno, 'userSynth requires the literal name of a loaded .scsyndef, for example userSynth(\"MyPluck\", notes).')
            elif node.args[0].value not in _USER_SYNTH_NAMES:
                self.add(node.lineno, 'userSynth name is not present in Portable/SynthDefs: ' + node.args[0].value)
            for keyword in node.keywords:
                if keyword.arg is None:
                    self.add(keyword.lineno or node.lineno, 'Dynamic keyword expansion cannot be checked; use explicit userSynth controls.')
                elif keyword.arg not in _USER_SYNTH_KEYWORDS:
                    self.add(keyword.lineno or node.lineno, "Unsupported userSynth control '" + keyword.arg + "'.")
        if (isinstance(node.func, ast.Attribute) and
                isinstance(node.func.value, ast.Name) and
                node.func.value.id == 'Clock' and node.func.attr == 'swing'):
            if len(node.args) > 1:
                self.add(node.lineno, 'Clock.swing accepts one optional amount.')
            for keyword in node.keywords:
                if keyword.arg is None:
                    self.add(keyword.lineno or node.lineno, 'Dynamic keyword expansion cannot be checked; use Clock.swing(amount).')
                elif keyword.arg != 'amount':
                    self.add(keyword.lineno or node.lineno, 'Clock.swing accepts only the amount keyword.')
        if (isinstance(node.func, ast.Attribute) and
                isinstance(node.func.value, ast.Name) and
                node.func.value.id == 'Clock' and node.func.attr == 'clear'):
            if node.args or node.keywords:
                self.add(node.lineno, 'Clock.clear accepts no arguments.')
        clock_clear_call = (
            isinstance(node.func, ast.Attribute) and
            isinstance(node.func.value, ast.Name) and
            node.func.value.id == 'Clock' and node.func.attr == 'clear')
        if (name and name not in _COMPAT_CALLS and name not in self.defined and
                not clock_clear_call):
            self.add(node.lineno, "Call '" + name + "()' is not in the embedded API (often an unsupported FoxDot synth or pattern helper).")
        if name == 'PRange':
            self._check_fixed_signature(node, name, ('start', 'stop', 'step'), 1)
        if name == 'ramp':
            self._check_fixed_signature(node, name, ('start', 'stop', 'step'), 2)
        if name == 'PSq':
            self._check_fixed_signature(node, name, ('a', 'b', 'c'), 0)
        if name == 'PStep':
            self._check_fixed_signature(node, name, ('n', 'value', 'default'), 2)
        if name == 'PEuclid':
            self._check_fixed_signature(node, name, ('n', 'k'), 2)
        if name == 'PEuclid2':
            self._check_fixed_signature(node, name, ('n', 'k', 'lo', 'hi'), 4)
        if name == 'P10':
            self._check_fixed_signature(node, name, ('n', 'seed'), 1)
        if name == 'PBern':
            self._check_fixed_signature(
                node, name, ('size', 'ratio', 'seed'), 0)
        if name == 'PSine':
            self._check_fixed_signature(node, name, ('n',), 0)
        if name == 'PTri':
            self._check_fixed_signature(
                node, name, ('start', 'stop', 'step'), 1)
        if name == 'PSum':
            self._check_fixed_signature(
                node, name, ('n', 'total', 'lim'), 2)
        if name == 'PIndex':
            self._check_fixed_signature(node, name, ('length',), 0)
        if name == 'PwRand':
            self._check_fixed_signature(
                node, name, ('values', 'weights', 'length', 'seed'), 2)
        if name == 'PAlt':
            if len(node.args) < 2:
                self.add(node.lineno, 'PAlt requires at least two finite patterns.')
            self._check_pattern_kinds(node.args, node.lineno, 'PAlt')
        if name in {'PStretch', 'PStutter', 'PShuf'}:
            if name == 'PStretch' and len(node.args) != 2:
                self.add(node.lineno, 'PStretch requires a finite pattern and a target length.')
            if name == 'PStutter' and not 1 <= len(node.args) <= 2:
                self.add(node.lineno, 'PStutter requires a finite pattern and optional repeat counts.')
            if name == 'PShuf' and len(node.args) != 1:
                self.add(node.lineno, 'PShuf requires exactly one finite pattern.')
            if node.args:
                self._check_pattern_kinds(node.args[:1], node.lineno, name)
        if name == 'PJoin':
            if len(node.args) != 1:
                self.add(node.lineno, 'PJoin requires one list or pattern of finite phrases.')
            else:
                self._check_pattern_kinds(node.args, node.lineno, 'PJoin')
        if name in {'PBeat', 'PDur'}:
            minimum = 1 if name == 'PBeat' else 2
            maximum = 3 if name == 'PBeat' else 4
            if not minimum <= len(node.args) + len(node.keywords) <= maximum:
                self.add(node.lineno, name + ' expects ' +
                         ('a pulse string' if name == 'PBeat' else 'pulse and step counts') +
                         ' with optional start and dur values.')
        if name == 'PDelay' and not 2 <= len(node.args) + len(node.keywords) <= 4:
            self.add(node.lineno, 'PDelay expects pulse and step counts with optional start and dur values.')
        if name == 'PStrum' and len(node.args) + len(node.keywords) > 1:
            self.add(node.lineno, 'PStrum accepts one optional subdivision count.')
        if name == 'PQuicken':
            allowed = {'dur', 'stepsize', 'steps'}
            if len(node.args) + len(node.keywords) > 3:
                self.add(node.lineno, 'PQuicken accepts dur, stepsize, and steps.')
            for keyword in node.keywords:
                if keyword.arg is None or keyword.arg not in allowed:
                    self.add(keyword.lineno or node.lineno, 'PQuicken supports only dur, stepsize, and steps keywords.')
        if name == 'PRhythm' and (len(node.args) != 1 or node.keywords):
            self.add(node.lineno, 'PRhythm expects one finite list or P pattern.')
        if name == 'PZip':
            allowed = {'pat1', 'pat2'}
            if not 2 <= len(node.args) + len(node.keywords) <= 8:
                self.add(node.lineno, 'PZip requires 2 to 8 finite numeric or sample-symbol patterns.')
            for keyword in node.keywords:
                if keyword.arg is None or keyword.arg not in allowed:
                    self.add(keyword.lineno or node.lineno, 'PZip accepts only pat1 and pat2 keywords; add further patterns positionally.')
            patternArguments = list(node.args[:8])
            patternArguments.extend(
                keyword.value for keyword in node.keywords
                if keyword.arg in {'pat1', 'pat2'})
            self._check_pattern_kinds(patternArguments, node.lineno, 'PZip')
        if name == 'PZip2':
            allowed = {'pat1', 'pat2', 'rule'}
            if not 2 <= len(node.args) + len(node.keywords) <= 3:
                self.add(node.lineno, 'PZip2 requires two finite patterns and an optional rule.')
            for keyword in node.keywords:
                if keyword.arg is None or keyword.arg not in allowed:
                    self.add(keyword.lineno or node.lineno, 'PZip2 accepts only pat1, pat2, and rule keywords.')
            patternArguments = list(node.args[:2])
            patternArguments.extend(
                keyword.value for keyword in node.keywords
                if keyword.arg in {'pat1', 'pat2'})
            self._check_pattern_kinds(patternArguments, node.lineno, 'PZip2')
        if (isinstance(node.func, ast.Attribute) and
                isinstance(node.func.value, ast.Name) and
                node.func.value.id in {'p1', 'p2', 'p3', 'p4', 'p5', 'p6', 'p7', 'p8'} and
                node.func.attr == 'follow'):
            if (len(node.args) != 1 or node.keywords or
                    not isinstance(node.args[0], ast.Name) or
                    not re.fullmatch(r'p[1-8]', node.args[0].id)):
                self.add(node.lineno, 'Player.follow requires one player name, for example p2.follow(p1).')
            elif node.args[0].id == node.func.value.id:
                self.add(node.lineno, 'A player cannot follow itself.')
        if (isinstance(node.func, ast.Attribute) and
                node.func.attr in {'every', 'often', 'sometimes', 'rarely'} and
                ((isinstance(node.func.value, ast.Name) and
                  node.func.value.id in {
                      'p1', 'p2', 'p3', 'p4', 'p5', 'p6', 'p7', 'p8'}) or
                 self._is_group_expression(node.func.value))):
            validCount = (2 <= len(node.args) <= 3 if node.func.attr == 'every'
                          else 1 <= len(node.args) <= 2)
            commandIndex = 1 if node.func.attr == 'every' else 0
            validCommand = (len(node.args) > commandIndex and
                            isinstance(node.args[commandIndex], ast.Constant) and
                            node.args[commandIndex].value in
                            {'reverse', 'rotate', 'shuffle', 'stutter'})
            keywordNodes = {
                keyword.arg: keyword.value for keyword in node.keywords
                if keyword.arg is not None
            }
            supportedKeywords = all(
                keyword.arg in {'cycle', 'ident'}
                for keyword in node.keywords)
            cycleNode = keywordNodes.get('cycle')
            cycleValue = (cycleNode.value if
                          isinstance(cycleNode, ast.Constant) else None)
            validCycle = (
                cycleNode is None or
                (isinstance(cycleValue, (int, float)) and
                 not isinstance(cycleValue, bool) and
                 0.05 <= cycleValue <= 4096.0))
            validInterval = True
            if node.func.attr == 'every':
                validInterval = (
                    node.args and isinstance(node.args[0], ast.Constant) and
                    isinstance(node.args[0].value, (int, float)) and
                    not isinstance(node.args[0].value, bool) and
                    (0.0 <= node.args[0].value < cycleValue
                     if cycleNode is not None and validCycle else
                     0.05 <= node.args[0].value <= 4096.0))
            identNode = keywordNodes.get('ident')
            identValue = (identNode.value if
                          isinstance(identNode, ast.Constant) else None)
            validIdent = (
                identNode is None or
                (isinstance(identValue, (str, int)) and
                 not isinstance(identValue, bool) and
                 0 < len(str(identValue)) <= 64 and
                 all(character.isalnum() or character in '_-'
                     for character in str(identValue))))
            command = (node.args[commandIndex].value if validCommand else None)
            hasAmount = len(node.args) == commandIndex + 2
            amount = node.args[-1].value if (
                hasAmount and isinstance(node.args[-1], ast.Constant)) else None
            validAmount = (not hasAmount or
                           (isinstance(amount, int) and
                            not isinstance(amount, bool) and
                            ((command == 'rotate' and -256 <= amount <= 256) or
                             (command == 'stutter' and 1 <= amount <= 16))))
            if not supportedKeywords:
                self.add(node.lineno, 'Embedded player scheduling accepts only constant cycle= and ident= keywords.')
            if not validCount or not validCommand or not validInterval or not validAmount or not validCycle or not validIdent:
                self.add(node.lineno, "Use bounded transforms such as p1.every(8, 'reverse'), p1.every(1, 'stutter', 3, cycle=8, ident='fill'), p1.often('shuffle'), or p1.rarely('stutter', 2).")
        if name in {'PRand', 'PxRand', 'PWhite'}:
            parameters = (('lo', 'hi') if name == 'PWhite'
                          else ('start', 'stop'))
            allowed = set(parameters) | {'length', 'seed'}
            if len(node.args) > 2:
                self.add(node.lineno, name + ' accepts at most two positional bounds/patterns.')
            positional = set(parameters[:len(node.args)])
            for keyword in node.keywords:
                if keyword.arg is None or keyword.arg not in allowed:
                    self.add(keyword.lineno or node.lineno,
                             name + ' accepts only ' +
                             ', '.join(parameters + ('length', 'seed')) + '.')
                elif keyword.arg in positional:
                    self.add(keyword.lineno or node.lineno,
                             name + ' received the same argument more than once.')
                elif keyword.arg in parameters:
                    positional.add(keyword.arg)
            if name in {'PRand', 'PxRand'} and not positional.intersection({'start'}):
                self.add(node.lineno,
                         name + ' requires a start value or source pattern.')
        if name == 'PWalk':
            parameters = ('max', 'step', 'start', 'length', 'seed')
            allowed = set(parameters)
            if len(node.args) > len(parameters):
                self.add(node.lineno, 'PWalk accepts max, step, start, length, and seed.')
            positional = set(parameters[:len(node.args)])
            for keyword in node.keywords:
                if keyword.arg is None or keyword.arg not in allowed:
                    self.add(keyword.lineno or node.lineno,
                             'PWalk accepts only max, step, start, length, and seed.')
                elif keyword.arg in positional:
                    self.add(keyword.lineno or node.lineno,
                             'PWalk received the same argument more than once.')
                else:
                    positional.add(keyword.arg)
        if name == 'PChain':
            parameters = ('mapping', 'length', 'seed')
            allowed = set(parameters)
            if len(node.args) > len(parameters):
                self.add(node.lineno, 'PChain accepts mapping, length, and seed.')
            positional = set(parameters[:len(node.args)])
            for keyword in node.keywords:
                if keyword.arg is None or keyword.arg not in allowed:
                    self.add(node.lineno, 'PChain accepts only mapping, length, and seed.')
                elif keyword.arg in positional:
                    self.add(keyword.lineno or node.lineno,
                             'PChain received the same argument more than once.')
                else:
                    positional.add(keyword.arg)
            if not positional.intersection({'mapping'}):
                self.add(node.lineno, 'PChain requires a transition mapping.')
        if name == 'Pvar':
            parameters = ('patterns', 'dur')
            allowed = set(parameters)
            if len(node.args) > len(parameters):
                self.add(node.lineno, 'Pvar accepts a pattern list and optional dur.')
            positional = set(parameters[:len(node.args)])
            for keyword in node.keywords:
                if keyword.arg is None or keyword.arg not in allowed:
                    self.add(node.lineno, 'Pvar accepts only patterns and dur.')
                elif keyword.arg in positional:
                    self.add(keyword.lineno or node.lineno,
                             'Pvar received the same argument more than once.')
                else:
                    positional.add(keyword.arg)
            if 'patterns' not in positional:
                self.add(node.lineno, 'Pvar requires a finite list of phrase patterns.')
            if node.args:
                phrases = (node.args[0].elts if isinstance(
                    node.args[0], (ast.List, ast.Tuple)) else [node.args[0]])
            else:
                phraseArgument = next(
                    (keyword.value for keyword in node.keywords
                     if keyword.arg == 'patterns'), None)
                phrases = (phraseArgument.elts if isinstance(
                    phraseArgument, (ast.List, ast.Tuple)) else
                    [phraseArgument] if phraseArgument is not None else [])
            self._check_pattern_kinds(phrases, node.lineno, 'Pvar')
        if name == 'PDelta':
            parameters = ('deltas', 'start', 'length')
            allowed = set(parameters)
            if len(node.args) > len(parameters):
                self.add(node.lineno, 'PDelta accepts deltas, start, and length.')
            positional = set(parameters[:len(node.args)])
            for keyword in node.keywords:
                if keyword.arg is None or keyword.arg not in allowed:
                    self.add(node.lineno, 'PDelta accepts only deltas, start, and length.')
                elif keyword.arg in positional:
                    self.add(keyword.lineno or node.lineno,
                             'PDelta received the same argument more than once.')
                else:
                    positional.add(keyword.arg)
            if not positional.intersection({'deltas'}):
                self.add(node.lineno, 'PDelta requires a finite delta pattern.')
        if name == 'PSquare':
            parameters = ('length',)
            allowed = set(parameters)
            if len(node.args) > len(parameters):
                self.add(node.lineno, 'PSquare accepts only a length argument.')
            positional = set(parameters[:len(node.args)])
            for keyword in node.keywords:
                if keyword.arg is None or keyword.arg not in allowed:
                    self.add(node.lineno, 'PSquare accepts only a length argument.')
                elif keyword.arg in positional:
                    self.add(keyword.lineno or node.lineno,
                             'PSquare received the same argument more than once.')
                else:
                    positional.add(keyword.arg)
        keyword_names = None
        if name in _COMPAT_WAVES:
            keyword_names = _COMPAT_WAVE_KEYWORDS
        elif name == 'sequence':
            keyword_names = _COMPAT_SEQUENCE_KEYWORDS
        elif name == 'play':
            keyword_names = _COMPAT_PLAY_KEYWORDS
            if node.args and isinstance(node.args[0], ast.Constant):
                keyword_names = _COMPAT_SAMPLE_PLAY_KEYWORDS if isinstance(node.args[0].value, str) else _COMPAT_NOTE_PLAY_KEYWORDS
        if keyword_names is not None:
            for keyword in node.keywords:
                if keyword.arg is None:
                    self.add(node.lineno, 'Dynamic keyword expansion cannot be checked; use explicit supported controls.')
                elif keyword.arg not in keyword_names:
                    self.add(keyword.lineno or node.lineno, "Control '" + keyword.arg + "' is not supported by " + name + '() in this build.')
        if name in _COMPAT_WAVES or name in {'play', 'sequence', 'userSynth'}:
            effect_name = next(
                (keyword.value.value for keyword in node.keywords
                 if keyword.arg == 'effect' and
                 isinstance(keyword.value, ast.Constant) and
                 isinstance(keyword.value.value, str)),
                None)
            for keyword in node.keywords:
                if keyword.arg != 'effect':
                    continue
                if not isinstance(keyword.value, ast.Constant) or not isinstance(keyword.value.value, str):
                    self.add(keyword.lineno or node.lineno,
                             'effect= requires a literal installed player-effect name.')
                elif keyword.value.value not in {
                        'AirwindowsTapeDelay2', 'AirwindowsEchojam', 'JPverb',
                        'Greyhole', 'Chorus', 'Flanger', 'Phaser', 'Tremolo',
                        'SCLOrkPhazerFX', 'SCLOrkDecimatorFX',
                        'SCLOrkCrossoverDistortionFX',
                        'LimutPingPong', 'LimutDuck', 'LimutDisperser',
                        'LimutFuzz', 'LimutShifter', 'LimutShimmer',
                        'LimutGatedVerb', 'LimutCompressor',
                        'LimutVocoder', 'PortedResonatorFX',
                        'PortedFverbFX', 'PortedAnalogTapeFX',
                        'PortedAnalogChewFX', 'PortedAnalogDegradeFX',
                        'PortedAnalogLossFX', 'PortedAnalogPhaserFX',
                        'PortedAnalogVintageDistortionFX',
                        'PortedLockhartWavefolderFX',
                        'PortedDCompressorFX', 'DexterGranularFX',
                        'DexterMultiTapDelayFX', 'DexterFeedbackDelayFX'}:
                    self.add(keyword.lineno or node.lineno,
                             'effect= supports the bundled Airwindows, reverb, '
                             'modulation, and LimutFX player-effect SynthDefs.')
                elif keyword.value.value == 'LimutVocoder':
                    self.add(
                        keyword.lineno or node.lineno,
                        'LimutVocoder requires a separate modulator bus; the '
                        'current player effect insert accepts only one player signal.')
                elif keyword.value.value not in _USER_SYNTH_NAMES:
                    self.add(keyword.lineno or node.lineno,
                             'effect= requires the matching player-effect SynthDef in Portable/SynthDefs.')
            eventEffect = next((kw for kw in node.keywords
                                if kw.arg == 'fx_event'), None)
            if eventEffect is not None:
                allowedEventEffects = {
                    'Chorus', 'Flanger', 'Phaser', 'Tremolo',
                    'JPverb', 'Greyhole', 'LimutPingPong',
                    'LimutShimmer', 'LimutGatedVerb',
                    'AirwindowsTapeDelay2', 'AirwindowsEchojam'}

                def eventEffectNames(specification):
                    if (isinstance(specification, ast.Constant) and
                            specification.value is None):
                        return []
                    if (isinstance(specification, ast.Constant) and
                            isinstance(specification.value, str)):
                        return [specification]
                    if isinstance(specification, (ast.Tuple, ast.List)):
                        if not 1 <= len(specification.elts) <= 2:
                            return None
                        if not all(
                                isinstance(item, ast.Constant) and
                                isinstance(item.value, str)
                                for item in specification.elts):
                            return None
                        return list(specification.elts)
                    return None

                eventValues = None
                value = eventEffect.value
                if isinstance(value, ast.Constant):
                    eventValues = [value]
                elif isinstance(value, (ast.List, ast.Tuple)):
                    eventValues = list(value.elts)
                elif (isinstance(value, ast.Subscript) and
                      isinstance(value.value, ast.Name) and
                      value.value.id == 'P'):
                    sliceValue = value.slice
                    if isinstance(sliceValue, ast.Tuple):
                        eventValues = list(sliceValue.elts)
                    elif isinstance(sliceValue, ast.List):
                        eventValues = list(sliceValue.elts)
                    else:
                        eventValues = [sliceValue]
                elif (isinstance(value, ast.Call) and
                      isinstance(value.func, ast.Name) and
                      value.func.id == 'PRand'):
                    hasStop = (len(value.args) > 1 or
                               any(kw.arg == 'stop'
                                   for kw in value.keywords))
                    source = value.args[0] if value.args else next(
                        (kw.value for kw in value.keywords
                         if kw.arg == 'start'), None)
                    lengthNode = next(
                        (kw.value for kw in value.keywords
                         if kw.arg == 'length'), None)
                    lengthValue = (lengthNode.value
                                   if isinstance(lengthNode, ast.Constant)
                                   else 256)
                    if (hasStop or isinstance(lengthValue, bool) or
                            not isinstance(lengthValue, int) or
                            not 1 <= lengthValue <= 256):
                        eventValues = None
                    elif isinstance(source, (ast.List, ast.Tuple)):
                        eventValues = list(source.elts)
                    elif (isinstance(source, ast.Subscript) and
                          isinstance(source.value, ast.Name) and
                          source.value.id == 'P'):
                        sliceValue = source.slice
                        eventValues = (list(sliceValue.elts)
                                       if isinstance(sliceValue, (ast.Tuple, ast.List))
                                       else [sliceValue])
                if eventValues is None or not 1 <= len(eventValues) <= 256:
                    self.add(eventEffect.lineno or node.lineno,
                             'fx_event= requires effect names or a finite P/list/seeded PRand with at most 256 effect names; each event chain is limited to two effects.')
                else:
                    for eventValue in eventValues:
                        names = eventEffectNames(eventValue)
                        if names == []:
                            continue
                        if names is None or any(
                                name.value not in allowedEventEffects
                                for name in names):
                            self.add(eventEffect.lineno or node.lineno,
                                     'fx_event= supports a single installed modulation/delay/reverb insert or an ordered pair such as ("Chorus", "Greyhole"); chains are limited to two effects.')
                            continue
                        for name in names:
                            if name.value not in _USER_SYNTH_NAMES:
                                self.add(name.lineno or eventEffect.lineno,
                                         'fx_event requires the matching player-effect SynthDef in Portable/SynthDefs.')
            if effect_name in _COMPAT_PLAYER_EFFECT_CONTROLS:
                supported_controls = _COMPAT_PLAYER_EFFECT_CONTROLS[effect_name]
                for keyword in node.keywords:
                    if (keyword.arg and keyword.arg.startswith('fx_') and
                            keyword.arg not in {'fx_event', 'fx_event_mix'} and
                            keyword.arg not in supported_controls):
                        self.add(
                            keyword.lineno or node.lineno,
                            keyword.arg + ' is not a control on ' +
                            effect_name + '; supported controls: ' +
                            ', '.join(sorted(supported_controls)) + '.')
            chain = next((kw for kw in node.keywords
                          if kw.arg == 'effects'), None)
            if chain is not None:
                if any(kw.arg == 'effect' or
                       (kw.arg and kw.arg.startswith('fx_'))
                       for kw in node.keywords):
                    self.add(node.lineno,
                             'Use effects=[(name, controls), ...] without effect= or standalone fx_* controls.')
                if not isinstance(chain.value, (ast.List, ast.Tuple)):
                    self.add(chain.lineno,
                             'effects= requires a literal list of (installed name, controls dictionary) pairs.')
                else:
                    if len(chain.value.elts) > 4:
                        self.add(chain.lineno,
                                 'A player effect chain is limited to four inserts.')
                    for entry in chain.value.elts:
                        if (not isinstance(entry, (ast.List, ast.Tuple)) or
                                len(entry.elts) != 2):
                            self.add(entry.lineno,
                                     'Each effect-chain entry must be (name, controls dictionary).')
                            continue
                        effectName, controls = entry.elts
                        if (not isinstance(effectName, ast.Constant) or
                                effectName.value not in {
                                    'AirwindowsTapeDelay2', 'AirwindowsEchojam',
                                    'JPverb', 'Greyhole', 'Chorus', 'Flanger',
                                    'Phaser', 'Tremolo', 'SCLOrkPhazerFX',
                                    'SCLOrkDecimatorFX',
                                    'SCLOrkCrossoverDistortionFX',
                                    'LimutPingPong',
                                    'LimutDuck', 'LimutDisperser',
                                    'LimutFuzz', 'LimutShifter',
                                     'LimutShimmer', 'LimutGatedVerb',
                                     'LimutCompressor', 'PortedResonatorFX',
                                     'PortedFverbFX', 'PortedAnalogTapeFX',
                                     'PortedAnalogChewFX',
                                     'PortedAnalogDegradeFX',
                                     'PortedAnalogLossFX',
                                     'PortedAnalogPhaserFX',
                                     'PortedAnalogVintageDistortionFX',
                                     'PortedLockhartWavefolderFX',
                                     'PortedDCompressorFX',
                                      'DexterGranularFX',
                                      'DexterMultiTapDelayFX',
                                      'DexterFeedbackDelayFX',
                                      'AVLiveSpringFX', 'AVLivePlateFX',
                                      'AVLiveMoogFilterFX',
                                      'AVLiveMS20FilterFX',
                                      'AVLiveLadderFilterFX'}):
                            self.add(entry.lineno, 'Unsupported effect-chain name.')
                        elif effectName.value not in _USER_SYNTH_NAMES:
                            self.add(entry.lineno,
                                     'effects= requires ' + effectName.value +
                                     ' in Portable/SynthDefs.')
                        if not isinstance(controls, ast.Dict):
                            self.add(entry.lineno,
                                     'Effect-chain controls must be a literal dictionary.')
                        else:
                            invalid_control = any(
                                not isinstance(key, ast.Constant) or
                                not isinstance(key.value, str) or
                                key.value not in _COMPAT_WAVE_KEYWORDS or
                                not key.value.startswith('fx_')
                                for key in controls.keys)
                            if invalid_control:
                                self.add(
                                    entry.lineno,
                                    'Effect-chain dictionaries accept supported fx_* control names only.')
                            elif (isinstance(effectName, ast.Constant) and
                                  isinstance(effectName.value, str) and
                                  effectName.value in
                                  _COMPAT_PLAYER_EFFECT_CONTROLS):
                                supported_controls = (
                                    _COMPAT_PLAYER_EFFECT_CONTROLS[
                                        effectName.value])
                                for key in controls.keys:
                                    if key.value not in supported_controls:
                                        self.add(
                                            key.lineno or entry.lineno,
                                            key.value + ' is not a control on ' +
                                            effectName.value +
                                            '; supported controls: ' +
                                            ', '.join(sorted(supported_controls)) +
                                            '.')
        if name in _COMPAT_WAVES and node.args and isinstance(node.args[0], ast.Constant) and isinstance(node.args[0].value, str):
            self.add(node.lineno, 'Use play(\"...\") for sample strings, not a pitched synth call.')
        if name == 'play' and node.args and isinstance(node.args[0], ast.Constant) and isinstance(node.args[0].value, str):
            try:
                _compat_validate_play_string(node.args[0].value)
            except ValueError as error:
                self.add(node.lineno, 'Unsupported FoxDot play string: ' + str(error))
        self.generic_visit(node)

    def visit_Attribute(self, node):
        if self._is_group_expression(node.value):
            if (node.attr not in _COMPAT_GROUP_CONTROLS and
                    node.attr not in _COMPAT_GROUP_METHODS):
                self.add(node.lineno, 'Unsupported Group attribute "' +
                         node.attr + '".')
        if isinstance(node.value, ast.Name) and node.value.id in {'DiskIn', 'VDiskIn', 'DiskOut'}:
            allowed = {'record', 'stop'} if node.value.id == 'DiskOut' else {'play', 'stop'}
            if node.attr not in allowed:
                self.add(node.lineno, node.value.id + ' supports only ' + ', '.join(sorted(allowed)) + ' in this VST extension; sclang .ar graph building is not embedded.')
        if isinstance(node.value, ast.Name) and node.value.id == 'Clock' and node.attr not in {'bpm', 'meter', 'swing', 'clear'}:
            self.add(node.lineno, "Clock." + node.attr + ' is not supported; use Clock.bpm, fixed 4/4 Clock.meter, Clock.swing(...), or Clock.clear().')
        if isinstance(node.value, ast.Name) and node.value.id == 'Seed' and node.attr != 'default':
            self.add(node.lineno, 'Seed only supports Seed.default in the embedded random-pattern API.')
        if (isinstance(node.value, ast.Name) and node.value.id == 'Clock' and
                node.attr in {'swing', 'clear'} and isinstance(node.ctx, ast.Store)):
            self.add(node.lineno, 'Clock.' + node.attr +
                     ' is a method; call it, not assign to it.')
        if isinstance(node.value, ast.Name) and node.value.id == 'Scale' and node.attr not in _COMPAT_SCALE_NAMES.union({'default'}):
            self.add(node.lineno, 'Scale.' + node.attr + ' is not available in the embedded scale set.')
        if isinstance(node.value, ast.Attribute) and isinstance(node.value.value, ast.Name) and node.value.value.id == 'Scale' and node.value.attr == 'default' and node.attr != 'set':
            self.add(node.lineno, 'Scale.default only supports .set(...) and direct assignment in this build.')
        if isinstance(node.value, ast.Name) and node.value.id == 'Root' and node.attr != 'default':
            self.add(node.lineno, 'Root only supports Root.default in this build.')
        if isinstance(node.value, ast.Attribute) and isinstance(node.value.value, ast.Name) and node.value.value.id == 'Root' and node.value.attr == 'default' and node.attr != 'set':
            self.add(node.lineno, 'Root.default only supports .set(root), with fixed notes or bounded var/linvar values.')
        if isinstance(node.value, ast.Name) and re.fullmatch(r'p[0-9]+', node.value.id):
            if not re.fullmatch(r'p[1-8]', node.value.id):
                self.add(node.lineno, 'Use one of the supported player names p1 through p8.')
            elif node.attr not in {'stop', 'mute', 'unmute', 'follow', 'degree', 'every', 'often', 'sometimes', 'rarely'}:
                self.add(node.lineno, "Player " + node.value.id + ' supports .stop(), .mute(), .unmute(), .follow(), degree references, and bounded .every()/.often()/.sometimes()/.rarely() transforms.')
        self.generic_visit(node)

    def visit_Assign(self, node):
        is_pattern_value = self._finite_pattern_expression(node.value)
        is_pvar_value = self._is_pvar_expression(node.value)
        for target in node.targets:
            if isinstance(target, ast.Name):
                if is_pattern_value:
                    self.pattern_names.add(target.id)
                else:
                    self.pattern_names.discard(target.id)
                if is_pvar_value:
                    self.pvar_names.add(target.id)
                else:
                    self.pvar_names.discard(target.id)
            if (isinstance(target, ast.Attribute) and
                    self._is_group_expression(target.value) and
                    target.attr not in _COMPAT_GROUP_CONTROLS):
                self.add(target.lineno, 'Group assignments support shared sound/effect and pitch/timing controls.')
            if (isinstance(target, ast.Attribute) and
                    isinstance(target.value, ast.Name) and
                    re.fullmatch(r'p[0-9]+', target.value.id)):
                if not re.fullmatch(r'p[1-8]', target.value.id):
                    self.add(target.lineno, 'Use one of the supported player names p1 through p8.')
                elif (target.attr != 'degree' or
                      not isinstance(node.value, ast.Attribute) or
                      not isinstance(node.value.value, ast.Name) or
                      not re.fullmatch(r'p[1-8]', node.value.value.id) or
                      node.value.attr != 'degree'):
                    self.add(target.lineno, 'Player degree assignment supports only p2.degree = p1.degree-style player references.')
                elif target.value.id == node.value.value.id:
                    self.add(target.lineno, 'A player degree cannot reference itself.')
        self.generic_visit(node)

    def visit_Subscript(self, node):
        if isinstance(node.value, ast.Name) and node.value.id == 'P':
            if isinstance(node.slice, ast.Slice):
                def integer_literal(bound):
                    if bound is None:
                        return True, None
                    if isinstance(bound, ast.Constant) and isinstance(bound.value, int):
                        return True, bound.value
                    if (isinstance(bound, ast.UnaryOp) and
                            isinstance(bound.op, (ast.USub, ast.UAdd)) and
                            isinstance(bound.operand, ast.Constant) and
                            isinstance(bound.operand.value, int)):
                        value = bound.operand.value
                        return True, -value if isinstance(bound.op, ast.USub) else value
                    return False, None
                bounds = (node.slice.lower, node.slice.upper, node.slice.step)
                parsed = [integer_literal(bound) for bound in bounds]
                if node.slice.upper is None:
                    self.add(node.lineno, 'P range slices require a finite stop value.')
                elif not all(value[0] for value in parsed):
                    self.add(node.lineno, 'P range slices require integer-literal bounds and step values.')
                else:
                    start = 0 if parsed[0][1] is None else parsed[0][1]
                    stop = parsed[1][1]
                    step = 1 if parsed[2][1] is None else parsed[2][1]
                    if step == 0:
                        self.add(node.lineno, 'P range slice step cannot be zero.')
                    elif len(range(start, stop, step)) > 256:
                        self.add(node.lineno, 'P range slices are limited to 256 generated items.')
            elif any(isinstance(item, ast.Constant) and isinstance(item.value, str) for item in ast.walk(node.slice)):
                items = node.slice.elts if isinstance(node.slice, ast.Tuple) else [node.slice]
                valid_sample_symbols = all(
                    isinstance(item, ast.Constant) and isinstance(item.value, str) and
                    len(item.value) == 1 and
                    (item.value == ' ' or item.value in _COMPAT_SAMPLE_SYMBOLS)
                    for item in items)
                event_effect_names = {
                    'Chorus', 'Flanger', 'Phaser', 'Tremolo',
                    'JPverb', 'Greyhole', 'LimutPingPong',
                    'LimutShimmer', 'LimutGatedVerb',
                    'AirwindowsTapeDelay2', 'AirwindowsEchojam'}

                def valid_event_effect_item(item):
                    if (isinstance(item, ast.Constant) and
                            item.value is None):
                        return True
                    if (isinstance(item, ast.Constant) and
                            isinstance(item.value, str)):
                        return item.value in event_effect_names
                    if isinstance(item, (ast.Tuple, ast.List)):
                        return (1 <= len(item.elts) <= 2 and all(
                            isinstance(name, ast.Constant) and
                            isinstance(name.value, str) and
                            name.value in event_effect_names
                            for name in item.elts))
                    return False

                valid_event_effects = all(
                    valid_event_effect_item(item) for item in items)
                if not valid_sample_symbols and not valid_event_effects:
                    self.add(node.lineno, 'P sample-symbol literals require one sample symbol or a single-space rest per item.')
        self.generic_visit(node)

    def visit_BinOp(self, node):
        has_sample_pattern = any(
            isinstance(item, ast.Subscript) and
            isinstance(item.value, ast.Name) and item.value.id == 'P' and
            any(isinstance(value, ast.Constant) and isinstance(value.value, str)
                for value in ast.walk(item.slice))
            for item in ast.walk(node))
        if has_sample_pattern and isinstance(
                node.op, (ast.Add, ast.Sub, ast.Mult, ast.Div, ast.FloorDiv,
                          ast.Mod, ast.Pow, ast.BitXor)):
            self.add(node.lineno, 'P arithmetic over sample-symbol patterns is not supported; use reverse(), rotate(), or | to concatenate.')
        if has_sample_pattern and isinstance(node.op, ast.BitAnd):
            self._check_pattern_kinds(
                [node.left, node.right], node.lineno, 'P &')
            if ((self._pattern_kind(node.left) == 'sample' or
                 self._pattern_kind(node.right) == 'sample') and
                    not (self._finite_pattern_expression(node.left) and
                         self._finite_pattern_expression(node.right))):
                self.add(node.lineno, 'Sample-symbol & requires two finite P sample-symbol patterns.')
        elif isinstance(node.op, (ast.BitOr, ast.BitAnd)) and any(
                isinstance(item, ast.Constant) and isinstance(item.value, str)
                for item in ast.walk(node)) and not has_sample_pattern:
            self.add(node.lineno, 'Pattern | and & do not accept sample strings; use P sample-symbol patterns for concatenation.')
        if isinstance(node.op, ast.RShift) and isinstance(node.left, ast.Name) and isinstance(node.right, ast.Call):
            player = node.left.id
            if not re.fullmatch(r'p[1-8]', player):
                self.add(node.lineno, 'Use one of the supported player names p1 through p8; aliases and extra players are not available yet.')
        self.generic_visit(node)

def _dexter_run_compatibility_check():
    try:
        with open(_compat_source_path, 'r', encoding='utf-8') as source_file:
            source_text = source_file.read()
        try:
            tree = ast.parse(source_text, filename='<FoxDot script>')
        except SyntaxError as exc:
            line = exc.lineno or 1
            column = exc.offset or 1
            diagnostics = [(line, 'Python syntax error at column ' + str(column) + ': ' + (exc.msg or 'invalid syntax'))]
            tree = None
        if tree is not None:
            visitor = _DexterFoxDotCompatibilityVisitor(tree)
            visitor.visit(tree)
            diagnostics = sorted(visitor.diagnostics)
        if not diagnostics:
            if source_text.strip():
                report_text = ('No unsupported constructs detected in the embedded API subset.\n'
                               'Static check only: the script was not executed; runtime values can still fail.')
            else:
                report_text = 'The editor is empty. Static check only: no code was executed.'
        else:
            shown = diagnostics[:20]
            lines = ['Compatibility check found ' + str(len(diagnostics)) + ' item(s); the script was not executed:']
            lines.extend('Line ' + str(line) + ': ' + message for line, message in shown)
            if len(diagnostics) > len(shown):
                lines.append('...and ' + str(len(diagnostics) - len(shown)) + ' more item(s).')
            lines.append('Supported synth calls: ' + ', '.join(sorted(_COMPAT_WAVES)) + '. Loaded external SynthDefs: ' + ', '.join(_USER_SYNTH_NAMES) + '. WAV play strings support symbols, rests, [], (), {}, adjacent <> layers, and per-hit sample selectors like |x1|.')
            report_text = '\n'.join(lines)
    except BaseException as exc:
        report_text = 'Compatibility check could not complete: ' + str(exc)
    with open(_compat_report_path, 'w', encoding='utf-8') as report_file:
        report_file.write(report_text)

_dexter_run_compatibility_check()
)PY";
    std::ostringstream script;
    script << "_compat_source_path = " << pythonLiteral(sourcePath) << "\n"
           << "_compat_report_path = " << pythonLiteral(reportPath) << "\n"
           << "_USER_SYNTH_NAMES = " << pythonStringTuple(userSynthNames) << "\n"
           << "exec(compile(" << pythonLiteral(compatibilityChecker)
           << ", '<Dexter compatibility checker>', 'exec'), globals(), globals())\n";
    return script.str();
}

std::string makeEvaluationScript(const std::string& sourcePath,
                                const std::string& resultPath,
                                const std::string& namespaceName,
                                const std::vector<std::string>& userSynthNames) {
    static constexpr char api[] = R"PY(
_dexter_synth_controls = {}
_dexter_sample_events = {}
_dexter_sample_base_events = {}
_dexter_sample_controls = {}
_dexter_player_effect_indices = {}
_dexter_effect_control_values = {}
_dexter_effect_control_variables = {}
_dexter_player_effect_chains = {}
_dexter_note_effect_control_variables = {}
_dexter_bitcrusher_controls = {}
_dexter_shuffle_counter = 0
_dexter_random_counter = 0
_dexter_default_seed = None
_dexter_swing_seconds = 0.0
_dexter_swim_context = None
_dexter_swim_players_by_name = {}

def _dexter_unregister_swim_player(player_index):
    for swim_name in tuple(_dexter_swim_players_by_name):
        players = _dexter_swim_players_by_name[swim_name]
        players.discard(player_index)
        if not players:
            _dexter_swim_players_by_name.pop(swim_name, None)
_NEW_SYNTHS = ('viola', 'nylon', 'arpy', 'dab', 'sawbass', 'dbass',
               'prophet', 'pads', 'pasha', 'ambi', 'sinepad', 'keys',
               'klank', 'feel', 'glass', 'soft', 'quin', 'space',
               'scratch', 'creep', 'snick', 'swell', 'razz', 'sitar',
               'star', 'karp')
_DEXTER_BUILTIN_SYNTHS = (
    'sine', 'triangle', 'saw', 'square', 'bass', 'varsaw', 'dirt', 'jbass',
    'noise', 'dub', 'growl', 'soprano', 'crunch', 'lazer', 'rave', 'bell',
    'gong', 'marimba', 'pluck', 'twang', 'donk', 'squish', 'charm', 'spark',
    'blip', 'scatter', 'orient', 'zap', 'fuzz', 'bug', 'ripple', 'viola',
    'nylon', 'arpy', 'dab', 'sawbass', 'dbass', 'prophet', 'pads', 'pasha',
    'ambi', 'sinepad', 'keys', 'klank', 'feel', 'glass', 'soft', 'quin',
    'space', 'scratch', 'creep', 'snick', 'swell', 'razz', 'sitar', 'star',
    'karp', 'sample')
def tempo(bpm):
    global _dexter_bpm, _dexter_bpm_control
    if isinstance(bpm, _DexterRiser):
        raise TypeError('Clock.bpm does not accept a one-shot riser; use var/linvar')
    control = bpm if isinstance(bpm, _DexterTimeVar) else None
    values = control.values if control is not None else [float(bpm)]
    if any(value != value or value in (float('inf'), float('-inf')) or
           value < 0.001 for value in values):
        raise ValueError('tempo must be finite and at least 0.001 BPM')
    if any(abs(_dexter_swing_seconds * value / 60.0) >= 0.49 for value in values):
        raise ValueError('Clock.swing would shift notes by 0.49 beats or more at this tempo')
    _dexter_bpm = float(values[0])
    _dexter_bpm_control = control

class _FoxDotClock:
    def __getattr__(self, name):
        if name == 'bpm':
            return _dexter_bpm_control if _dexter_bpm_control is not None else _dexter_bpm
        if name == 'meter':
            return (4, 4)
        raise ValueError('Clock.' + str(name) + ' is not supported in the embedded clock')
    def swing(self, amount=0.1):
        global _dexter_swing_seconds
        amount = float(amount)
        if amount != amount or amount in (float('inf'), float('-inf')):
            raise ValueError('Clock.swing amount must be finite')
        nudge = amount * (_dexter_bpm / 120.0)
        tempos = (_dexter_bpm_control.values if _dexter_bpm_control is not None
                  else [_dexter_bpm])
        if any(abs(nudge * bpm / 60.0) >= 0.49 for bpm in tempos):
            raise ValueError('Clock.swing would shift notes by 0.49 beats or more at this tempo')
        _dexter_swing_seconds = nudge
        for _player in _dexter_updates:
            _update = _dexter_updates[_player]
            _dexter_updates[_player] = (
                _update[:-6] + (_dexter_swing_seconds,) + _update[-5:]
                if len(_update) >= 6 else _update)
    def clear(self):
        for _player in (p1, p2, p3, p4, p5, p6, p7, p8):
            _player.stop()
    def __setattr__(self, name, value):
        if name == 'bpm':
            tempo(value)
            return
        if name == 'meter' and tuple(value) == (4, 4):
            return
        raise AttributeError('Clock.' + str(name) + ' is not supported in the embedded clock')

Clock = _FoxDotClock()

class _FoxDotSeed:
    def __getattr__(self, name):
        if name == 'default':
            return _dexter_default_seed
        raise AttributeError('Seed.' + str(name) + ' is not supported')
    def __setattr__(self, name, value):
        global _dexter_default_seed
        if name != 'default':
            raise AttributeError('Seed.' + str(name) + ' is not supported')
        if value is not None:
            if isinstance(value, bool) or not isinstance(value, int):
                raise TypeError('Seed.default must be a whole number or None')
            if not 0 <= value <= 0xffffffff:
                raise ValueError('Seed.default must be from 0 to 4294967295 or None')
            value = int(value)
        _dexter_default_seed = value

Seed = _FoxDotSeed()

_SCALES = {
    'chromatic': tuple(range(12)),
    'major': (0, 2, 4, 5, 7, 9, 11),
    'minor': (0, 2, 3, 5, 7, 8, 10),
    'natural_minor': (0, 2, 3, 5, 7, 8, 10),
    'aeolian': (0, 2, 3, 5, 7, 8, 10),
    'dorian': (0, 2, 3, 5, 7, 9, 10),
    'dorian2': (0, 1, 3, 5, 6, 8, 9, 11),
    'mixolydian': (0, 2, 4, 5, 7, 9, 10),
    'major_pentatonic': (0, 2, 4, 7, 9),
    'minor_pentatonic': (0, 3, 5, 7, 10),
    'melodic_minor': (0, 2, 3, 5, 7, 9, 11),
    'melodic_major': (0, 2, 4, 5, 7, 8, 11),
    'harmonic_minor': (0, 2, 3, 5, 7, 8, 11),
    'harmonic_major': (0, 2, 4, 5, 7, 8, 11),
    'diminished': (0, 1, 3, 4, 6, 7, 9, 10),
    'egyptian': (0, 2, 5, 7, 10),
    'yu': (0, 3, 5, 7, 10),
    'zhi': (0, 2, 5, 7, 9),
    'phrygian': (0, 1, 3, 5, 7, 8, 10),
    'prometheus': (0, 2, 4, 6, 11),
    'indian': (0, 4, 5, 7, 10),
    'locrian': (0, 1, 3, 5, 6, 8, 10),
    'locrian_major': (0, 2, 4, 5, 6, 8, 10),
    'lydian': (0, 2, 4, 6, 7, 9, 11),
    'lydian_minor': (0, 2, 4, 6, 7, 8, 10),
    'custom': (0, 2, 3, 5, 6, 9, 10),
    'hungarian_minor': (0, 2, 3, 6, 7, 8, 11),
    'romanian_minor': (0, 2, 3, 6, 7, 9, 10),
    'chinese': (0, 4, 6, 7, 11),
    'whole_tone': (0, 2, 4, 6, 8, 10),
    'half_whole': (0, 1, 3, 4, 6, 7, 9, 10),
    'whole_half': (0, 2, 3, 5, 6, 8, 9, 11),
    'bebop_maj': (0, 2, 4, 5, 7, 8, 9, 11),
    'bebop_dorian': (0, 2, 3, 4, 5, 9, 10),
    'bebop_dom': (0, 2, 4, 5, 7, 9, 10, 11),
    'bebop_mel_min': (0, 2, 3, 5, 7, 8, 9, 11),
    'blues': (0, 3, 5, 6, 7, 10),
    'min_maj': (0, 2, 3, 5, 7, 9, 11),
    'susb9': (0, 1, 3, 5, 7, 9, 10),
    'lydian_aug': (0, 2, 4, 6, 8, 9, 11),
    'lydian_dom': (0, 2, 4, 6, 7, 9, 10),
    'mel_min5th': (0, 2, 4, 5, 7, 8, 10),
    'half_dim': (0, 2, 3, 5, 6, 8, 10),
    'altered': (0, 1, 3, 4, 6, 8, 10),
}

_SCALE_ATTRIBUTES = {
    'majorPentatonic': 'major_pentatonic',
    'minorPentatonic': 'minor_pentatonic',
    'melodicMinor': 'melodic_minor',
    'melodicMajor': 'melodic_major',
    'harmonicMinor': 'harmonic_minor',
    'harmonicMajor': 'harmonic_major',
    'locrianMajor': 'locrian_major',
    'lydianMinor': 'lydian_minor',
    'hungarianMinor': 'hungarian_minor',
    'romanianMinor': 'romanian_minor',
    'wholeTone': 'whole_tone',
    'halfWhole': 'half_whole',
    'wholeHalf': 'whole_half',
    'bebopMaj': 'bebop_maj',
    'bebopDorian': 'bebop_dorian',
    'bebopDom': 'bebop_dom',
    'bebopMelMin': 'bebop_mel_min',
    'minMaj': 'min_maj',
    'lydianAug': 'lydian_aug',
    'lydianDom': 'lydian_dom',
    'melMin5th': 'mel_min5th',
    'halfDim': 'half_dim',
}

def _normalize_scale_name(name):
    name = str(name).strip().lower().replace(' ', '_').replace('-', '_')
    compact = name.replace('_', '')
    for attribute, canonical in _SCALE_ATTRIBUTES.items():
        if attribute.lower() == compact:
            return canonical
    return name

def _scale_intervals(name):
    if isinstance(name, (list, tuple)):
        values = []
        for value in name:
            if isinstance(value, bool):
                raise ValueError('custom scale intervals must be whole semitones from 0 to 11')
            try:
                interval = int(value)
            except (TypeError, ValueError, OverflowError):
                raise ValueError('custom scale intervals must be whole semitones from 0 to 11')
            if interval != value or interval < 0 or interval > 11:
                raise ValueError('custom scale intervals must be whole semitones from 0 to 11')
            values.append(interval)
        if not values or len(values) > 12 or values[0] != 0 or values != sorted(set(values)):
            raise ValueError('custom scales must start at 0 and contain 1..12 ascending unique intervals')
        return tuple(values)
    name = _normalize_scale_name(name)
    if name not in _SCALES:
        raise ValueError('unknown scale; use a supported Scale name or custom ascending semitone intervals')
    return _SCALES[name]

_ROOT_NOTES = {
    'c': 0, 'b#': 0, 'c#': 1, 'db': 1, 'd': 2, 'd#': 3, 'eb': 3,
    'e': 4, 'fb': 4, 'e#': 5, 'f': 5, 'f#': 6, 'gb': 6, 'g': 7,
    'g#': 8, 'ab': 8, 'a': 9, 'a#': 10, 'bb': 10, 'b': 11, 'cb': 11
}

def _root_midi(value):
    if isinstance(value, str):
        name = value.strip().lower().replace('â¯', '#').replace('â­', 'b')
        if name not in _ROOT_NOTES:
            raise ValueError('root must be a pitch class from 0 to 11 or a note name such as C# or Eb')
        return 60 + _ROOT_NOTES[name]
    try:
        root = int(value)
    except (TypeError, ValueError, OverflowError):
        raise ValueError('root must be a pitch class from 0 to 11 or a MIDI note from 0 to 127')
    if root != value or not 0 <= root <= 127:
        raise ValueError('root must be a pitch class from 0 to 11 or a MIDI note from 0 to 127')
    return 60 + root if root <= 11 else root

def scale(name='major', root=60):
    global _dexter_scale, _dexter_root, _dexter_root_control
    root = int(root)
    if not 0 <= root <= 127:
        raise ValueError('scale root must be a MIDI note from 0 to 127')
    _dexter_scale = _scale_intervals(name)
    _dexter_root = root
    _dexter_root_control = None

class _FoxDotScaleDefault:
    def set(self, name, root=None):
        global _dexter_scale, _dexter_root, _dexter_root_control
        if root is None:
            _dexter_scale = _scale_intervals(name)
        else:
            _dexter_scale = _scale_intervals(name)
            _dexter_root = _root_midi(root)
            _dexter_root_control = None

class _FoxDotScaleNamespace:
    def __init__(self):
        self.default = _FoxDotScaleDefault()
        for name in _SCALES:
            self.__dict__[name] = name
        for attribute, canonical in _SCALE_ATTRIBUTES.items():
            self.__dict__[attribute] = canonical
    def __setattr__(self, name, value):
        if name == 'default' and name in self.__dict__:
            self.__dict__['default'].set(value)
        else:
            self.__dict__[name] = value

Scale = _FoxDotScaleNamespace()

class _FoxDotRootDefault:
    def set(self, value):
        global _dexter_root, _dexter_root_control
        if value is None:
            raise ValueError('Root.default.set requires a pitch class, MIDI note, or bounded var/linvar')
        _dexter_root, _dexter_root_control = _normalize_root_control(value)

class _FoxDotRootNamespace:
    def __init__(self):
        self.default = _FoxDotRootDefault()

Root = _FoxDotRootNamespace()

def _safe_pattern_mapper(mapper):
    safe_builtins = _dexter_pure_map_builtins
    if any(mapper is function for function in safe_builtins.values()):
        return True
    if not isinstance(mapper, _dexter_function_type):
        return False
    code = mapper.__code__
    if (code.co_argcount != 1 or code.co_kwonlyargcount or code.co_freevars or
            code.co_flags & (0x04 | 0x08 | 0x20 | 0x80) or
            len(code.co_code) > 256):
        return False
    allowed_globals = {'abs', 'bool', 'float', 'int', 'len', 'max', 'min',
                       'round', 'str'}
    allowed_opcodes = {
        'BINARY_OP', 'CALL', 'COMPARE_OP', 'CONTAINS_OP', 'COPY',
        'IS_OP', 'JUMP_FORWARD', 'JUMP_IF_FALSE_OR_POP',
        'JUMP_IF_TRUE_OR_POP', 'LOAD_CONST', 'LOAD_FAST', 'LOAD_GLOBAL',
        'NOP', 'POP_JUMP_FORWARD_IF_FALSE', 'POP_JUMP_FORWARD_IF_TRUE',
        'POP_TOP', 'PRECALL', 'PUSH_NULL', 'RESUME', 'RETURN_VALUE',
        'SWAP', 'TO_BOOL', 'UNARY_NEGATIVE', 'UNARY_NOT', 'UNARY_POSITIVE'
    }
    try:
        instructions = list(_dexter_dis.get_instructions(mapper))
    except Exception:
        return False
    if len(instructions) > 64:
        return False
    for instruction in instructions:
        if instruction.opname not in allowed_opcodes:
            return False
        if (instruction.opname == 'LOAD_GLOBAL' and
                instruction.argval not in allowed_globals):
            return False
        if instruction.opname == 'LOAD_GLOBAL':
            function_globals = mapper.__globals__
            if instruction.argval in function_globals:
                resolved = function_globals[instruction.argval]
            else:
                builtin_scope = function_globals.get('__builtins__')
                if isinstance(builtin_scope, dict):
                    resolved = builtin_scope.get(instruction.argval)
                elif builtin_scope is _dexter_builtin_module:
                    resolved = builtin_scope.__dict__.get(instruction.argval)
                else:
                    return False
            if resolved is not safe_builtins[instruction.argval]:
                return False
        if (instruction.opname == 'BINARY_OP' and
                instruction.argrepr not in ('+', '-', '*', '/', '//', '%')):
            return False
    return True

class _FoxDotMapMissing:
    pass

_FOXDOT_MAP_MISSING = _FoxDotMapMissing()

class _FoxDotFinitePattern(list):
    def _gcd(self, a, b):
        while b:
            a, b = b, a % b
        return a

    def _laced_length(self, left, right):
        return len(left) * len(right) // self._gcd(len(left), len(right))

    def _apply(self, left, right, operation):
        if left is None or right is None:
            return None
        left_group = isinstance(left, (list, tuple))
        right_group = isinstance(right, (list, tuple))
        if left_group and right_group:
            if len(left) != len(right):
                raise ValueError('chord groups must have matching sizes for P arithmetic')
            result = [self._apply(a, b, operation) for a, b in zip(left, right)]
            return tuple(result) if isinstance(left, tuple) else result
        if left_group:
            result = [self._apply(item, right, operation) for item in left]
            return tuple(result) if isinstance(left, tuple) else result
        if right_group:
            result = [self._apply(left, item, operation) for item in right]
            return tuple(result) if isinstance(right, tuple) else result
        if not isinstance(left, (int, float)) or not isinstance(right, (int, float)):
            raise TypeError('P arithmetic supports numeric values, rests, and numeric chords')
        try:
            value = operation(left, right)
        except ZeroDivisionError:
            value = 0
        if not isinstance(value, (int, float)):
            raise TypeError('P arithmetic must produce real numeric values')
        if value != value or value in (float('inf'), float('-inf')):
            raise ValueError('P arithmetic must produce finite values')
        return value

    def _comparison_apply(self, left, right, operation, method_name,
                          budget, depth=0):
        if depth > 16:
            raise ValueError(method_name + ' nesting is limited to 16 levels')
        left_group = isinstance(left, (list, tuple))
        right_group = isinstance(right, (list, tuple))
        if left_group or right_group:
            if left_group and right_group:
                if len(left) != len(right):
                    raise ValueError(
                        method_name + ' chord groups must have matching sizes')
                source = left
                pairs = zip(left, right)
            elif left_group:
                source = left
                pairs = ((item, right) for item in left)
            else:
                source = right
                pairs = ((left, item) for item in right)
            values = [
                self._comparison_apply(a, b, operation, method_name,
                                      budget, depth + 1)
                for a, b in pairs
            ]
            if isinstance(source, _FoxDotFinitePattern):
                return _FoxDotComparisonPattern(values)
            if isinstance(source, _FoxDotChord):
                return _FoxDotChord(*values)
            return tuple(values) if isinstance(source, tuple) else values

        budget[0] += 1
        if budget[0] > 256:
            raise ValueError(method_name + ' output is limited to 256 values')
        if left is None or right is None:
            if method_name in ('eq', 'ne'):
                return int(operation(left, right))
            return None
        left_number = _finite_note_number(left)
        right_number = _finite_note_number(right)
        left_text = isinstance(left, str) and len(left) <= 256
        right_text = isinstance(right, str) and len(right) <= 256
        if left_number and right_number:
            return int(operation(left, right))
        if left_text and right_text:
            return int(operation(left, right))
        if method_name in ('eq', 'ne') and (
                (left_number and right_text) or
                (left_text and right_number)):
            return int(operation(left, right))
        raise TypeError(
            method_name + ' compares finite numeric notes or bounded text')

    def _binary(self, other, operation, reflected=False):
        if not len(self):
            return _FoxDotFinitePattern()
        if isinstance(other, (list, tuple)):
            if not other:
                return _FoxDotFinitePattern()
            length = self._laced_length(self, other)
            if length > 256:
                raise ValueError('P arithmetic is limited to 256 expanded items')
            values = []
            for index in range(length):
                left, right = self[index % len(self)], other[index % len(other)]
                values.append(self._apply(right, left, operation) if reflected else
                              self._apply(left, right, operation))
            return _FoxDotFinitePattern(values)
        if not isinstance(other, (int, float)):
            raise TypeError('P arithmetic supports a number or another finite pattern')
        values = [self._apply(other, item, operation) if reflected else
                  self._apply(item, other, operation) for item in self]
        return _FoxDotFinitePattern(values)

    def __add__(self, other):
        return self._binary(other, lambda a, b: a + b)

    def add(self, other):
        """FoxDot method form of pattern addition."""
        return self + other

    def __radd__(self, other):
        return self._binary(other, lambda a, b: a + b, True)

    def __abs__(self):
        budget = [0]

        def absolute(item, depth):
            if depth > 16:
                raise ValueError('P.abs is limited to 16 nested levels')
            if item is None:
                return None
            if isinstance(item, _FoxDotFinitePattern):
                if len(item) > 256:
                    raise ValueError('P.abs nested patterns are limited to 256 items')
                return _FoxDotFinitePattern([
                    absolute(value, depth + 1) for value in item])
            if isinstance(item, _FoxDotChord):
                return _FoxDotChord(*[
                    absolute(value, depth + 1) for value in item])
            if isinstance(item, tuple):
                if len(item) > 256:
                    raise ValueError('P.abs groups are limited to 256 items')
                return tuple(absolute(value, depth + 1) for value in item)
            if isinstance(item, list):
                if len(item) > 256:
                    raise ValueError('P.abs groups are limited to 256 items')
                return [absolute(value, depth + 1) for value in item]
            if not _finite_note_number(item):
                raise TypeError('P.abs requires finite numeric notes or rests')
            budget[0] += 1
            if budget[0] > 256:
                raise ValueError('P.abs output is limited to 256 notes')
            return item if item >= 0 else -item

        return _FoxDotFinitePattern([
            absolute(item, 0) for item in self])

    def abs(self):
        return self.__abs__()

    def __sub__(self, other):
        return self._binary(other, lambda a, b: a - b)

    def __rsub__(self, other):
        return self._binary(other, lambda a, b: a - b, True)

    def __mul__(self, other):
        return self._binary(other, lambda a, b: a * b)

    def __rmul__(self, other):
        return self._binary(other, lambda a, b: a * b, True)

    def __truediv__(self, other):
        return self._binary(other, lambda a, b: a / b)

    def __rtruediv__(self, other):
        return self._binary(other, lambda a, b: a / b, True)

    def __floordiv__(self, other):
        return self._binary(other, lambda a, b: a // b)

    def __rfloordiv__(self, other):
        return self._binary(other, lambda a, b: a // b, True)

    def __mod__(self, other):
        return self._binary(other, lambda a, b: a % b)

    def __rmod__(self, other):
        return self._binary(other, lambda a, b: a % b, True)

    def _power(self, base, exponent):
        if abs(base) > 256 or abs(exponent) > 16:
            raise ValueError('P exponents are limited to bases within 256 and exponents within 16')
        return base ** exponent

    def __pow__(self, other):
        return self._binary(other, self._power)

    def __rpow__(self, other):
        return self._binary(other, self._power, True)

    def __eq__(self, other):
        return self._compare_pattern(
            other, lambda left, right: left == right, 'eq')

    def __ne__(self, other):
        return self._compare_pattern(
            other, lambda left, right: left != right, 'ne')

    def __lt__(self, other):
        return self._compare_pattern(
            other, lambda left, right: left < right, 'lt')

    def __le__(self, other):
        return self._compare_pattern(
            other, lambda left, right: left <= right, 'le')

    def __gt__(self, other):
        return self._compare_pattern(
            other, lambda left, right: left > right, 'gt')

    def __ge__(self, other):
        return self._compare_pattern(
            other, lambda left, right: left >= right, 'ge')

    def __invert__(self):
        return self.mirror()

    def __xor__(self, other):
        return self.__pow__(other)

    def __rxor__(self, other):
        return self.__rpow__(other)

    def __getitem__(self, key):
        value = list.__getitem__(self, key)
        return _FoxDotFinitePattern(value) if isinstance(key, slice) else value

    def reverse(self):
        return _FoxDotFinitePattern(list(reversed(self)))

    def rotate(self, amount=1):
        values = list(self)
        if not values:
            return _FoxDotFinitePattern()
        amount = int(amount) % len(values)
        return _FoxDotFinitePattern(values[amount:] + values[:amount])

    def i_rotate(self, amount=1):
        """Rotate this Pattern in place using FoxDot's slice-based semantics."""
        if isinstance(amount, bool) or not isinstance(amount, int):
            raise TypeError('i_rotate amount must be a whole number')
        self._validate_mutation_values(self)
        values = list(self)
        list.__setitem__(
            self, slice(None), values[amount:] + values[:amount])
        return self

    def i_reverse(self):
        """Reverse this bounded Pattern in place and return it."""
        self._validate_mutation_values(self)
        list.reverse(self)
        return self

    def i_sort(self):
        """Sort comparable Pattern items in place without partial mutation."""
        self._validate_mutation_values(self)
        try:
            values = sorted(self)
        except TypeError:
            raise TypeError('i_sort requires mutually comparable Pattern items')
        list.__setitem__(self, slice(None), values)
        return self

    def i_shuf(self):
        """Shuffle this Pattern in place using the bounded seeded shuffle."""
        shuffled = PShuf(self)
        list.__setitem__(self, slice(None), list(shuffled))
        return self

    def mirror(self):
        def mirror_item(item, depth):
            if depth > 16:
                raise ValueError('mirror is limited to 16 nested pattern levels')
            if isinstance(item, _FoxDotFinitePattern):
                return _FoxDotFinitePattern([
                    mirror_item(child, depth + 1) for child in reversed(item)])
            if isinstance(item, tuple):
                return tuple(mirror_item(child, depth + 1)
                             for child in reversed(item))
            if isinstance(item, list):
                return [mirror_item(child, depth + 1)
                        for child in reversed(item)]
            return item
        return _FoxDotFinitePattern([
            mirror_item(item, 0) for item in reversed(self)])

    def accum(self, n=None):
        counts = ([len(self)] if n is None else
                  list(n) if isinstance(n, (list, tuple, _FoxDotFinitePattern))
                  else [n])
        if not counts:
            raise ValueError('accum count pattern cannot be empty')
        if len(counts) > 256:
            raise ValueError('accum count patterns are limited to 256 items')
        result = []
        for count in counts:
            if isinstance(count, bool) or not isinstance(count, int):
                raise TypeError('accum lengths must be whole numbers from 0 to 256')
            if not 0 <= count <= 256:
                raise ValueError('accum lengths must be whole numbers from 0 to 256')
            values = [0]
            if count > 1 and not self:
                raise ValueError('accum needs a non-empty source pattern')
            total = 0
            for index in range(count - 1):
                item = self[index % len(self)]
                if not _finite_note_number(item):
                    raise TypeError('accum supports finite numeric note patterns only')
                total += item
                if not _finite_note_number(total):
                    raise ValueError('accum results must remain finite numbers')
                values.append(total)
            if len(result) + len(values) > 256:
                raise ValueError('accum output is limited to 256 items')
            result.extend(values)
        return _FoxDotFinitePattern(result)

    def swap(self, n=2):
        sizes = (list(n) if isinstance(n, (list, tuple, _FoxDotFinitePattern))
                 else [n])
        if not sizes:
            raise ValueError('swap block-size pattern cannot be empty')
        if len(sizes) > 256:
            raise ValueError('swap block-size patterns are limited to 256 items')
        result = []
        for size in sizes:
            if isinstance(size, bool) or not isinstance(size, int):
                raise TypeError('swap block sizes must be whole numbers from 1 to 256')
            if not 1 <= size <= 256:
                raise ValueError('swap block sizes must be whole numbers from 1 to 256')
            swapped = []
            for start in range(0, len(self), size):
                swapped.extend(reversed(self[start:start + size]))
            if len(result) + len(swapped) > 256:
                raise ValueError('swap output is limited to 256 items')
            result.extend(swapped)
        return _FoxDotFinitePattern(result)

    def repeat(self, count=2):
        count = int(count)
        if count < 1 or len(self) * count > 256:
            raise ValueError('repeat is limited to 256 expanded items and requires a positive count')
        return _FoxDotFinitePattern(list(self) * count)

    def _repeat_finite_pattern(self, count, method_name):
        if isinstance(count, bool) or not isinstance(count, int):
            raise TypeError(method_name + ' count must be a whole number')
        if count < 0 or count > 256:
            raise ValueError(method_name + ' count must be from 0 to 256')
        if len(self) * count > 256:
            raise ValueError(method_name + ' output is limited to 256 items')
        return _FoxDotFinitePattern(list(self) * count)

    def duplicate(self, count):
        """Repeat top-level items without flattening nested groups."""
        return self._repeat_finite_pattern(count, 'duplicate')

    def iter(self, count):
        """Cycle the finite pattern count times, preserving nested items."""
        return self._repeat_finite_pattern(count, 'iter')

    def stretch(self, size):
        sizes = (list(size) if isinstance(size, (list, tuple, _FoxDotFinitePattern))
                 else [size])
        if not sizes:
            raise ValueError('stretch target-size pattern cannot be empty')
        if len(sizes) > 256:
            raise ValueError('stretch target-size patterns are limited to 256 items')
        result = []
        for target_size in sizes:
            if isinstance(target_size, bool) or not isinstance(target_size, int):
                raise TypeError('stretch sizes must be whole numbers from 0 to 256')
            if not 0 <= target_size <= 256:
                raise ValueError('stretch sizes must be whole numbers from 0 to 256')
            if len(result) + target_size > 256:
                raise ValueError('stretch output is limited to 256 items')
            result.extend(PStretch(self, target_size))
        return _FoxDotFinitePattern(result)

    def loop(self, count):
        counts = (list(count) if isinstance(count, (list, tuple, _FoxDotFinitePattern))
                  else [count])
        if not counts:
            raise ValueError('loop count pattern cannot be empty')
        if len(counts) > 256:
            raise ValueError('loop count patterns are limited to 256 items')
        result = []
        for repetitions in counts:
            if isinstance(repetitions, bool) or not isinstance(repetitions, int):
                raise TypeError('loop counts must be whole numbers from 0 to 256')
            if not 0 <= repetitions <= 256:
                raise ValueError('loop counts must be whole numbers from 0 to 256')
            expanded = len(self) * repetitions
            if len(result) + expanded > 256:
                raise ValueError('loop output is limited to 256 items')
            for _ in range(repetitions):
                result.extend(self)
        return _FoxDotFinitePattern(result)

    def shuffle(self, count=1):
        if isinstance(count, bool) or not isinstance(count, int):
            raise TypeError('shuffle count must be a whole number from 0 to 256')
        if not 0 <= count <= 256:
            raise ValueError('shuffle count must be a whole number from 0 to 256')
        if len(self) * count > 256:
            raise ValueError('shuffle output is limited to 256 items')
        result = []
        for _ in range(count):
            result.extend(PShuf(self))
        return _FoxDotFinitePattern(result)

    def sample(self, count, seed=None):
        if isinstance(count, bool) or not isinstance(count, int):
            raise TypeError('sample count must be a whole number')
        if not 0 <= count <= len(self):
            raise ValueError('sample count must be between 0 and source length')
        if count > 256:
            raise ValueError('sample output is limited to 256 items')
        state = _random_pattern_seed(seed, 'sample')
        if count == 0:
            return _FoxDotFinitePattern()
        shuffled, _ = _seeded_pattern_shuffle(self, state)
        return _FoxDotFinitePattern(shuffled[:count])

    def deep_shuffle(self, count=1, seed=None):
        if isinstance(count, bool) or not isinstance(count, int):
            raise TypeError('deep_shuffle count must be a whole number from 0 to 256')
        if not 0 <= count <= 256:
            raise ValueError('deep_shuffle count must be a whole number from 0 to 256')
        if len(self) * count > 256:
            raise ValueError('deep_shuffle output is limited to 256 items')
        state = _random_pattern_seed(seed, 'deep_shuffle')
        if count == 0 or not self:
            return _FoxDotFinitePattern()
        result = []
        for _ in range(count):
            shuffled, state = _seeded_pattern_shuffle(self, state)
            result.extend(shuffled)
        return _FoxDotFinitePattern(result)

    def _shuffle_counts(self, count, name):
        counts = (list(count) if isinstance(
            count, (list, tuple, _FoxDotFinitePattern)) else [count])
        if not counts or len(counts) > 256:
            raise ValueError(name + ' requires 1 to 256 count values')
        for value in counts:
            if isinstance(value, bool) or not isinstance(value, int):
                raise TypeError(name + ' counts must be whole numbers from 0 to 256')
            if not 0 <= value <= 256:
                raise ValueError(name + ' counts must be whole numbers from 0 to 256')
        return counts

    def true_shuffle(self, count=1):
        counts = self._shuffle_counts(count, 'true_shuffle')

        expanded = []

        def expand(item, depth):
            if depth > 16:
                raise ValueError(
                    'true_shuffle is limited to 16 nested pattern levels')
            if isinstance(item, _FoxDotFinitePattern):
                for child in item:
                    expand(child, depth + 1)
            else:
                expanded.append(item)
                if len(expanded) > 256:
                    raise ValueError(
                        'true_shuffle input is limited to 256 expanded items')

        expand(self, 0)
        total = sum(counts)
        if len(expanded) * total > 256:
            raise ValueError('true_shuffle output is limited to 256 items')
        result = []
        source = _FoxDotFinitePattern(expanded)
        for repetitions in counts:
            for _ in range(repetitions):
                result.extend(PShuf(source))
        return _FoxDotFinitePattern(result)

    def shufflets(self, count=1):
        counts = self._shuffle_counts(count, 'shufflets')
        if len(self) > 8:
            raise ValueError('shufflets chord groups are limited to 8 notes')
        total = sum(counts)
        if total > 256:
            raise ValueError('shufflets output is limited to 256 groups')
        if total and not self:
            raise ValueError('shufflets requires a non-empty source pattern')
        if any(not _finite_note_number(value) for value in self):
            raise TypeError('shufflets supports numeric note patterns only')
        return _FoxDotFinitePattern([
            _FoxDotChord(*PShuf(self))
            for repetitions in counts for _ in range(repetitions)])

    def invert(self):
        return _invert_pitch_pattern(self)

    def arp(self, arp_pattern):
        sequences, kind = _compatible_pattern_sequences(
            (self, arp_pattern), 'arp', 2)
        if kind != 'numeric':
            raise TypeError('arp supports numeric note patterns and chords only')
        intervals = _FoxDotFinitePattern(sequences[1])
        return self.stutter(len(intervals)) + intervals

    def splice(self, seq, *seqs):
        sequences, _ = _compatible_pattern_sequences(
            (self, seq) + seqs, 'splice', 2)
        size = 1
        for sequence in sequences:
            size = size * len(sequence) // self._gcd(size, len(sequence))
            if size > 256 // len(sequences):
                raise ValueError('splice output is limited to 256 items')
        result = []
        for index in range(size):
            for sequence in sequences:
                result.append(sequence[index % len(sequence)])
        return _FoxDotFinitePattern(result)

    def sort(self):
        return _FoxDotFinitePattern(sorted(self))

    def _selector_values(self, selector, method):
        if isinstance(selector, _FoxDotFinitePattern):
            values = list(selector)
        elif isinstance(selector, (list, tuple)):
            if len(selector) > 256:
                raise ValueError(method + ' selector is limited to 256 items')
            values = list(selector)
        elif selector is None or isinstance(selector, (bool, int, float, str)):
            values = [selector]
        else:
            raise TypeError(
                method + ' requires a finite selector pattern or scalar value')
        if not values:
            raise ValueError(method + ' selector cannot be empty')
        if len(values) > 256:
            raise ValueError(method + ' selector is limited to 256 items')
        if any(isinstance(value, _DexterTimeVar) for value in values):
            raise TypeError(
                method + ' requires a static finite selector; var/linvar masks are not supported')
        return values

    def compress(self, selector):
        """Keep truthy items under a cycling selector, bounded by this pattern."""
        mask = self._selector_values(selector, 'compress')
        if len(self) > 256:
            raise ValueError('compress input is limited to 256 items')
        return _FoxDotFinitePattern([
            item for index, item in enumerate(self)
            if bool(mask[index % len(mask)])
        ])

    def select(self, selector):
        """Cycle a selector over the LCM span, with a hard 256-item cap."""
        mask = self._selector_values(selector, 'select')
        if len(self) > 256:
            raise ValueError('select input is limited to 256 items')
        if not len(self):
            return _FoxDotFinitePattern()
        if all(value == 1 for value in mask):
            return _FoxDotFinitePattern(self)
        length = self._laced_length(self, mask)
        if length > 256:
            raise ValueError('select expansion is limited to 256 items')
        return _FoxDotFinitePattern([
            self[index % len(self)] for index in range(length)
            if bool(mask[index % len(mask)])
        ])

    def unduplicate(self):
        result = []
        for item in self:
            if not result or item != result[-1]:
                result.append(item)
        return _FoxDotFinitePattern(result)

    def undup(self):
        """FoxDot-compatible alias for removing adjacent repeated items."""
        return self.unduplicate()

    def replace(self, old, new):
        def replace_item(item, depth):
            if depth > 16:
                raise ValueError('replace is limited to 16 nested pattern levels')
            if isinstance(item, _FoxDotFinitePattern):
                return _FoxDotFinitePattern([
                    replace_item(child, depth + 1) for child in item])
            if isinstance(item, _FoxDotChord):
                return _FoxDotChord(*[
                    replace_item(child, depth + 1) for child in item])
            if isinstance(item, tuple):
                return tuple(replace_item(child, depth + 1) for child in item)
            if isinstance(item, list):
                return [replace_item(child, depth + 1) for child in item]
            return new if item == old else item

        return _FoxDotFinitePattern([
            replace_item(item, 0) for item in self])

    def trim(self, size):
        if isinstance(size, bool) or not isinstance(size, int):
            raise TypeError('trim size must be a whole number')
        return _FoxDotFinitePattern(self[:size])

    def ltrim(self, size):
        if isinstance(size, bool) or not isinstance(size, int):
            raise TypeError('ltrim size must be a whole number')
        return _FoxDotFinitePattern(self[-size:])

    def normalise(self):
        if not len(self):
            raise ValueError('normalise requires a non-empty numeric pattern')
        if any(not _finite_note_number(value) for value in self):
            raise TypeError('normalise supports finite numeric patterns only')
        low = min(self)
        high = max(self)
        span = high - low
        if span == 0:
            return _FoxDotFinitePattern([0.0 for _ in self])
        result = []
        for value in self:
            normalized = (value - low) / span
            if not _finite_note_number(normalized):
                raise ValueError('normalise results must remain finite')
            result.append(normalized)
        return _FoxDotFinitePattern(result)

    def norm(self):
        """FoxDot-compatible alias for numeric pattern normalization."""
        return self.normalise()

    def choose(self):
        if not len(self):
            raise ValueError('choose requires a non-empty finite pattern')
        return PRand(self, length=1)[0]

    def zip(self, other, dtype=None):
        if dtype is not None:
            raise TypeError('zip accepts only the built-in chord-group output')
        if isinstance(other, str):
            other = _FoxDotFinitePattern(list(other))
        elif not isinstance(other, (list, tuple, _FoxDotFinitePattern)):
            other = _FoxDotFinitePattern([other])
        return self._zip_with(other)

    def _zipx_note_count(self, item, depth=0):
        if depth > 16:
            raise ValueError('P.zipx nesting is limited to 16 levels')
        if item is None:
            return 0
        if isinstance(item, (list, tuple, _FoxDotFinitePattern)):
            if len(item) > 256:
                raise ValueError('P.zipx nested patterns are limited to 256 items')
            count = 0
            for value in item:
                count += self._zipx_note_count(value, depth + 1)
                if count > 8:
                    return count
            return count
        if _finite_note_number(item):
            return 1
        raise TypeError('P.zipx requires finite numeric notes, rests, or chords')

    def zipx(self, other):
        """FoxDot-style LCM zip that preserves each nested pair."""
        left = list(self)
        if isinstance(other, str):
            right = list(other)
        elif isinstance(other, (list, tuple, _FoxDotFinitePattern)):
            right = list(other)
        else:
            right = [other]
        if not left or not right:
            return _FoxDotFinitePattern()
        left_sample = self._sample_sequence(left)
        right_sample = self._sample_sequence(right)
        if left_sample is not None or right_sample is not None:
            if left_sample is None or right_sample is None:
                raise TypeError(
                    'P.zipx cannot mix numeric note patterns with sample-symbol patterns')
            left, right = left_sample, right_sample
            length = self._laced_length(left, right)
            if length > 256:
                raise ValueError('P.zipx output is limited to 256 items')
            result = []
            for index in range(length):
                left_item = left[index % len(left)]
                right_item = right[index % len(right)]
                pair = (left_item, right_item)
                symbols = _sample_symbols_for_item(pair)
                if symbols is None:
                    raise TypeError('P.zipx could not form a sample-symbol pair')
                if len(symbols) > 8:
                    raise ValueError(
                        'P.zipx sample pairs can contain at most 8 symbols')
                result.append(pair)
            return _FoxDotFinitePattern(result)
        left = self._composition_items(left)
        right = self._composition_items(right)
        if not left or not right:
            return _FoxDotFinitePattern()
        length = self._laced_length(left, right)
        if length > 256:
            raise ValueError('P.zipx output is limited to 256 items')
        result = []
        for index in range(length):
            left_item = left[index % len(left)]
            right_item = right[index % len(right)]
            note_count = (self._zipx_note_count(left_item) +
                          self._zipx_note_count(right_item))
            if note_count > 8:
                raise ValueError('P.zipx chord pairs can contain at most 8 notes')
            result.append((left_item, right_item))
        return _FoxDotFinitePattern(result)

    def deepzip(self, other):
        return _deep_zip_pattern(self, other, reverse=False)

    def deeprzip(self, other):
        return _deep_zip_pattern(self, other, reverse=True)

    def map(self, mapping=_FOXDOT_MAP_MISSING, *, func=_FOXDOT_MAP_MISSING):
        if mapping is _FOXDOT_MAP_MISSING:
            mapping = func
        elif func is not _FOXDOT_MAP_MISSING:
            raise TypeError('map accepts one callable or dictionary argument')
        if mapping is _FOXDOT_MAP_MISSING:
            raise TypeError('map requires a callable or dictionary')
        if isinstance(mapping, dict):
            if len(mapping) > 256:
                raise ValueError('map dictionaries are limited to 256 entries')
            return self._map_dictionary(mapping, preserve_unmapped=False)
        if not _safe_pattern_mapper(mapping):
            raise TypeError(
                'map requires a dictionary or a pure one-argument mapper')
        if len(self) > 256:
            raise ValueError('map input is limited to 256 top-level items')
        input_budget = [0]
        output_budget = [0]

        def validate_value(value, depth):
            if depth > 16:
                raise ValueError('map is limited to 16 nested pattern levels')
            if isinstance(value, _FoxDotFinitePattern):
                if len(value) > 256:
                    raise ValueError('map values are limited to 256 items')
                return _FoxDotFinitePattern([
                    validate_value(child, depth + 1) for child in value])
            if isinstance(value, _FoxDotChord):
                values = [validate_value(child, depth + 1) for child in value]
                if all(_finite_note_number(child) for child in values):
                    return _FoxDotChord(*values)
                return tuple(values)
            if isinstance(value, tuple):
                if len(value) > 256:
                    raise ValueError('map values are limited to 256 items')
                return tuple(validate_value(child, depth + 1)
                             for child in value)
            if isinstance(value, list):
                if len(value) > 256:
                    raise ValueError('map values are limited to 256 items')
                return [validate_value(child, depth + 1) for child in value]
            output_budget[0] += 1
            if output_budget[0] > 256:
                raise ValueError('map output is limited to 256 values')
            if (value is None or isinstance(value, str) or
                    _finite_note_number(value)):
                return value
            raise TypeError(
                'map results must be finite numbers, rests, symbols, or groups')

        def map_item(item, depth):
            if depth > 16:
                raise ValueError('map is limited to 16 nested pattern levels')
            if isinstance(item, _FoxDotFinitePattern):
                return _FoxDotFinitePattern([
                    map_item(value, depth + 1) for value in item])
            if isinstance(item, _FoxDotChord):
                values = [map_item(value, depth + 1) for value in item]
                if all(_finite_note_number(value) for value in values):
                    return _FoxDotChord(*values)
                return tuple(values)
            if isinstance(item, tuple):
                return tuple(map_item(value, depth + 1) for value in item)
            if isinstance(item, list):
                return [map_item(value, depth + 1) for value in item]
            input_budget[0] += 1
            if input_budget[0] > 256:
                raise ValueError('map input is limited to 256 values')
            return validate_value(mapping(item), depth)

        return _FoxDotFinitePattern([map_item(item, 0) for item in self])

    def transform(self, func):
        """Recursively apply a pure mapper under structural input/output caps."""
        if not _safe_pattern_mapper(func):
            raise TypeError(
                'transform requires a pure one-argument mapper')
        if len(self) > 256:
            raise ValueError('transform input is limited to 256 top-level items')
        input_budget = [0]
        output_budget = [0]

        def visit(value, depth, output=False):
            if depth > 16:
                raise ValueError(
                    'transform is limited to 16 nested pattern levels')
            budget = output_budget if output else input_budget
            budget[0] += 1
            if budget[0] > 256:
                kind = 'output' if output else 'input'
                raise ValueError(
                    'transform ' + kind + ' structure is limited to 256 nodes')

            if isinstance(value, _FoxDotFinitePattern):
                if len(value) > 256:
                    raise ValueError(
                        'transform nested patterns are limited to 256 items')
                return _FoxDotFinitePattern([
                    visit(child, depth + 1, output) for child in value])
            if isinstance(value, _FoxDotChord):
                if len(value) > 8:
                    raise ValueError(
                        'transform chord groups are limited to 8 notes')
                values = [visit(child, depth + 1, output) for child in value]
                return (_FoxDotChord(*values)
                        if all(_finite_note_number(child) for child in values)
                        else tuple(values))
            if isinstance(value, tuple):
                if len(value) > 256:
                    raise ValueError(
                        'transform groups are limited to 256 items')
                return tuple(visit(child, depth + 1, output) for child in value)
            if isinstance(value, list):
                if len(value) > 256:
                    raise ValueError(
                        'transform groups are limited to 256 items')
                return [visit(child, depth + 1, output) for child in value]

            if output:
                if value is None or (
                        isinstance(value, str) and len(value) <= 256):
                    return value
                if _finite_note_number(value):
                    return value
                raise TypeError(
                    'transform results must be finite numbers, text, rests, or groups')

            if value is not None and not (
                    isinstance(value, str) and len(value) <= 256) and not \
                    _finite_note_number(value):
                raise TypeError(
                    'transform supports finite numbers, text, rests, and groups')
            return visit(func(value), depth, output=True)

        return _FoxDotFinitePattern([
            visit(value, 0) for value in self])

    def convert_data(self, dtype=float, *args, **kwargs):
        """Recursively convert leaves using an approved one-argument mapper."""
        if args or kwargs:
            raise TypeError(
                'convert_data accepts only a pure one-argument converter')
        if not _safe_pattern_mapper(dtype):
            raise TypeError(
                'convert_data requires a pure one-argument converter')
        return self.transform(dtype)

    def get_methods(self):
        """Return names of methods supported by the embedded Pattern API."""
        return [
            'abs', 'accum', 'add', 'all', 'alt', 'append', 'arp', 'asGroup',
            'choose', 'compress', 'concat', 'convert_data', 'copy',
            'count', 'deep_shuffle', 'deepzip', 'deeprzip', 'duplicate', 'eq',
            'every', 'extend', 'float', 'flatten', 'get_behaviour', 'get_data',
            'get_methods', 'getitem', 'getslice', 'group', 'help', 'insert',
            'int', 'invert', 'i_reverse', 'i_rotate', 'i_shuf', 'i_sort',
            'items', 'iter', 'layer', 'limit', 'loop', 'ltrim', 'make', 'map',
            'index', 'mirror', 'new', 'ne', 'norm', 'normalise', 'palindrome',
            'pivot', 'pop', 'remove', 'replace', 'reverse', 'rotate', 'sample', 'select',
            'repeat', 'set', 'setitem', 'shuffle', 'shufflets', 'sort', 'splice',
            'startswith', 'stutter', 'str', 'string', 'submap', 'transform',
            'stretch', 'swap', 'trim', 'true_copy', 'true_shuffle', 'undup', 'unduplicate',
            'zip', 'zipx'
        ]

    def help(self):
        """Return embedded Pattern help text (no console side effect)."""
        return (
            'Embedded FoxDot Pattern helpers. Patterns and groups are limited '
            'to 256 nodes, nesting to 16 levels, and chords to 8 notes. '
            'get_methods() lists the supported Pattern API; get_data() returns '
            'the live list-backed data view; new(data) creates a bounded Pattern; '
            'make() flattens one nested Pattern in place. help() returns this '
            'text and get_behaviour() returns None.')

    def get_data(self):
        """Return the live list-backed data, unwrapping a single Pattern."""
        if len(self) > 256:
            raise ValueError('get_data input is limited to 256 items')
        if len(self) == 1 and isinstance(list.__getitem__(self, 0),
                                         _FoxDotFinitePattern):
            return list.__getitem__(self, 0)
        return self

    def get_behaviour(self):
        """Return the default behaviour marker used by upstream Patterns."""
        return None

    def new(self, data):
        """Create a finite Pattern of this class from sequence or scalar data."""
        if isinstance(data, _FoxDotFinitePattern):
            values = list(data)
        elif isinstance(data, range):
            try:
                if len(data) > 256:
                    raise ValueError('new input is limited to 256 items')
            except OverflowError:
                raise ValueError('new range is too large')
            values = list(data)
        elif isinstance(data, (list, tuple)):
            values = list(data)
        else:
            # Text is one value here; do not split sample strings into notes.
            values = [data]
        if len(values) > 256:
            raise ValueError('new input is limited to 256 items')
        return self.true_copy(values)

    def make(self):
        """Normalize the single-nested-Pattern case in place, boundedly."""
        self.true_copy()
        if len(self) == 1 and isinstance(list.__getitem__(self, 0),
                                         _FoxDotFinitePattern):
            nested = list.__getitem__(self, 0)
            if len(nested) > 256:
                raise ValueError('make output is limited to 256 items')
            list.__setitem__(self, slice(None), list(nested))
        self.true_copy()
        return self

    def _map_dictionary(self, mapping, preserve_unmapped):
        if len(mapping) > 256:
            raise ValueError('map dictionaries are limited to 256 entries')
        budget = [0]

        def validate_value(value, depth):
            if depth > 16:
                raise ValueError('map is limited to 16 nested pattern levels')
            if isinstance(value, _FoxDotFinitePattern):
                if len(value) > 256:
                    raise ValueError('map values are limited to 256 items')
                return _FoxDotFinitePattern([
                    validate_value(child, depth + 1) for child in value])
            if isinstance(value, _FoxDotChord):
                values = [validate_value(child, depth + 1) for child in value]
                if all(_finite_note_number(child) for child in values):
                    return _FoxDotChord(*values)
                return tuple(values)
            if isinstance(value, tuple):
                if len(value) > 256:
                    raise ValueError('map values are limited to 256 items')
                return tuple(validate_value(child, depth + 1)
                             for child in value)
            if isinstance(value, list):
                if len(value) > 256:
                    raise ValueError('map values are limited to 256 items')
                return [validate_value(child, depth + 1) for child in value]
            budget[0] += 1
            if budget[0] > 256:
                raise ValueError('map output is limited to 256 values')
            if (value is None or isinstance(value, str) or
                    _finite_note_number(value)):
                return value
            raise TypeError(
                'map values must be finite numbers, rests, symbols, or groups')

        def map_item(item, depth):
            if depth > 16:
                raise ValueError('map is limited to 16 nested pattern levels')
            if isinstance(item, _FoxDotFinitePattern):
                return _FoxDotFinitePattern([
                    map_item(value, depth + 1) for value in item])
            if isinstance(item, _FoxDotChord):
                values = [map_item(value, depth + 1) for value in item]
                if all(_finite_note_number(value) for value in values):
                    return _FoxDotChord(*values)
                return tuple(values)
            if isinstance(item, tuple):
                return tuple(map_item(value, depth + 1) for value in item)
            if isinstance(item, list):
                return [map_item(value, depth + 1) for value in item]
            default = item if preserve_unmapped else 0
            return validate_value(mapping.get(item, default), depth)

        if len(self) > 256:
            raise ValueError('map input is limited to 256 top-level items')
        return _FoxDotFinitePattern([map_item(item, 0) for item in self])

    def submap(self, mapping):
        """Recursively replace mapped values, leaving unknowns unchanged."""
        if not isinstance(mapping, dict):
            raise TypeError('submap requires a dictionary')
        return self._map_dictionary(mapping, preserve_unmapped=True)

    def concat(self, other):
        """Return a bounded copy with another finite sequence appended."""
        if len(self) > 256:
            raise ValueError('concat input is limited to 256 items')
        if isinstance(other, _FoxDotFinitePattern):
            if len(other) > 256:
                raise ValueError('concat input is limited to 256 items')
            appended = list(other)
        elif isinstance(other, range):
            try:
                range_length = len(other)
            except OverflowError:
                raise ValueError('concat range is too large')
            if range_length > 256:
                raise ValueError('concat input is limited to 256 items')
            appended = list(other)
        elif isinstance(other, list):
            if len(other) > 256:
                raise ValueError('concat input is limited to 256 items')
            appended = list(other)
        elif isinstance(other, str):
            if len(other) > 256:
                raise ValueError('concat input is limited to 256 items')
            appended = list(other)
        else:
            appended = [other]
        if len(self) + len(appended) > 256:
            raise ValueError('concat output is limited to 256 items')
        combined = list(self) + appended
        if not combined:
            return _FoxDotFinitePattern()
        left_sample = self._sample_sequence(self) if len(self) else None
        right_sample = self._sample_sequence(appended) if appended else None
        if left_sample is not None or right_sample is not None:
            if ((len(self) and left_sample is None) or
                    (appended and right_sample is None)):
                raise TypeError(
                    'concat cannot mix numeric note patterns with sample-symbol patterns')
        else:
            for item in combined:
                if self._zipx_note_count(item) > 8:
                    raise ValueError('concat chord groups are limited to 8 notes')
        return _FoxDotFinitePattern(combined)

    def all(self, predicate=bool):
        """Return whether every top-level item passes a safe predicate."""
        if len(self) > 256:
            raise ValueError('all input is limited to 256 items')
        if not len(self):
            return False
        if not _safe_pattern_mapper(predicate):
            raise TypeError('all requires a pure one-argument predicate')
        for item in self:
            if not predicate(item):
                return False
        return True

    def startswith(self, value):
        """Return whether the first pattern item equals value."""
        if len(self) > 256:
            raise ValueError('startswith input is limited to 256 items')
        return len(self) > 0 and self[0] == value

    def limit(self, aggregator, value):
        """Repeat numeric items until a safe monotonic aggregate reaches value."""
        pattern_length = self.__len__()
        if pattern_length > 256:
            raise ValueError('limit input is limited to 256 items')
        if pattern_length == 0:
            raise ValueError('limit requires a non-empty pattern')
        if not _finite_note_number(value):
            raise TypeError('limit threshold must be a finite number')
        if _dexter_builtin_module is None:
            raise TypeError('limit requires trusted built-in aggregators')
        trusted_builtins = _dexter_builtin_module.__dict__
        max_aggregator = trusted_builtins['max']
        allowed = (trusted_builtins['sum'], max_aggregator,
                   trusted_builtins['len'])
        if not any(aggregator is candidate for candidate in allowed):
            raise TypeError('limit supports only the built-in sum, max, or len')
        for item in self:
            if not _finite_note_number(item):
                raise TypeError('limit supports finite numeric note patterns only')
        if (aggregator is max_aggregator and
                aggregator(list(self)) < value):
            raise ValueError('limit max threshold is not reachable from this pattern')

        output = []
        while True:
            if output or aggregator is not max_aggregator:
                aggregate = aggregator(output)
                if not _finite_note_number(aggregate):
                    raise ValueError('limit aggregate must remain finite')
                if aggregate >= value:
                    return _FoxDotFinitePattern(output)
            output_length = output.__len__()
            if output_length >= 256:
                raise ValueError('limit output did not reach its threshold within 256 items')
            output.append(self[output_length % pattern_length])

    def every(self, count, method, *args, **kwargs):
        """Repeat a phrase, then append one allowlisted transformed copy."""
        if isinstance(count, bool) or not isinstance(count, int):
            raise TypeError('every count must be a whole number')
        if not 1 <= count <= 256:
            raise ValueError('every count must be from 1 to 256')
        if len(self) > 256:
            raise ValueError('every input is limited to 256 items')
        if not isinstance(method, str):
            raise TypeError('every transform must be a supported method name')
        if kwargs:
            raise TypeError('every does not accept keyword arguments')

        if method in ('reverse', 'mirror'):
            if args:
                raise TypeError('every ' + method + ' takes no arguments')
            transformed = self.reverse() if method == 'reverse' else self.mirror()
        elif method == 'rotate':
            amount = 1 if not args else args[0]
            if len(args) > 1 or isinstance(amount, bool) or not isinstance(amount, int):
                raise TypeError('every rotate accepts one whole-number amount')
            transformed = self.rotate(amount)
        elif method in ('shuffle', 'stutter'):
            if len(args) > 1:
                raise TypeError('every ' + method + ' accepts at most one count')
            amount = (1 if method == 'shuffle' else 2) if not args else args[0]
            if isinstance(amount, bool) or not isinstance(amount, int):
                raise TypeError('every ' + method + ' count must be a whole number')
            transformed = self.shuffle(amount) if method == 'shuffle' else self.stutter(amount)
        else:
            raise ValueError(
                'every supports only reverse, rotate, mirror, shuffle, and stutter')

        expanded_length = len(self) * (count - 1) + len(transformed)
        if expanded_length > 256:
            raise ValueError('every output is limited to 256 items')
        return _FoxDotFinitePattern(
            list(self) * (count - 1) + list(transformed))

    def copy(self):
        """Return an independent, bounded copy of pattern/group containers."""
        if len(self) > 256:
            raise ValueError('copy input is limited to 256 items')
        budget = [0]

        def clone(value, depth):
            if depth > 16:
                raise ValueError('copy nesting is limited to 16 levels')
            budget[0] += 1
            if budget[0] > 256:
                raise ValueError('copy structure is limited to 256 values')
            if isinstance(value, _FoxDotFinitePattern):
                if len(value) > 256:
                    raise ValueError('copy nested patterns are limited to 256 items')
                return _FoxDotFinitePattern([
                    clone(item, depth + 1) for item in value])
            if isinstance(value, _FoxDotChord):
                return _FoxDotChord(*[
                    clone(item, depth + 1) for item in value])
            if isinstance(value, tuple):
                if len(value) > 256:
                    raise ValueError('copy groups are limited to 256 items')
                return tuple(clone(item, depth + 1) for item in value)
            if isinstance(value, list):
                if len(value) > 256:
                    raise ValueError('copy groups are limited to 256 items')
                return [clone(item, depth + 1) for item in value]
            return value

        return _FoxDotFinitePattern([
            clone(item, 1) for item in self])

    def true_copy(self, new_data=None):
        """Return a bounded shallow copy, preserving nested object references."""
        source = self if new_data is None else new_data
        if isinstance(source, _FoxDotFinitePattern):
            values = list(source)
        elif isinstance(source, (list, tuple)):
            values = list(source)
        elif isinstance(source, range):
            try:
                if len(source) > 256:
                    raise ValueError(
                        'true_copy input is limited to 256 items')
            except OverflowError:
                raise ValueError('true_copy range is too large')
            values = list(source)
        else:
            raise TypeError(
                'true_copy data must be a finite Pattern, list, tuple, or range')
        if len(values) > 256:
            raise ValueError('true_copy input is limited to 256 items')

        budget = [0]

        def validate(value, depth):
            if depth > 16:
                raise ValueError(
                    'true_copy nesting is limited to 16 levels')
            budget[0] += 1
            if budget[0] > 256:
                raise ValueError(
                    'true_copy structure is limited to 256 nodes')
            if isinstance(value, _FoxDotFinitePattern):
                if len(value) > 256:
                    raise ValueError(
                        'true_copy nested patterns are limited to 256 items')
                for child in value:
                    validate(child, depth + 1)
                return
            if isinstance(value, _FoxDotChord):
                if len(value) > 8:
                    raise ValueError(
                        'true_copy chord groups are limited to 8 notes')
                for child in value:
                    validate(child, depth + 1)
                return
            if isinstance(value, (list, tuple)):
                if len(value) > 256:
                    raise ValueError(
                        'true_copy groups are limited to 256 items')
                for child in value:
                    validate(child, depth + 1)
                return
            if value is None or _finite_note_number(value):
                return
            if isinstance(value, str) and len(value) <= 256:
                return
            raise TypeError(
                'true_copy supports finite values, text, rests, and groups')

        for value in values:
            validate(value, 0)
        # This engine stores Pattern data in the list itself. The root list is
        # detached, while nested Pattern/group objects intentionally stay shared.
        return _FoxDotFinitePattern(values)

    def asGroup(self):
        """Treat this finite note pattern as one simultaneous chord."""
        if not 1 <= len(self) <= 8:
            raise ValueError('asGroup requires 1..8 notes')
        if any(not _finite_note_number(note) for note in self):
            raise TypeError(
                'asGroup supports flat finite numeric note patterns only')
        return _FoxDotChord(*self)

    def group(self):
        """FoxDot-compatible alias for asGroup()."""
        return self.asGroup()

    def flatten(self):
        """Flatten nested finite groups into one simultaneous chord."""
        if len(self) > 256:
            raise ValueError('flatten input is limited to 256 items')
        notes = []

        def collect(item, depth):
            if depth > 16:
                raise ValueError('flatten nesting is limited to 16 levels')
            if isinstance(item, (_FoxDotChord, _FoxDotFinitePattern)):
                if len(item) > 256:
                    raise ValueError('flatten groups are limited to 256 items')
                for child in item:
                    collect(child, depth + 1)
                return
            notes.append(item)
            if len(notes) > 8:
                raise ValueError('flatten chord is limited to 8 notes')

        for item in self:
            collect(item, 1)
        if not notes:
            raise ValueError('flatten requires at least one note')
        if any(not _finite_note_number(note) for note in notes):
            raise TypeError('flatten supports numeric notes and PGroup chords only')
        return _FoxDotChord(*notes)

    def _convert_numeric(self, converter, method_name):
        """Recursively convert a bounded numeric pattern, preserving rests."""
        if len(self) > 256:
            raise ValueError(method_name + ' input is limited to 256 items')
        budget = [0]

        def convert(value, depth, root=False):
            if depth > 16:
                raise ValueError(method_name + ' nesting is limited to 16 levels')
            if not root:
                budget[0] += 1
                if budget[0] > 256:
                    raise ValueError(
                        method_name + ' structure is limited to 256 values')
            if isinstance(value, _FoxDotFinitePattern):
                if len(value) > 256:
                    raise ValueError(
                        method_name + ' nested patterns are limited to 256 items')
                return _FoxDotFinitePattern([
                    convert(item, depth + 1) for item in value])
            if isinstance(value, _FoxDotChord):
                return _FoxDotChord(*[
                    convert(item, depth + 1) for item in value])
            if isinstance(value, tuple):
                if len(value) > 256:
                    raise ValueError(
                        method_name + ' groups are limited to 256 items')
                return tuple(convert(item, depth + 1) for item in value)
            if isinstance(value, list):
                if len(value) > 256:
                    raise ValueError(
                        method_name + ' groups are limited to 256 items')
                return [convert(item, depth + 1) for item in value]
            if value is None:
                return None
            if not _finite_note_number(value):
                raise TypeError(
                    method_name + ' supports finite numeric notes and rests only')
            try:
                converted = converter(value)
            except (OverflowError, TypeError, ValueError):
                raise ValueError(
                    method_name + ' could not convert a numeric note')
            if not _finite_note_number(converted):
                raise ValueError(method_name + ' results must remain finite')
            return converted

        return convert(self, 0, root=True)

    def int(self):
        """Recursively truncate finite numeric notes to whole degrees."""
        return self._convert_numeric(int, 'int')

    def float(self):
        """Recursively convert finite numeric notes to floating-point degrees."""
        return self._convert_numeric(float, 'float')

    def str(self):
        """Convert numeric values to text while preserving sample symbols."""
        if len(self) > 256:
            raise ValueError('str input is limited to 256 items')
        budget = [0]

        def convert(value, depth, root=False):
            if depth > 16:
                raise ValueError('str nesting is limited to 16 levels')
            if not root:
                budget[0] += 1
                if budget[0] > 256:
                    raise ValueError('str structure is limited to 256 values')
            if isinstance(value, _FoxDotFinitePattern):
                if len(value) > 256:
                    raise ValueError('str nested patterns are limited to 256 items')
                return _FoxDotFinitePattern([
                    convert(item, depth + 1) for item in value])
            if isinstance(value, _FoxDotChord):
                if len(value) > 8:
                    raise ValueError('str chord groups are limited to 8 items')
                # A tuple of text is no longer a numeric chord, so do not
                # preserve the chord marker after converting its notes.
                return tuple(convert(item, depth + 1) for item in value)
            if isinstance(value, tuple):
                if len(value) > 256:
                    raise ValueError('str groups are limited to 256 items')
                return tuple(convert(item, depth + 1) for item in value)
            if isinstance(value, list):
                if len(value) > 256:
                    raise ValueError('str groups are limited to 256 items')
                return [convert(item, depth + 1) for item in value]
            if value is None or isinstance(value, str):
                return value
            if not _finite_note_number(value):
                raise TypeError(
                    'str supports finite numeric values, sample strings, and rests only')
            return _FoxDotNumericText(str(value))

        return convert(self, 0, root=True)

    def string(self):
        """Build a bounded FoxDot-style play string from finite Pattern data."""
        if len(self) > 256:
            raise ValueError('string input is limited to 256 items')
        budget = [0]

        def join_items(items, depth, wrap):
            parts = []
            output_length = 2 if wrap else 0
            for item in items:
                part = render_item(item, depth + 1)
                output_length += len(part)
                if output_length > 4096:
                    raise ValueError('string output is limited to 4096 characters')
                parts.append(part)
            text = ''.join(parts)
            return '(' + text + ')' if wrap else text

        def render_item(value, depth):
            if depth > 16:
                raise ValueError('string nesting is limited to 16 levels')
            budget[0] += 1
            if budget[0] > 256:
                raise ValueError('string structure is limited to 256 values')
            if isinstance(value, _FoxDotFinitePattern):
                if len(value) > 256:
                    raise ValueError('string nested patterns are limited to 256 items')
                return join_items(value, depth, True)
            if isinstance(value, _FoxDotChord):
                if len(value) > 8:
                    raise ValueError('string chords are limited to 8 notes')
                return join_items(value, depth, False)
            if isinstance(value, tuple):
                if len(value) > 256:
                    raise ValueError('string groups are limited to 256 items')
                return join_items(value, depth, False)
            if isinstance(value, list):
                if len(value) > 256:
                    raise ValueError('string nested groups are limited to 256 items')
                return join_items(value, depth, True)
            if value is None:
                return ' '
            if isinstance(value, _FoxDotNumericText):
                return str(value)
            if isinstance(value, str):
                if len(value) > 4096:
                    raise ValueError(
                        'string input is limited to 4096 characters')
                try:
                    _sample_parse_nodes(value)
                except (TypeError, ValueError):
                    raise TypeError(
                        'string supports valid sample symbols and numeric text only')
                return value
            if _finite_note_number(value):
                return str(value)
            raise TypeError(
                'string supports finite notes, rests, groups, and sample symbols')

        return join_items(self, 0, False)

    def items(self):
        """Return bounded, independent (index, value) pairs like enumerate."""
        snapshot = self.copy()
        return [(index, value) for index, value in enumerate(snapshot)]

    def getitem(self, key):
        """FoxDot-style cyclic access, with bounded pattern-key expansion."""
        if len(self) > 256:
            raise ValueError('getitem source is limited to 256 items')
        if isinstance(key, slice):
            return self[key]

        if isinstance(key, (_FoxDotFinitePattern, list, tuple)):
            if len(key) > 256:
                raise ValueError('getitem index pattern is limited to 256 items')
            indices = list(key)
            return _FoxDotFinitePattern([
                self._getitem_cyclic(index, 0) for index in indices])
        return self._getitem_cyclic(key, 0)

    def _getitem_cyclic(self, index, depth):
        if depth > 16:
            raise ValueError('getitem nested-pattern depth is limited to 16')
        if isinstance(index, bool) or not isinstance(index, int):
            raise TypeError('getitem index values must be whole numbers')
        if not len(self):
            raise ValueError('getitem cannot index an empty Pattern')
        position = index % len(self)
        value = list.__getitem__(self, position)
        if isinstance(value, _FoxDotFinitePattern):
            return value._getitem_cyclic(index // len(self), depth + 1)
        return value

    def getslice(self, start=None, stop=None, step=1):
        """FoxDot-style bounded slice using cyclic Pattern access."""
        if len(self) > 256:
            raise ValueError('getslice source is limited to 256 items')
        if start is None:
            start = 0
        if stop is None:
            stop = len(self)
        if step is None:
            step = 1
        for name, value in (('start', start), ('stop', stop), ('step', step)):
            if isinstance(value, bool) or not isinstance(value, int):
                raise TypeError('getslice ' + name + ' must be a whole number')
        if step == 0:
            raise ValueError('getslice step cannot be zero')
        if stop < start:
            stop = len(self) + stop
        try:
            indices = range(start, stop, step)
            if len(indices) > 256:
                raise ValueError('getslice output is limited to 256 items')
        except OverflowError:
            raise ValueError('getslice range is too large')
        return self.getitem(_FoxDotFinitePattern(indices))

    def _comparison_values(self, other, method_name):
        if isinstance(other, _FoxDotNumericText):
            raise TypeError(method_name + ' requires finite Pattern values')
        if isinstance(other, str):
            if _sample_symbols_for_item(other) is not None:
                values = [other]
            elif all(char.isspace() or char in _SAMPLE_SYMBOLS
                     for char in other):
                values = list(other)
            else:
                raise TypeError(
                    method_name + ' accepts simple sample symbols or Patterns')
        elif isinstance(other, (_FoxDotFinitePattern, list, tuple, range)):
            if len(other) > 256:
                raise ValueError(method_name + ' inputs are limited to 256 items')
            values = list(other)
        else:
            values = [other]
        if len(values) > 256:
            raise ValueError(method_name + ' inputs are limited to 256 items')
        self._validate_mutation_values(values)
        return values

    def _validate_comparison_values(self, values, method_name):
        budget = [0]

        def visit(item, depth):
            if depth > 16:
                raise ValueError(
                    method_name + ' nesting is limited to 16 levels')
            budget[0] += 1
            if budget[0] > 256:
                raise ValueError(
                    method_name + ' values are limited to 256 items')
            if item is None or _finite_note_number(item):
                return
            if isinstance(item, str):
                if len(item) > 256:
                    raise ValueError(
                        method_name + ' text values are limited to 256 characters')
                return
            if isinstance(item, (list, tuple)):
                if len(item) > 256:
                    raise ValueError(
                        method_name + ' groups are limited to 256 items')
                for child in item:
                    visit(child, depth + 1)
                return
            raise TypeError(
                method_name + ' supports finite values, text, rests, and groups')

        for value in values:
            visit(value, 0)

    def _comparison_operand_values(self, other, method_name):
        if isinstance(other, _FoxDotNumericText):
            values, sequence = [other], False
        elif isinstance(other, str):
            sample_symbols = _sample_symbols_for_item(other)
            if sample_symbols is not None:
                values, sequence = [other], False
            else:
                sample_sequence = len(other) > 0
                for char in other:
                    if not char.isspace() and char not in _SAMPLE_SYMBOLS:
                        sample_sequence = False
                        break
                if sample_sequence:
                    values, sequence = list(other), True
                else:
                    values, sequence = [other], False
        elif isinstance(other, (_FoxDotFinitePattern, list, tuple, range)):
            try:
                values = list(other)
            except OverflowError:
                raise ValueError(method_name + ' operand is too large')
            sequence = True
        else:
            values, sequence = [other], False
        if len(values) > 256:
            raise ValueError(method_name + ' inputs are limited to 256 items')
        self._validate_comparison_values(values, method_name)
        return values, sequence

    def _compare_pattern(self, other, operation, method_name):
        if len(self) > 256:
            raise ValueError(method_name + ' input is limited to 256 items')
        self._validate_comparison_values(self, method_name)
        values, sequence = self._comparison_operand_values(other, method_name)
        if not len(self):
            return _FoxDotComparisonPattern()
        if sequence and not values:
            raise ValueError(method_name + ' cannot cycle an empty Pattern')
        length = (self._laced_length(self, values)
                  if sequence else len(self))
        if length > 256:
            raise ValueError(method_name + ' expansion is limited to 256 items')
        budget = [0]
        result = [
            self._comparison_apply(
                self[index % len(self)],
                values[index % len(values)] if sequence else values[0],
                operation, method_name, budget)
            for index in range(length)
        ]
        return _FoxDotComparisonPattern(result)

    def eq(self, other):
        """Return FoxDot-style 0/1 equality values with right-side cycling."""
        self._validate_mutation_values(self)
        values = self._comparison_values(other, 'eq')
        if len(self) and not values:
            raise ValueError('eq cannot cycle an empty right-hand Pattern')
        return _FoxDotFinitePattern([
            1 if value == values[index % len(values)] else 0
            for index, value in enumerate(self)]) if len(self) else _FoxDotFinitePattern()

    def ne(self, other):
        """Return FoxDot-style 0/1 inequality values with right-side cycling."""
        self._validate_mutation_values(self)
        values = self._comparison_values(other, 'ne')
        if len(self) and not values:
            raise ValueError('ne cannot cycle an empty right-hand Pattern')
        return _FoxDotFinitePattern([
            1 if value != values[index % len(values)] else 0
            for index, value in enumerate(self)]) if len(self) else _FoxDotFinitePattern()

    def _mutation_kind(self, value, budget, depth=0):
        """Validate one appended value and return numeric/sample/neutral kind."""
        if depth > 16:
            raise ValueError('Pattern mutation nesting is limited to 16 levels')
        budget[0] += 1
        if budget[0] > 256:
            raise ValueError('Pattern mutation is limited to 256 values')
        if value is None:
            return None
        if _finite_note_number(value):
            return 'numeric'
        if isinstance(value, str):
            if (value.__class__ is str and
                    _sample_symbols_for_item(value) is not None):
                return 'sample'
            raise TypeError(
                'Pattern mutation accepts sample symbols, not numeric text')
        if isinstance(value, (list, tuple, _FoxDotFinitePattern)):
            if not 1 <= len(value) <= 8:
                raise ValueError(
                    'mutated chord/sample groups must contain 1..8 items')
            kinds = []
            for child in value:
                kind = self._mutation_kind(child, budget, depth + 1)
                if kind is not None and kind not in kinds:
                    kinds.append(kind)
            if len(kinds) > 1:
                raise TypeError(
                    'Pattern mutation cannot mix notes and sample symbols')
            return kinds[0] if kinds else None
        raise TypeError(
            'Pattern mutation accepts finite notes, rests, groups, and sample symbols')

    def _copy_mutation_item(self, value, depth=0):
        if depth > 16:
            raise ValueError('Pattern mutation nesting is limited to 16 levels')
        if isinstance(value, _FoxDotFinitePattern):
            if len(value) > 256:
                raise ValueError('nested pattern is limited to 256 items')
            return _FoxDotFinitePattern([
                self._copy_mutation_item(item, depth + 1) for item in value])
        if isinstance(value, _FoxDotChord):
            return _FoxDotChord(*[
                self._copy_mutation_item(item, depth + 1) for item in value])
        if isinstance(value, tuple):
            return tuple(self._copy_mutation_item(item, depth + 1)
                         for item in value)
        if isinstance(value, list):
            return [self._copy_mutation_item(item, depth + 1)
                    for item in value]
        return value

    def _validate_mutation_values(self, values):
        budget = [0]
        kinds = []
        for value in values:
            kind = self._mutation_kind(value, budget)
            if kind is not None and kind not in kinds:
                kinds.append(kind)
        if len(kinds) > 1:
            raise TypeError(
                'Pattern mutation cannot mix notes and sample symbols')

    def append(self, item):
        """Append one bounded value in place and return None, like FoxDot."""
        if len(self) >= 256:
            raise ValueError('append result is limited to 256 top-level items')
        pending = list(self) + [item]
        self._validate_mutation_values(pending)
        copied = self._copy_mutation_item(item)
        list.append(self, copied)
        return None

    def extend(self, sequence):
        """Append a bounded finite sequence in place and return None."""
        if isinstance(sequence, _FoxDotNumericText):
            raise TypeError('extend requires sample text or a finite sequence')
        if isinstance(sequence, (str, _FoxDotFinitePattern, list, tuple, range)):
            try:
                sequence_length = len(sequence)
            except OverflowError:
                raise ValueError('extend input is too large')
            if sequence_length > 256:
                raise ValueError('extend input is limited to 256 items')
            if len(self) + sequence_length > 256:
                raise ValueError('extend result is limited to 256 top-level items')
            additions = list(sequence)
        else:
            raise TypeError(
                'extend requires a finite Pattern, list, tuple, range, or string')
        if not additions:
            return None
        pending = list(self) + additions
        self._validate_mutation_values(pending)
        copied = [self._copy_mutation_item(item) for item in additions]
        list.extend(self, copied)
        return None

    def insert(self, index, item):
        """Insert a bounded value in place, with Python list index clamping."""
        if isinstance(index, bool) or not isinstance(index, int):
            raise TypeError('insert index must be a whole number')
        if len(self) >= 256:
            raise ValueError('insert result is limited to 256 top-level items')
        position = index
        if position < 0:
            position = max(0, len(self) + position)
        else:
            position = min(len(self), position)
        pending = list(self)
        pending.insert(position, item)
        self._validate_mutation_values(pending)
        copied = self._copy_mutation_item(item)
        list.insert(self, position, copied)
        return None

    def pop(self, index=-1):
        """Remove and return one item, using bounded Python list indexing."""
        if isinstance(index, bool) or not isinstance(index, int):
            raise TypeError('pop index must be a whole number')
        position = index
        if position < 0:
            position += len(self)
        if position < 0 or position >= len(self):
            raise IndexError('pop index out of range')
        return list.pop(self, position)

    def remove(self, item):
        """Remove the first matching bounded item in place and return None."""
        self._validate_mutation_values([item])
        try:
            index = list.index(self, item)
        except ValueError:
            raise ValueError('Pattern.remove(x): x is not in the pattern')
        list.pop(self, index)
        return None

    def set(self, index, value):
        """Replace one item in place and return this Pattern, like FoxDot."""
        if isinstance(index, bool) or not isinstance(index, int):
            raise TypeError('set index must be a whole number')
        position = index
        if position < 0:
            position += len(self)
        if position < 0 or position >= len(self):
            raise IndexError('Pattern.set index out of range')
        pending = list(self)
        pending[position] = value
        self._validate_mutation_values(pending)
        copied = self._copy_mutation_item(value)
        list.__setitem__(self, position, copied)
        return self

    def setitem(self, index, value):
        """FoxDot-compatible indexed mutation; returns None like the source API."""
        self.set(index, value)
        return None

    def alt(self, other):
        """Return a fresh bounded Pattern containing the alternate sequence."""
        if isinstance(other, _FoxDotNumericText):
            raise TypeError('alt requires a finite pattern or valid note/sample values')
        if isinstance(other, (str, _FoxDotFinitePattern, list, tuple, range)):
            try:
                values = list(other)
            except OverflowError:
                raise ValueError('alt input is too large')
        elif other is None or _finite_note_number(other):
            values = [other]
        else:
            raise TypeError(
                'alt requires a finite pattern or valid note/sample values')
        if len(values) > 256:
            raise ValueError('alt input is limited to 256 items')
        self._validate_mutation_values(values)
        return _FoxDotFinitePattern([
            self._copy_mutation_item(item) for item in values])

    def pivot(self, index):
        indices = (list(index) if isinstance(
            index, (list, tuple, _FoxDotFinitePattern)) else [index])
        if len(indices) > 256:
            raise ValueError('pivot index patterns are limited to 256 items')
        if len(self) and len(self) * len(indices) > 256:
            raise ValueError('pivot output is limited to 256 items')
        result = []
        length = len(self)
        for pivot_index in indices:
            if isinstance(pivot_index, bool) or not isinstance(pivot_index, int):
                raise TypeError('pivot indices must be whole numbers')
            if not length:
                continue
            midpoint = length / 2.0
            if pivot_index > midpoint:
                pivot_index = length - pivot_index - 1
                transformed = self.mirror().rotate(
                    (2 * (pivot_index % length)) + 1)
            else:
                transformed = self.rotate(
                    (2 * (pivot_index % length)) + 1).mirror()
            result.extend(transformed)
        return _FoxDotFinitePattern(result)

    def layer(self, method, *args, **kwargs):
        if not isinstance(method, str):
            raise ValueError(
                'layer requires an allowed pattern method name')
        methods = {
            'reverse': self.reverse,
            'rotate': self.rotate,
            'mirror': self.mirror,
            'invert': self.invert,
            'palindrome': self.palindrome,
            'stutter': self.stutter,
            'repeat': self.repeat,
            'stretch': self.stretch,
            'loop': self.loop,
            'shuffle': self.shuffle,
            'true_shuffle': self.true_shuffle,
            'shufflets': self.shufflets,
            'sort': self.sort,
            'unduplicate': self.unduplicate,
            'undup': self.undup,
            'arp': self.arp,
            'splice': self.splice,
            'replace': self.replace,
            'trim': self.trim,
            'ltrim': self.ltrim,
            'normalise': self.normalise,
            'norm': self.norm,
            'zip': self.zip,
            'deepzip': self.deepzip,
            'deeprzip': self.deeprzip,
            'map': self.map,
            'pivot': self.pivot,
        }
        if method not in methods:
            raise ValueError(
                'layer requires an allowed pattern method name')
        transformed = methods[method](*args, **kwargs)
        if not isinstance(transformed, _FoxDotFinitePattern):
            raise TypeError('layer transform must return a finite P pattern')
        return self._zip_with(transformed)

    def stutter(self, count=2):
        counts = list(count) if isinstance(count, (list, tuple)) else [count]
        if not counts:
            raise ValueError('stutter requires at least one repeat count')
        if not len(self):
            return _FoxDotFinitePattern()
        length = self._laced_length(self, counts)
        if length > 256:
            raise ValueError('stutter is limited to 256 expanded items')
        values = []
        for index in range(length):
            repetitions = counts[index % len(counts)]
            if not isinstance(repetitions, (int, float)):
                raise ValueError('stutter counts must be whole numbers from 0 to 16')
            repeat_count = int(repetitions)
            if repeat_count != repetitions or repeat_count < 0 or repeat_count > 16:
                raise ValueError('stutter counts must be whole numbers from 0 to 16')
            if len(values) + repeat_count > 256:
                raise ValueError('stutter is limited to 256 expanded items')
            values.extend([self[index % len(self)]] * repeat_count)
        return _FoxDotFinitePattern(values)

    def palindrome(self):
        if len(self) * 2 > 256:
            raise ValueError('palindrome is limited to 256 expanded items')
        return _FoxDotFinitePattern(list(self) + list(reversed(self)))

    def _composition_items(self, value):
        items = list(value) if isinstance(value, (list, tuple)) else [value]
        if any(self._contains_string(item) for item in items):
            raise TypeError('P pattern arithmetic is limited to numeric notes, rests, and chords; use reverse(), rotate(), or | for sample-symbol patterns')
        return items

    def _sample_sequence(self, value):
        if isinstance(value, _FoxDotFinitePattern):
            items = list(value)
        elif isinstance(value, str):
            items = list(value)
        elif isinstance(value, (list, tuple)):
            items = list(value)
        else:
            return None
        if not items:
            return None
        if all(_sample_symbols_for_item(item) is not None for item in items):
            return items
        return None

    def _concatenate(self, left_value, right_value):
        left_sample = self._sample_sequence(left_value)
        right_sample = self._sample_sequence(right_value)
        if left_sample is not None or right_sample is not None:
            if left_sample is None and isinstance(left_value, (list, tuple, str)) and not left_value:
                left_sample = []
            if right_sample is None and isinstance(right_value, (list, tuple, str)) and not right_value:
                right_sample = []
            if left_sample is None or right_sample is None:
                raise TypeError('P sample-symbol concatenation requires sample symbols or space-rests on both sides')
            if len(left_sample) + len(right_sample) > 256:
                raise ValueError('P sample-symbol concatenation is limited to 256 items')
            return _FoxDotFinitePattern(left_sample + right_sample)
        left = self._composition_items(left_value)
        right = self._composition_items(right_value)
        if len(left) + len(right) > 256:
            raise ValueError('P pattern concatenation is limited to 256 items')
        return _FoxDotFinitePattern(left + right)

    def _contains_string(self, item):
        if isinstance(item, str):
            return True
        if isinstance(item, (list, tuple)):
            return any(self._contains_string(value) for value in item)
        return False

    def _append_chord_notes(self, item, notes):
        if item is None:
            return
        if isinstance(item, (list, tuple)):
            for value in item:
                self._append_chord_notes(value, notes)
            return
        notes.append(item)

    def _zip_item(self, left, right):
        notes = []
        self._append_chord_notes(left, notes)
        self._append_chord_notes(right, notes)
        if len(notes) > 8:
            raise ValueError('zipped chords can contain at most 8 notes')
        if not notes:
            return None
        return notes[0] if len(notes) == 1 else tuple(notes)

    def _zip_sample_item(self, left, right):
        symbols = []
        for item in (left, right):
            members = _sample_symbols_for_item(item)
            if members is None:
                raise TypeError('P sample-symbol & requires finite sample-symbol patterns')
            symbols.extend(members)
            if len(symbols) > 8:
                raise ValueError('zipped sample groups can contain at most 8 symbols')
        if not symbols:
            return ' '
        return symbols[0] if len(symbols) == 1 else tuple(symbols)

    def _zip_with(self, other, reflected=False):
        left_value = other if reflected else self
        right_value = self if reflected else other
        left_sample = (self._sample_sequence(left_value)
                       if isinstance(left_value, _FoxDotFinitePattern) else None)
        right_sample = (self._sample_sequence(right_value)
                        if isinstance(right_value, _FoxDotFinitePattern) else None)
        if left_sample is not None or right_sample is not None:
            if left_sample is None or right_sample is None:
                raise TypeError('P & cannot mix numeric note patterns with sample-symbol patterns')
            if not left_sample or not right_sample:
                return _FoxDotFinitePattern()
            length = self._laced_length(left_sample, right_sample)
            if length > 256:
                raise ValueError('P sample-symbol zipping is limited to 256 expanded items')
            return _FoxDotFinitePattern([
                self._zip_sample_item(
                    left_sample[index % len(left_sample)],
                    right_sample[index % len(right_sample)])
                for index in range(length)
            ])
        left = self._composition_items(left_value)
        right = self._composition_items(right_value)
        if not left or not right:
            return _FoxDotFinitePattern()
        length = self._laced_length(left, right)
        if length > 256:
            raise ValueError('P pattern zipping is limited to 256 expanded items')
        return _FoxDotFinitePattern([
            self._zip_item(left[index % len(left)], right[index % len(right)])
            for index in range(length)
        ])

    def __or__(self, other):
        return self._concatenate(self, other)

    def __ror__(self, other):
        return self._concatenate(other, self)

    def __and__(self, other):
        return self._zip_with(other)

    def __rand__(self, other):
        return self._zip_with(other, True)

def _deep_zip_pattern(left, right, reverse=False):
    def is_sequence(value):
        return isinstance(value, (list, tuple, _FoxDotFinitePattern))

    budget = [0]

    def zip_level(left_value, right_value, depth):
        if depth > 16:
            raise ValueError('deep zip is limited to 16 nested pattern levels')
        left_items = (list(left_value) if is_sequence(left_value)
                      else [left_value])
        right_items = (list(right_value) if is_sequence(right_value)
                       else [right_value])
        if not left_items or not right_items:
            return _FoxDotFinitePattern()
        length = (len(left_items) * len(right_items) //
                  _FoxDotFinitePattern()._gcd(
                      len(left_items), len(right_items)))
        if length > 256 or budget[0] + length > 256:
            raise ValueError('deep zip output is limited to 256 paired items')
        budget[0] += length
        result = []
        for index in range(length):
            left_item = left_items[index % len(left_items)]
            right_item = right_items[index % len(right_items)]
            if is_sequence(left_item) or is_sequence(right_item):
                item = zip_level(left_item, right_item, depth + 1)
            else:
                item = ((right_item, left_item) if reverse else
                        (left_item, right_item))
            result.append(item)
        return _FoxDotFinitePattern(result)

    return zip_level(left, right, 0)

def _finite_note_number(value):
    return (isinstance(value, (int, float)) and not isinstance(value, bool) and
            value == value and value not in (float('inf'), float('-inf')))

def _invert_pitch_values(values, depth=0):
    if depth > 16:
        raise ValueError('invert is limited to 16 nested pattern levels')
    if len(values) > 256:
        raise ValueError('invert input patterns are limited to 256 items')
    notes = [value for value in values if _finite_note_number(value)]
    pivot = max(notes) if notes else 0
    result = []
    for value in values:
        if value is None:
            result.append(None)
        elif _finite_note_number(value):
            inverted = pivot - value
            if not _finite_note_number(inverted):
                raise ValueError('invert results must remain finite numbers')
            result.append(inverted)
        elif isinstance(value, (list, tuple, _FoxDotFinitePattern)):
            if not isinstance(value, _FoxDotFinitePattern) and not 1 <= len(value) <= 8:
                raise ValueError('invert chord groups must contain 1..8 notes')
            children = _invert_pitch_values(value, depth + 1)
            if isinstance(value, _FoxDotFinitePattern):
                result.append(_FoxDotFinitePattern(children))
            elif isinstance(value, tuple):
                result.append(_FoxDotChord(*children) if isinstance(value, _FoxDotChord)
                              else tuple(children))
            else:
                result.append(children)
        else:
            raise TypeError('invert supports finite numeric notes, rests, and numeric chords')
    return result

def _invert_pitch_pattern(pattern):
    return _FoxDotFinitePattern(_invert_pitch_values(pattern))

def _numeric_pattern_item(value):
    if value is None or _finite_note_number(value):
        return True
    if isinstance(value, (list, tuple)):
        return 1 <= len(value) <= 8 and all(_finite_note_number(note) for note in value)
    return False

def _pattern_items(pattern, name):
    if isinstance(pattern, str):
        values = list(pattern)
    elif isinstance(pattern, (list, tuple, _FoxDotFinitePattern)):
        values = list(pattern)
    else:
        raise TypeError(name + ' expects a finite numeric or sample-symbol pattern')
    if len(values) > 256:
        raise ValueError(name + ' input patterns are limited to 256 items')
    if not values:
        return values, None
    if all(isinstance(item, str) and len(item) == 1 and
           (item == ' ' or item in _SAMPLE_SYMBOLS) for item in values):
        return values, 'sample'
    if all(_numeric_pattern_item(item) for item in values):
        return values, 'numeric'
    raise TypeError(name +
                    ' requires either numeric notes/rests/chords or sample symbols/space-rests; do not mix them')

def _compatible_pattern_sequences(patterns, name, minimum=1):
    if len(patterns) < minimum:
        raise ValueError(name + ' requires at least ' + str(minimum) + ' finite patterns')
    sequences = []
    kind = None
    for pattern in patterns:
        values, patternKind = _pattern_items(pattern, name)
        if not values:
            raise ValueError(name + ' patterns cannot be empty')
        if kind is not None and patternKind != kind:
            raise TypeError(name + ' cannot mix numeric note patterns with sample-symbol patterns')
        kind = patternKind
        sequences.append(values)
    return sequences, kind

def _random_pattern_length(length, name):
    if isinstance(length, bool) or not isinstance(length, int):
        raise TypeError(name + ' length must be a whole number')
    if not 1 <= length <= 256:
        raise ValueError(name + ' length must be from 1 to 256')
    return length

def _random_pattern_seed(seed, name):
    global _dexter_random_counter
    if seed is None:
        if _dexter_default_seed is not None:
            seed = _dexter_default_seed
        else:
            _dexter_random_counter += 1
            seed = (int(_dexter_shuffle_seed) +
                    _dexter_random_counter * 1013904223) & 0xffffffff
    elif isinstance(seed, bool) or not isinstance(seed, int):
        raise TypeError(name + ' seed must be a whole number')
    elif not 0 <= seed <= 0xffffffff:
        raise ValueError(name + ' seed must be from 0 to 4294967295')
    seed = int(seed) & 0xffffffff
    return seed if seed else 0x6d2b79f5

def _random_pattern_step(state):
    state ^= (state << 13) & 0xffffffff
    state &= 0xffffffff
    state ^= state >> 17
    state &= 0xffffffff
    state ^= (state << 5) & 0xffffffff
    state &= 0xffffffff
    return state, state / 4294967296.0

def _seeded_pattern_shuffle(values, state):
    shuffled = list(values)
    for index in range(len(shuffled) - 1, 0, -1):
        state, random_value = _random_pattern_step(state)
        other = int(random_value * (index + 1))
        shuffled[index], shuffled[other] = shuffled[other], shuffled[index]
    return shuffled, state

def PRand(start, stop=None, length=256, seed=None):
    length = _random_pattern_length(length, 'PRand')
    if isinstance(start, (str, list, tuple, _FoxDotFinitePattern)):
        if stop is not None:
            raise TypeError('PRand accepts one finite source pattern or integer bounds')
        if isinstance(start, (list, tuple, _FoxDotFinitePattern)):
            choices = list(start)
            if (choices and len(choices) <= 256 and
                    all(_is_note_event_effect_choice(value)
                        for value in choices)):
                state = _random_pattern_seed(seed, 'PRand')
                result = []
                for _ in range(length):
                    state, _ = _random_pattern_step(state)
                    index = (state * len(choices)) >> 32
                    result.append(choices[index])
                return _FoxDotFinitePattern(result)
        values, kind = _pattern_items(start, 'PRand')
        if not values:
            raise ValueError('PRand source pattern cannot be empty')
        state = _random_pattern_seed(seed, 'PRand')
        result = []
        for _ in range(length):
            state, _ = _random_pattern_step(state)
            index = (state * len(values)) >> 32
            result.append(values[index])
        return _FoxDotFinitePattern(result)

    if isinstance(start, bool) or not isinstance(start, int):
        raise TypeError('PRand bounds must be whole numbers or a finite source pattern')
    low = 0 if stop is None else start
    high = start if stop is None else stop
    if isinstance(high, bool) or not isinstance(high, int):
        raise TypeError('PRand bounds must be whole numbers')
    if not -1000000 <= low <= high <= 1000000:
        raise ValueError('PRand bounds must be ordered and within -1000000..1000000')
    state = _random_pattern_seed(seed, 'PRand')
    span = high - low + 1
    result = []
    for _ in range(length):
        state, _ = _random_pattern_step(state)
        result.append(low + ((state * span) >> 32))
    return _FoxDotFinitePattern(result)

def PWhite(lo=0.0, hi=1.0, length=256, seed=None):
    length = _random_pattern_length(length, 'PWhite')
    for value in (lo, hi):
        if (isinstance(value, bool) or not isinstance(value, (int, float)) or
                value != value or value in (float('inf'), float('-inf')) or
                not -1000000.0 <= value <= 1000000.0):
            raise ValueError('PWhite bounds must be finite numbers within -1000000..1000000')
    lo, hi = float(lo), float(hi)
    if lo > hi:
        raise ValueError('PWhite requires lo <= hi')
    state = _random_pattern_seed(seed, 'PWhite')
    result = []
    for _ in range(length):
        state, first = _random_pattern_step(state)
        state, second = _random_pattern_step(state)
        # FoxDot PWhite uses a symmetric triangular distribution, not uniform.
        result.append(lo + ((first + second) * 0.5) * (hi - lo))
    return _FoxDotFinitePattern(result)

def PWalk(max=7, step=1, start=0, length=256, seed=None):
    length = _random_pattern_length(length, 'PWalk')
    for label, value in (('max', max), ('start', start)):
        if (isinstance(value, bool) or not isinstance(value, (int, float)) or
                value != value or value in (float('inf'), float('-inf')) or
                not -1000000.0 <= value <= 1000000.0):
            raise ValueError('PWalk ' + label + ' must be finite and within -1000000..1000000')
    if isinstance(step, (list, tuple, _FoxDotFinitePattern)):
        stepValues, stepKind = _pattern_items(step, 'PWalk step')
        if stepKind != 'numeric' or not stepValues or not all(
                _finite_note_number(value) for value in stepValues):
            raise TypeError('PWalk step requires a non-empty numeric pattern')
    elif _finite_note_number(step):
        stepValues = [step]
    else:
        raise TypeError('PWalk step must be a finite number or numeric pattern')
    stepValues = [abs(float(value)) for value in stepValues]
    if any(value > 1000000.0 for value in stepValues):
        raise ValueError('PWalk step values must be within -1000000..1000000')

    boundary = abs(float(max))
    value = float(start)
    state = _random_pattern_seed(seed, 'PWalk')
    result = []
    for index in range(length):
        if index:
            if value >= boundary:
                direction = -1.0
            elif value <= -boundary:
                direction = 1.0
            else:
                state, choice = _random_pattern_step(state)
                direction = 1.0 if choice < 0.5 else -1.0
            value += direction * stepValues[index % len(stepValues)]
            if not _finite_note_number(value):
                raise ValueError('PWalk generated a non-finite note')
        result.append(value)
    return _FoxDotFinitePattern(result)

def PChain(mapping, length=256, seed=None):
    length = _random_pattern_length(length, 'PChain')
    if not isinstance(mapping, dict):
        raise TypeError('PChain expects a dictionary of transition choices')
    if not 1 <= len(mapping) <= 32:
        raise ValueError('PChain mappings must contain 1 to 32 states')

    normalized = {}
    kind = None
    choiceCount = 0
    for key, rawChoices in mapping.items():
        if isinstance(key, str) and len(key) == 1 and (
                key == ' ' or key in _SAMPLE_SYMBOLS):
            keyKind = 'sample'
        elif _finite_note_number(key) and abs(float(key)) <= 1000000.0:
            keyKind = 'numeric'
        else:
            raise TypeError(
                'PChain keys must be finite numeric notes or single sample symbols')
        if kind is not None and keyKind != kind:
            raise TypeError('PChain cannot mix numeric notes and sample symbols')
        kind = keyKind

        if isinstance(rawChoices, _FoxDotFinitePattern):
            choices = list(rawChoices)
        elif isinstance(rawChoices, list):
            choices = list(rawChoices)
        elif isinstance(rawChoices, tuple):
            choices = [rawChoices]
        else:
            choices = [rawChoices]
        if not choices:
            raise ValueError('PChain transition choices cannot be empty')
        choiceCount += len(choices)
        if choiceCount > 256:
            raise ValueError('PChain transition choices are limited to 256 items')
        choiceValues, choiceKind = _pattern_items(choices, 'PChain')
        if choiceKind != keyKind:
            raise TypeError('PChain transitions must match their key type')
        normalized[key] = choiceValues

    state = _random_pattern_seed(seed, 'PChain')
    value = list(normalized.keys())[0]
    result = []
    for index in range(length):
        if index:
            choices = normalized.get(value)
            if choices:
                state, _ = _random_pattern_step(state)
                choiceIndex = (state * len(choices)) >> 32
                value = choices[choiceIndex]
        result.append(value)
    return _FoxDotFinitePattern(result)

def PDelta(deltas, start=0, length=256):
    length = _random_pattern_length(length, 'PDelta')
    if not _finite_note_number(start) or abs(float(start)) > 1000000.0:
        raise ValueError('PDelta start must be finite and within -1000000..1000000')
    if _finite_note_number(deltas):
        deltaValues = [deltas]
    else:
        deltaValues, deltaKind = _pattern_items(deltas, 'PDelta')
        if not deltaValues:
            raise ValueError('PDelta delta pattern cannot be empty')
        if deltaKind != 'numeric':
            raise TypeError('PDelta requires a numeric delta pattern')
    if not deltaValues:
        raise ValueError('PDelta delta pattern cannot be empty')
    if any(not _finite_note_number(delta) or abs(float(delta)) > 1000000.0
           for delta in deltaValues):
        raise ValueError('PDelta deltas must be finite and within -1000000..1000000')

    value = start
    result = []
    for index in range(length):
        if index:
            value += deltaValues[(index - 1) % len(deltaValues)]
        if not _finite_note_number(value) or abs(float(value)) > 1000000.0:
            raise ValueError('PDelta accumulated notes must stay within -1000000..1000000')
        result.append(value)
    return _FoxDotFinitePattern(result)

def P10(n, seed=None):
    """FoxDot P10: a bounded random binary pattern."""
    length = _random_pattern_length(n, 'P10')
    state = _random_pattern_seed(seed, 'P10')
    result = []
    for _ in range(length):
        state, value = _random_pattern_step(state)
        result.append(1 if value < 0.5 else 0)
    return _FoxDotFinitePattern(result)

def PBern(size=16, ratio=0.5, seed=None):
    """FoxDot Bernoulli pattern of zeroes and ones, with deterministic seeding."""
    length = _random_pattern_length(size, 'PBern')
    if (not _finite_note_number(ratio) or
            not 0.0 <= float(ratio) <= 1.0):
        raise ValueError('PBern ratio must be finite and within 0..1')
    ratio = float(ratio)
    state = _random_pattern_seed(seed, 'PBern')
    result = []
    for _ in range(length):
        state, value = _random_pattern_step(state)
        result.append(1 if value < ratio else 0)
    return _FoxDotFinitePattern(result)

def PSine(n=16):
    """One cycle of FoxDot's sine pattern, sampled at n evenly spaced points."""
    length = _random_pattern_length(n, 'PSine')
    step = (2.0 * 3.141592653589793) / length
    return _FoxDotFinitePattern(
        _dexter_math.sin(step * index) for index in range(length))

def PTri(start, stop=None, step=1):
    """FoxDot triangle sequence: bounded PRange followed by its inner reverse."""
    base = list(PRange(start, stop, step))
    if not base:
        raise ValueError('PTri range cannot be empty')
    result = base + base[::-1][1:-1]
    if len(result) > 256:
        raise ValueError('PTri output is limited to 256 items')
    return _FoxDotFinitePattern(result)

def PSum(n, total, lim=0.125):
    """FoxDot-style bounded duration values whose sum approaches total."""
    length = _random_pattern_length(n, 'PSum')
    if (not _finite_note_number(total) or
            not 0.0 <= float(total) <= 256.0):
        raise ValueError('PSum total must be finite and within 0..256')
    if (not _finite_note_number(lim) or
            not 0.000001 <= float(lim) <= 1.0):
        raise ValueError('PSum lim must be finite and within 0.000001..1')
    total = float(total)
    lim = float(lim)

    # Match FoxDot's dyadic fill strategy while doing whole cyclic rounds in
    # bounded work, rather than iterating once for every fractional increment.
    if total == 0.0:
        return _FoxDotFinitePattern([0.0] * length)
    data = [total + 1.0]
    step = 1.0
    while sum(data) > total:
        data = [step] * length
        step *= 0.5
        if step == 0.0:
            raise ValueError('PSum could not represent the requested total')

    current = sum(data)
    cursor = 0
    for _ in range(64):
        if current >= total or step < lim:
            break
        remaining = total - current
        if step > remaining:
            step *= 0.5
            continue
        increments = int(remaining / step)
        while increments > 0 and increments * step > remaining:
            increments -= 1
        if increments == 0:
            step *= 0.5
            continue
        full_rounds, extra = divmod(increments, length)
        if full_rounds:
            for index in range(length):
                data[index] += full_rounds * step
        for offset in range(extra):
            data[(cursor + offset) % length] += step
        cursor = (cursor + extra) % length
        current = sum(data)

    if (len(data) != length or
            any(not _finite_note_number(value) or value < 0.0 or value > 256.0
                for value in data)):
        raise ValueError('PSum generated values outside the finite pattern bounds')
    return _FoxDotFinitePattern(data)

def PIndex(length=256):
    """Finite FoxDot PIndex: return the access index for each item."""
    length = _random_pattern_length(length, 'PIndex')
    return _FoxDotFinitePattern(range(length))

def PZ12(tokens=(1, 0), p=(1.0, 0.5), length=256):
    """Bounded Renardo PZ12 experimental two-token ordering."""
    length = _random_pattern_length(length, 'PZ12')
    tokenValues, tokenKind = _pattern_items(tokens, 'PZ12 tokens')
    if tokenKind != 'numeric' or len(tokenValues) != 2:
        raise TypeError('PZ12 tokens must contain exactly two numeric values')
    if tokenValues[0] == tokenValues[1]:
        raise ValueError('PZ12 tokens must be distinct')

    weights, weightKind = _pattern_items(p, 'PZ12 weights')
    if weightKind != 'numeric' or len(weights) != 2:
        raise TypeError('PZ12 p must contain exactly two numeric weights')
    if any(not _finite_note_number(weight) or
           not 0.0 <= float(weight) <= 1000000.0 for weight in weights):
        raise ValueError('PZ12 weights must be finite and within 0..1000000')
    maximum = max(float(weight) for weight in weights)
    if maximum <= 0.0:
        raise ValueError('PZ12 requires at least one positive weight')

    # Renardo's PZ12 chooses the token with the greatest cumulative target
    # deficit; ties go to the first token. Keep that ordering, but materialize
    # a finite phrase rather than exposing an unbounded GeneratorPattern.
    probabilities = [float(weight) / maximum for weight in weights]
    counts = [0, 0]
    result = []
    for index in range(length):
        target = index + 1
        deficits = [probabilities[tokenIndex] * target - counts[tokenIndex]
                    for tokenIndex in range(2)]
        chosen = 0 if deficits[0] >= deficits[1] else 1
        result.append(tokenValues[chosen])
        counts[chosen] += 1
    return _FoxDotFinitePattern(result)

def PFibMod(length=31):
    """Bounded prefix of Renardo's Fibonacci-number pattern generator."""
    length = _random_pattern_length(length, 'PFibMod')
    if length > 31:
        raise ValueError(
            'PFibMod output is limited to 31 items to keep notes within 1000000')
    result = []
    previous, current = 0, 1
    for _ in range(length):
        result.append(previous)
        previous, current = current, previous + current
    return _FoxDotFinitePattern(result)

def PxRand(start, stop=None, length=256, seed=None):
    """FoxDot PxRand with bounded output and seeded no-adjacent-repeat choice."""
    length = _random_pattern_length(length, 'PxRand')
    state = _random_pattern_seed(seed, 'PxRand')
    if isinstance(start, (str, list, tuple, _FoxDotFinitePattern)):
        if stop is not None:
            raise TypeError('PxRand accepts one finite source pattern or integer bounds')
        values, _ = _pattern_items(start, 'PxRand')
        if not values:
            raise ValueError('PxRand source pattern cannot be empty')
        result = []
        previous = None
        hasPrevious = False
        for _ in range(length):
            choices = ([value for value in values if value != previous]
                       if hasPrevious else values)
            if not choices:
                raise ValueError(
                    'PxRand needs at least two distinct choices for repeated output')
            state, _ = _random_pattern_step(state)
            index = (state * len(choices)) >> 32
            previous = choices[index]
            result.append(previous)
            hasPrevious = True
        return _FoxDotFinitePattern(result)

    if isinstance(start, bool) or not isinstance(start, int):
        raise TypeError('PxRand bounds must be whole numbers or a finite source pattern')
    low = 0 if stop is None else start
    high = start if stop is None else stop
    if isinstance(high, bool) or not isinstance(high, int):
        raise TypeError('PxRand bounds must be whole numbers')
    if not -1000000 <= low <= high <= 1000000:
        raise ValueError(
            'PxRand bounds must be ordered and within -1000000..1000000')
    span = high - low + 1
    if length > 1 and span < 2:
        raise ValueError(
            'PxRand needs at least two distinct choices for repeated output')
    result = []
    previous = None
    hasPrevious = False
    for _ in range(length):
        state, _ = _random_pattern_step(state)
        if hasPrevious:
            choiceIndex = (state * (span - 1)) >> 32
            previousIndex = previous - low
            if choiceIndex >= previousIndex:
                choiceIndex += 1
        else:
            choiceIndex = (state * span) >> 32
        previous = low + choiceIndex
        result.append(previous)
        hasPrevious = True
    return _FoxDotFinitePattern(result)

def PwRand(values, weights, length=256, seed=None):
    """FoxDot weighted random choices with bounded weights and seeded output."""
    length = _random_pattern_length(length, 'PwRand')
    valueItems, _ = _pattern_items(values, 'PwRand values')
    if not valueItems:
        raise ValueError('PwRand values cannot be empty')
    if _finite_note_number(weights):
        weightItems = [weights]
    else:
        weightItems, weightKind = _pattern_items(weights, 'PwRand weights')
        if weightKind != 'numeric':
            raise TypeError('PwRand weights must be numeric whole numbers')
    stretchedWeights = list(
        _FoxDotFinitePattern(weightItems).stretch(len(valueItems)))
    if any(isinstance(weight, bool) or not isinstance(weight, int)
           for weight in stretchedWeights):
        raise TypeError('PwRand weights must be whole numbers')
    if any(weight < 0 or weight > 256 for weight in stretchedWeights):
        raise ValueError('PwRand weights must be within 0..256')
    poolSize = sum(stretchedWeights)
    if not 1 <= poolSize <= 65536:
        raise ValueError('PwRand total weight must be within 1..65536')
    state = _random_pattern_seed(seed, 'PwRand')
    result = []
    for _ in range(length):
        state, _ = _random_pattern_step(state)
        choice = (state * poolSize) >> 32
        for value, weight in zip(valueItems, stretchedWeights):
            choice -= weight
            if choice < 0:
                result.append(value)
                break
    return _FoxDotFinitePattern(result)

def PSquare(length=256):
    length = _random_pattern_length(length, 'PSquare')
    return _FoxDotFinitePattern(index * index for index in range(length))

def _bounded_pattern_integer(value, name, argument, minimum, maximum):
    if isinstance(value, bool) or not isinstance(value, int):
        raise TypeError(name + ' ' + argument + ' must be a whole number')
    if not minimum <= value <= maximum:
        raise ValueError(name + ' ' + argument + ' must be within ' +
                         str(minimum) + '..' + str(maximum))
    return value

def PRange(start, stop=None, step=1):
    """FoxDot-style finite range, limited to at most 256 output notes."""
    if stop is None:
        start, stop = 0, start
    start = _bounded_pattern_integer(
        start, 'PRange', 'start', -1000000, 1000000)
    stop = _bounded_pattern_integer(
        stop, 'PRange', 'stop', -1000000, 1000000)
    step = _bounded_pattern_integer(
        step, 'PRange', 'step', -1000000, 1000000)
    if step == 0:
        raise ValueError('PRange step cannot be zero')
    if start == stop:
        return _FoxDotFinitePattern([start])
    if (start > stop and step > 0) or (start < stop and step < 0):
        step = -step
    values = range(start, stop, step)
    if len(values) > 256:
        raise ValueError('PRange output is limited to 256 notes')
    return _FoxDotFinitePattern(values)

def ramp(start, stop, step=1):
    """Inclusive Sardine-style numeric ramp with finite, bounded output."""
    values = (start, stop, step)
    if any(isinstance(value, bool) or
           not isinstance(value, (int, float)) for value in values):
        raise TypeError('ramp start, stop, and step must be finite numbers')
    if any(value != value or value in (float('inf'), float('-inf'))
           for value in values):
        raise ValueError('ramp start, stop, and step must be finite numbers')
    if any(abs(float(value)) > 1000000.0 for value in values):
        raise ValueError('ramp values must be within -1000000..1000000')
    if step == 0:
        raise ValueError('ramp step cannot be zero')
    if start == stop:
        return _FoxDotFinitePattern([start])

    direction = 1 if stop > start else -1
    signed_step = abs(float(step)) * direction
    distance = abs(float(stop) - float(start))
    step_size = abs(float(step))
    limit = distance / step_size
    if limit > 255.0 + 1e-12:
        raise ValueError('ramp output is limited to 256 values')
    count = int(limit + 1e-12) + 1

    result = []
    tolerance = max(1.0, abs(float(start)), abs(float(stop))) * 1e-12
    for index in range(count):
        value = start + index * signed_step
        if direction > 0 and value > stop + tolerance:
            break
        if direction < 0 and value < stop - tolerance:
            break
        if value != value or value in (float('inf'), float('-inf')):
            raise ValueError('ramp values must remain finite')
        if abs(float(value)) > 1000000.0:
            raise ValueError('ramp values must be within -1000000..1000000')
        result.append(value)
    if not result:
        raise ValueError('ramp did not produce any values')
    return _FoxDotFinitePattern(result)

def PSq(a=1, b=2, c=3):
    """FoxDot-style bounded power sequence: a**b through (a+c-1)**b."""
    a = _bounded_pattern_integer(a, 'PSq', 'a', -1000000, 1000000)
    count = _random_pattern_length(c, 'PSq')
    if not _finite_note_number(b) or abs(float(b)) > 16.0:
        raise ValueError('PSq exponent must be finite and within -16..16')
    result = []
    for value in range(a, a + count):
        try:
            powered = value ** b
        except (OverflowError, ZeroDivisionError, ValueError):
            raise ValueError('PSq results must remain finite numbers')
        if (not _finite_note_number(powered) or
                abs(float(powered)) > 1000000.0):
            raise ValueError('PSq results must stay within -1000000..1000000')
        result.append(powered)
    return _FoxDotFinitePattern(result)

def PStep(n, value, default=0):
    """FoxDot-style cyclic pattern with value on every nth step."""
    count = _random_pattern_length(n, 'PStep')
    output = [default] * (count - 1) + [value]
    _pattern_items(output, 'PStep')
    return _FoxDotFinitePattern(output)

def _euclidean_binary_pattern(hits, steps, name):
    hits = _bounded_pattern_integer(hits, name, 'hits', 0, 256)
    steps = _bounded_pattern_integer(steps, name, 'steps', 1, 256)
    if hits > steps:
        raise ValueError(name + ' requires 0 <= hits <= steps <= 256')
    # This evenly distributes hits and puts the first hit at step zero,
    # matching FoxDot's PEuclid(3, 8) orientation.
    return [1 if (index * hits) % steps < hits else 0
            for index in range(steps)]

def PEuclid(n, k):
    """FoxDot-style Euclidean pattern of 1/0 values, capped at 256 steps."""
    return _FoxDotFinitePattern(_euclidean_binary_pattern(n, k, 'PEuclid'))

def PEuclid2(n, k, lo, hi):
    """Euclidean pattern using FoxDot-compatible low/high values."""
    bits = _euclidean_binary_pattern(n, k, 'PEuclid2')
    output = [hi if bit else lo for bit in bits]
    _pattern_items(output, 'PEuclid2')
    return _FoxDotFinitePattern(output)

def PAlt(*patterns):
    sequences, kind = _compatible_pattern_sequences(patterns, 'PAlt', 2)
    probe = _FoxDotFinitePattern()
    length = 1
    for values in sequences:
        length = length * len(values) // probe._gcd(length, len(values))
        if length * len(sequences) > 256:
            raise ValueError('PAlt is limited to 256 expanded items')
    return _FoxDotFinitePattern([
        sequences[patternIndex][step % len(sequences[patternIndex])]
        for step in range(length)
        for patternIndex in range(len(sequences))
    ])

def PJoin(patterns):
    if not isinstance(patterns, (str, list, tuple, _FoxDotFinitePattern)):
        raise TypeError('PJoin expects a list or pattern of finite phrases')
    if len(patterns) > 256:
        raise ValueError('PJoin is limited to 256 input phrases')
    result = []
    kind = None
    for pattern in patterns:
        values, patternKind = _pattern_items(pattern, 'PJoin')
        if patternKind is not None and kind is not None and patternKind != kind:
            raise TypeError('PJoin cannot mix numeric note patterns with sample-symbol patterns')
        if patternKind is not None:
            kind = patternKind
        if len(result) + len(values) > 256:
            raise ValueError('PJoin output is limited to 256 items')
        result.extend(values)
    return _FoxDotFinitePattern(result)

def _pulses_to_durations(pulses):
    count = 1
    result = []
    for pulse in pulses[1:]:
        if pulse == 1:
            result.append(count)
            count = 1
        else:
            count += 1
    result.append(count)
    return result

def _rotate_foxdot_durations(values, amount):
    items = list(values)
    return _FoxDotFinitePattern(items[amount:] + items[:amount])

def _scale_foxdot_durations(values, dur, name):
    if isinstance(dur, _DexterTimeVar):
        raise TypeError(name + ' dur must be a positive number or finite numeric pattern')
    if isinstance(dur, (list, tuple, _FoxDotFinitePattern)):
        scales = list(dur)
        if not scales or len(scales) > 256:
            raise ValueError(name + ' dur pattern must contain 1 to 256 values')
    else:
        scales = [dur]
    for scale in scales:
        if not isinstance(scale, (int, float)):
            raise TypeError(name + ' dur must be a positive number or finite numeric pattern')
        numeric = float(scale)
        if numeric != numeric or numeric in (float('inf'), float('-inf')) or numeric <= 0.0:
            raise ValueError(name + ' dur values must be finite and positive')
    result = _FoxDotFinitePattern(values) * dur
    if not result or len(result) > 256:
        raise ValueError(name + ' output is limited to 256 duration values')
    total = 0.0
    for value in result:
        numeric = float(value)
        if numeric != numeric or numeric in (float('inf'), float('-inf')) or not 0.001 <= numeric <= 4096.0:
            raise ValueError(name + ' durations must be between 0.001 and 4096 beats')
        total += numeric
    if total > 4096.0:
        raise ValueError(name + ' total duration is limited to 4096 beats')
    return _FoxDotFinitePattern(result)

def PBeat(string, start=0, dur=0.5):
    if not isinstance(string, str):
        raise TypeError('PBeat expects a pulse string')
    if len(string) > 256:
        raise ValueError('PBeat pulse strings are limited to 256 characters')
    try:
        rotation = int(start)
    except (TypeError, ValueError, OverflowError):
        raise TypeError('PBeat start must be an integer')
    pulses = [1 if character != ' ' else 0 for character in string]
    durations = _pulses_to_durations(pulses)
    return _scale_foxdot_durations(
        _rotate_foxdot_durations(durations, rotation), dur, 'PBeat')

def _foxdot_euclidean_pulses(hits, steps):
    if hits == 0:
        return [0 for _ in range(steps)]
    groups = [[1 if index < hits else 0] for index in range(steps)]
    remaining = steps
    while True:
        remaining -= hits
        if remaining <= 1:
            break
        if remaining < hits:
            hits, remaining = remaining, hits
        for index in range(hits):
            groups[index].extend(groups[-1])
            del groups[-1]
    return [pulse for group in groups for pulse in group]

def PDur(n, k, start=0, dur=0.25):
    if isinstance(n, bool) or not isinstance(n, int):
        raise TypeError('PDur pulse count must be an integer')
    if isinstance(k, bool) or not isinstance(k, int):
        raise TypeError('PDur step count must be an integer')
    if n < 0 or n > 256 or k < 1 or k > 256:
        raise ValueError('PDur requires 0 <= pulses <= 256 and 1 <= steps <= 256')
    scale = 1.0
    while n > k:
        k *= 2
        scale *= 0.5
        if k > 256:
            raise ValueError('PDur expansion is limited to 256 steps')
    try:
        rotation = int(start)
    except (TypeError, ValueError, OverflowError):
        raise TypeError('PDur start must be an integer')
    durations = _pulses_to_durations(_foxdot_euclidean_pulses(n, k))
    durations = [value * scale for value in durations]
    return _scale_foxdot_durations(
        _rotate_foxdot_durations(durations, rotation), dur, 'PDur')

def PDelay(n, k, start=0, dur=0.25):
    durations = PDur(n, k, start, dur)
    offsets = [0.0]
    for duration in durations[:-1]:
        offsets.append(offsets[-1] + duration)
    return _FoxDotFinitePattern(offsets)

def PStrum(n=4):
    if isinstance(n, bool) or not isinstance(n, int):
        raise TypeError('PStrum subdivision count must be an integer')
    if n < 0 or n > 15:
        raise ValueError('PStrum subdivision count must be between 0 and 15')
    first = _FoxDotFinitePattern([1.0, 0.5]).stutter([1, n + 1])
    second = _FoxDotFinitePattern([1.5, 0.5]).stutter([1, n])
    return first | second | 1.0

def _pzip_numeric_leaves(item, depth=0):
    if item is None:
        return []
    if _finite_note_number(item):
        return [item]
    if not isinstance(item, (list, tuple)):
        raise TypeError('expected a finite numeric note or chord group')
    if depth >= 8 or not 1 <= len(item) <= 8:
        raise TypeError('numeric chord groups are limited to 8 items and 8 levels')
    notes = []
    for child in item:
        notes.extend(_pzip_numeric_leaves(child, depth + 1))
        if len(notes) > 8:
            raise ValueError('numeric chord groups are limited to 8 notes')
    return notes

def _pzip_pattern_values(pattern, name):
    if isinstance(pattern, _FoxDotFinitePattern):
        values = list(pattern)
    elif isinstance(pattern, (list, tuple)):
        values = list(pattern)
    elif pattern is None or (isinstance(pattern, (int, float)) and
                             not isinstance(pattern, bool)):
        values = [pattern]
    else:
        raise TypeError(name +
                        ' accepts finite numeric notes/rests or sample symbols/space-rests')
    if not values:
        raise ValueError(name + ' patterns cannot be empty')
    if len(values) > 256:
        raise ValueError(name + ' input patterns are limited to 256 items')
    kind = None
    for item in values:
        try:
            _pzip_numeric_leaves(item)
            item_kind = 'numeric'
        except TypeError:
            item_kind = ('sample' if _sample_symbols_for_item(item) is not None
                         else None)
        if item_kind is None:
            raise TypeError(name +
                            ' accepts finite numeric notes/rests/chords or sample symbols/space-rests')
        if kind is not None and item_kind != kind:
            raise TypeError(name +
                            ' cannot mix numeric note patterns with sample-symbol patterns')
        kind = item_kind
    return values, kind

def _pzip_laced_length(patterns, name):
    length = 1
    for pattern in patterns:
        other = len(pattern)
        left, right = length, other
        while right:
            left, right = right, left % right
        length = (length // left) * other
        if length > 256:
            raise ValueError(name + ' output is limited to 256 laced items')
    return length

def _pzip_numeric_chord(items, name):
    notes = []
    for item in items:
        notes.extend(_pzip_numeric_leaves(item))
    if len(notes) > 8:
        raise ValueError(name + ' zipped chords are limited to 8 notes')
    return tuple(items)

def PZip(pat1, pat2, *patN):
    parsed = [_pzip_pattern_values(pattern, 'PZip')
              for pattern in (pat1, pat2) + patN]
    if len(parsed) > 8:
        raise ValueError('PZip accepts 2 to 8 patterns')
    kinds = {kind for _, kind in parsed}
    if len(kinds) > 1:
        raise TypeError('PZip cannot mix numeric note patterns with sample-symbol patterns')
    patterns = [values for values, _ in parsed]
    length = _pzip_laced_length(patterns, 'PZip')
    if kinds == {'sample'}:
        zipper = _FoxDotFinitePattern()
        zipped = []
        for index in range(length):
            item = patterns[0][index % len(patterns[0])]
            for pattern in patterns[1:]:
                item = zipper._zip_sample_item(item, pattern[index % len(pattern)])
            zipped.append(item)
        return _FoxDotFinitePattern(zipped)
    return _FoxDotFinitePattern([
        _pzip_numeric_chord(
            [pattern[index % len(pattern)] for pattern in patterns], 'PZip')
        for index in range(length)])

def PZip2(pat1, pat2, rule=None):
    parsed = [_pzip_pattern_values(pat1, 'PZip2'),
              _pzip_pattern_values(pat2, 'PZip2')]
    if parsed[0][1] != parsed[1][1]:
        raise TypeError('PZip2 cannot mix numeric note patterns with sample-symbol patterns')
    patterns = [values for values, _ in parsed]
    length = _pzip_laced_length(patterns, 'PZip2')
    result = []
    sample_zipper = _FoxDotFinitePattern() if parsed[0][1] == 'sample' else None
    for index in range(length):
        left = patterns[0][index % len(patterns[0])]
        right = patterns[1][index % len(patterns[1])]
        if rule is None or rule(left, right):
            result.append(sample_zipper._zip_sample_item(left, right)
                          if sample_zipper is not None else
                          _pzip_numeric_chord((left, right), 'PZip2'))
            if len(result) > 256:
                raise ValueError('PZip2 output is limited to 256 zipped pairs')
    return _FoxDotFinitePattern(result)

class _FoxDotComparisonPattern(_FoxDotFinitePattern):
    """Pattern of 0/1 comparison results with FoxDot-style truth evaluation."""

    def __bool__(self):
        def all_positive(item, depth=0):
            if depth > 16:
                raise ValueError('comparison truth is limited to 16 nested levels')
            if item is None:
                return False
            if isinstance(item, (list, tuple)):
                for value in item:
                    if not all_positive(value, depth + 1):
                        return False
                return True
            if not _finite_note_number(item):
                raise TypeError('comparison truth requires numeric results or rests')
            return item > 0

        for item in self:
            if not all_positive(item):
                return False
        return True


class _FoxDotDurationGroup(tuple):
    def __new__(cls, values):
        return tuple.__new__(cls, values)

def PQuicken(dur=0.5, stepsize=3, steps=6):
    if isinstance(dur, bool) or not isinstance(dur, (int, float)):
        raise TypeError('PQuicken dur must be a positive number of beats')
    dur = float(dur)
    if dur != dur or dur in (float('inf'), float('-inf')) or not 0.0 < dur <= 8.0:
        raise ValueError('PQuicken dur must be greater than 0 and at most 8 beats')
    if isinstance(stepsize, bool) or not isinstance(stepsize, int):
        raise TypeError('PQuicken stepsize must be an integer')
    if isinstance(steps, bool) or not isinstance(steps, int):
        raise TypeError('PQuicken steps must be an integer')
    if stepsize < 2 or stepsize > 257 or steps < 1 or steps > 256:
        raise ValueError('PQuicken requires 2 <= stepsize <= 257 and 1 <= steps <= 256')
    if (stepsize - 1) * steps > 256:
        raise ValueError('PQuicken output is limited to 256 delay offsets')
    delays = []
    count = 0.0
    for _ in range(steps):
        for _ in range(stepsize - 1):
            delays.append(count)
            count += dur / stepsize
        dur /= stepsize
    return _FoxDotFinitePattern(delays)

def PRhythm(durations):
    if not isinstance(durations, (list, tuple, _FoxDotFinitePattern)):
        raise TypeError('PRhythm expects a finite list or P pattern')
    values = list(durations)
    if not values or len(values) > 256:
        raise ValueError('PRhythm requires 1 to 256 duration items')
    if len(values) == 1 and isinstance(values[0], _FoxDotDurationGroup):
        return _FoxDotFinitePattern(values)
    if len(values) == 1 and isinstance(values[0], tuple):
        if not 2 <= len(values[0]) <= 4:
            raise ValueError('PRhythm Euclidean tuples require 2 to 4 PDur arguments')
        return PDur(*values[0])

    expandedItems = [0]

    def parseItem(item, depth):
        if depth > 8:
            raise ValueError('PRhythm nesting is limited to 8 levels')
        if isinstance(item, _FoxDotDurationGroup):
            if not item:
                raise ValueError('PRhythm duration groups cannot be empty')
            base = float(item[0])
            offsets = [float(value) for value in item[1:]]
            if (base != base or base < 0.001 or base > 4096.0 or
                    any(value != value or value < 0.0 or value > 8.0 or value > base
                        for value in offsets)):
                raise ValueError('PRhythm duration-group offsets must fit the 8-beat delay range')
            expandedItems[0] += len(item)
            return item, base
        if isinstance(item, tuple):
            if not 2 <= len(item) <= 4:
                raise ValueError('PRhythm Euclidean tuples require 2 to 4 PDur arguments')
            euclideanDurations = PDur(*item)
            baseDuration = sum(euclideanDurations)
            offsets = []
            elapsed = 0.0
            for duration in euclideanDurations[:-1]:
                elapsed += duration
                offsets.append(elapsed)
            if baseDuration > 4096.0 or any(value > 8.0 for value in offsets):
                raise ValueError('PRhythm grouped offsets must fit the 8-beat delay range')
            expandedItems[0] += len(euclideanDurations)
            return _FoxDotDurationGroup([baseDuration] + offsets), baseDuration
        if isinstance(item, (int, float)) and not isinstance(item, bool):
            value = float(item)
            if value != value or value in (float('inf'), float('-inf')) or not 0.001 <= value <= 4096.0:
                raise ValueError('PRhythm durations must be finite values from 0.001 to 4096 beats')
            expandedItems[0] += 1
            return value, value
        if isinstance(item, (list, _FoxDotFinitePattern)):
            children = list(item)
            if not children or len(children) > 256:
                raise ValueError('PRhythm nested patterns require 1 to 256 items')
            parsed = [parseItem(child, depth + 1) for child in children]
            if len(parsed) == 1:
                return parsed[0]
            offsets = []
            elapsed = 0.0
            for child, span in parsed:
                if isinstance(child, _FoxDotDurationGroup):
                    if elapsed > 0.0:
                        offsets.append(elapsed)
                    offsets.extend(elapsed + float(value) for value in child[1:])
                elif elapsed > 0.0:
                    offsets.append(elapsed)
                elapsed += span
            if elapsed > 4096.0 or any(
                    value > 8.0 or value > elapsed for value in offsets):
                raise ValueError('PRhythm nested offsets must fit the 8-beat delay range')
            return _FoxDotDurationGroup([elapsed] + offsets), elapsed
        raise TypeError(
            'PRhythm supports numbers, nested duration patterns, and (n, k[, start[, dur]]) tuples')

    output = []
    totalBeats = 0.0
    for item in values:
        parsed, span = parseItem(item, 0)
        output.append(parsed)
        totalBeats += span
        if expandedItems[0] > 256 or totalBeats > 4096.0:
            raise ValueError('PRhythm is limited to 256 expanded items and 4096 total beats')
    return _FoxDotFinitePattern(output)

def PStretch(pattern, size):
    values, kind = _pattern_items(pattern, 'PStretch')
    if isinstance(size, bool) or not isinstance(size, int):
        raise TypeError('PStretch target length must be an integer')
    if size < 0:
        raise ValueError('PStretch target length cannot be negative')
    if size > 256:
        raise ValueError('PStretch output is limited to 256 items')
    if size and not values:
        raise ValueError('PStretch cannot stretch an empty pattern')
    return _FoxDotFinitePattern([
        values[index % len(values)] for index in range(size)
    ]) if size else _FoxDotFinitePattern()

def PStutter(pattern, counts=2):
    values, kind = _pattern_items(pattern, 'PStutter')
    if isinstance(counts, _FoxDotFinitePattern):
        repeats = list(counts)
    elif isinstance(counts, (list, tuple)):
        repeats = list(counts)
    else:
        repeats = [counts]
    if not repeats:
        raise ValueError('PStutter repeat counts cannot be empty')
    for repeat_count in repeats:
        if isinstance(repeat_count, bool) or not isinstance(repeat_count, int):
            raise TypeError('PStutter counts must be whole numbers from 0 to 16')
        if not 0 <= repeat_count <= 16:
            raise ValueError('PStutter counts must be whole numbers from 0 to 16')
    if len(repeats) > 256:
        raise ValueError('PStutter repeat-count patterns are limited to 256 items')
    if not values:
        return _FoxDotFinitePattern()
    iterationCount = _FoxDotFinitePattern()._laced_length(values, repeats)
    if iterationCount > 256:
        raise ValueError('PStutter is limited to 256 source/count pattern steps')
    result = []
    for index in range(iterationCount):
        repeat_count = repeats[index % len(repeats)]
        if len(result) + repeat_count > 256:
            raise ValueError('PStutter output is limited to 256 items')
        result.extend([values[index % len(values)]] * repeat_count)
    return _FoxDotFinitePattern(result)

def PShuf(pattern):
    global _dexter_shuffle_counter
    values, kind = _pattern_items(pattern, 'PShuf')
    shuffled = list(values)
    _dexter_shuffle_counter += 1
    state = (int(_dexter_shuffle_seed) +
             _dexter_shuffle_counter * 1013904223) & 0xffffffff
    for item in values:
        encoded = item if isinstance(item, str) else str(item)
        for character in encoded:
            state = ((state ^ ord(character)) * 16777619) & 0xffffffff
    for index in range(len(shuffled) - 1, 0, -1):
        state = (1664525 * state + 1013904223) & 0xffffffff
        target = state % (index + 1)
        shuffled[index], shuffled[target] = shuffled[target], shuffled[index]
    return _FoxDotFinitePattern(shuffled)

class _FoxDotPatternLiteral:
    def __getitem__(self, items):
        if isinstance(items, slice):
            if items.stop is None:
                raise ValueError('P range slices require a finite stop value')
            for bound in (items.start, items.stop, items.step):
                if bound is not None and not isinstance(bound, int):
                    raise ValueError('P range slices require integer bounds and step values')
            start = 0 if items.start is None else items.start
            step = 1 if items.step is None else items.step
            if step == 0:
                raise ValueError('P range slice step cannot be zero')
            values = range(start, items.stop, step)
            if len(values) > 256:
                raise ValueError('P range slices are limited to 256 generated items')
            return _FoxDotFinitePattern(list(values))
        values = list(items) if isinstance(items, tuple) else [items]
        if len(values) > 256:
            raise ValueError('P[...] is limited to 256 literal items')
        return _FoxDotFinitePattern(values)

class _FoxDotChord(tuple):
    def __new__(cls, *notes):
        if len(notes) == 1 and isinstance(notes[0], (list, tuple)):
            notes = tuple(notes[0])
        if not 1 <= len(notes) <= 8:
            raise ValueError('a PGroup chord must contain 1..8 notes')
        for note in notes:
            if isinstance(note, bool) or not isinstance(note, (int, float)) or note != note:
                raise ValueError('PGroup chords accept numeric scale degrees only')
        return tuple.__new__(cls, notes)

class _FoxDotNumericText(str):
    """Text produced from a numeric note; never interpret it as a sample symbol."""
    pass

def PGroup(*notes):
    return _FoxDotChord(*notes)

I = PGroup(0, 2, 4)
II = PGroup(1, 3, 5)
III = PGroup(2, 4, -1)
IV = PGroup(3, 5, 0)
V = PGroup(4, -1, 1)
VI = PGroup(5, 0, 2)
VII = PGroup(-1, 1, 3)
I7 = PGroup(0, 2, 4, 6)
II7 = PGroup(1, 3, 5, 7)
III7 = PGroup(2, 4, -1, 8)
IV7 = PGroup(3, 5, 0, 9)
V7 = PGroup(4, -1, 1, 10)
VI7 = PGroup(5, 0, 2, 11)
VII7 = PGroup(-1, 1, 3, 12)

P = _FoxDotPatternLiteral()

def reverse(pattern):
    return list(reversed(pattern))

def rotate(pattern, amount=1):
    values = list(pattern)
    if not values:
        return values
    amount = int(amount) % len(values)
    return values[-amount:] + values[:-amount] if amount else values

def repeat(pattern, count=2):
    values = list(pattern)
    count = int(count)
    if count < 1 or len(values) * count > 256:
        raise ValueError('repeat must produce between 1 and 256 steps')
    return values * count

def palindrome(pattern):
    values = list(pattern)
    if len(values) <= 1:
        return values
    if len(values) * 2 - 2 > 256:
        raise ValueError('palindrome must produce no more than 256 steps')
    return values + values[-2:0:-1]

def stutter(pattern, count=2):
    values = list(pattern)
    count = int(count)
    if count < 1 or count > 16 or len(values) * count > 256:
        raise ValueError('stutter count must be 1 to 16 and produce no more than 256 steps')
    return [item for item in values for _ in range(count)]

def interleave(*patterns):
    if len(patterns) < 2:
        raise ValueError('interleave requires at least two patterns')
    values = [list(pattern) for pattern in patterns]
    total = sum(len(pattern) for pattern in values)
    if total > 256:
        raise ValueError('interleave must produce no more than 256 steps')
    result = []
    for index in range(max((len(pattern) for pattern in values), default=0)):
        for pattern in values:
            if index < len(pattern):
                result.append(pattern[index])
    return result

def transpose(pattern, interval=1):
    interval = int(interval)
    result = []
    for item in pattern:
        if item is None:
            result.append(None)
        elif isinstance(item, (list, tuple)):
            result.append([int(note) + interval for note in item])
        else:
            result.append(int(item) + interval)
    return result

def euclid(hits, steps, note=60, rotation=0):
    hits = int(hits)
    steps = int(steps)
    note = int(note)
    if steps < 1 or steps > 256 or hits < 0 or hits > steps:
        raise ValueError('euclid requires 0 <= hits <= steps <= 256')
    if not 0 <= note <= 127:
        raise ValueError('euclidean note must be a MIDI pitch from 0 to 127')
    values = []
    accumulator = 0
    for _ in range(steps):
        accumulator += hits
        if accumulator >= steps:
            values.append(note)
            accumulator -= steps
        else:
            values.append(None)
    return rotate(values, rotation)

def _timing_pattern(value, count, name, allowGroups=False,
                    allowSustainGroups=False):
    if count == 0:
        return ([], []) if allowGroups or allowSustainGroups else []
    values = ([value] if allowSustainGroups and isinstance(value, _FoxDotChord)
              else [value] if isinstance(value, (int, float)) else list(value))
    if not values:
        raise ValueError(name + ' pattern cannot be empty')
    result = []
    groupOffsets = []
    sustainGroups = []
    for index in range(count):
        item = values[index % len(values)]
        if allowSustainGroups and isinstance(item, _FoxDotChord):
            group = [float(member) for member in item]
            if not group:
                raise ValueError('sus groups cannot be empty')
            result.append(min(group))
            sustainGroups.append(group)
            groupOffsets.append([])
        elif isinstance(item, _FoxDotDurationGroup):
            if not allowGroups:
                raise TypeError('PRhythm duration groups are supported in dur=, not sus=')
            if not item:
                raise ValueError('PRhythm duration groups cannot be empty')
            base = float(item[0])
            offsets = [float(offset) for offset in item[1:]]
            if (len(offsets) > 255 or
                    any(offset != offset or offset < 0.0 or offset > 8.0 or offset > base
                        for offset in offsets)):
                raise ValueError('PRhythm group offsets must be within the 8-beat delay range and its base duration')
            result.append(base)
            groupOffsets.append(offsets)
        else:
            numeric = float(item)
            result.append(numeric)
            groupOffsets.append([])
            if allowSustainGroups:
                sustainGroups.append([numeric])
    if allowSustainGroups:
        return result, sustainGroups
    return (result, groupOffsets) if allowGroups else result

def _play_notes(notes, step=1.0, duration=None, velocity=100, offset=0.0, degrees=False,
         strum=0.0,
         _octave_control=None, _base_octave=5, _degrees_per_octave=7,
         _attack_control=None, _release_control=None,
         _attack_default=0.01, _release_default=0.04, _time_multipliers=None,
         _allow_repeated_notes=False, _degree_control=None, _root_control=None,
         _write_control_tokens=True, bits=0.0, crush=1.0,
         vibdepth=0.5, slide=0.0, slidefrom=0.0, slidedelay=0.0,
           bend=0.0, benddelay=0.0, pshift=0.0, chop=0.0, spin=0.0,
          cut=1.0, coarse=0.0, formant=-1.0,
          _fx_event=None, _fx_event_mix=0.5):
    global _dexter_length, _dexter_slots, _dexter_default_touched
    global _dexter_note_effect_control_variables, _dexter_bitcrusher_controls
    _dexter_default_touched = True
    noteEventEffects = _normalize_note_event_effects(_fx_event)
    noteEventMixes = _normalize_note_event_mix(_fx_event_mix)
    if isinstance(notes, _DexterPVar):
        notes = notes.expand(step, offset=offset)
    if isinstance(notes, _FoxDotChord):
        notes = [notes]
    elif isinstance(notes, (int, float)):
        notes = [notes]
    if isinstance(notes, str):
        raise ValueError('FoxDot sample strings are not included yet; sample support is deferred')
    notes = list(notes)
    timeMultipliers = [1.0] * len(notes) if _time_multipliers is None else list(_time_multipliers)
    if len(timeMultipliers) != len(notes):
        raise ValueError('internal sample timing map does not match the event slots')
    stepIsVar = isinstance(step, _DexterTimeVar)
    if stepIsVar:
        steps = None
        stepGroupOffsets = [[] for _ in notes]
    else:
        steps, stepGroupOffsets = _timing_pattern(
            step, len(notes), 'dur', allowGroups=True)
    durationSource = duration
    durationIsVar = isinstance(durationSource, _DexterTimeVar)
    sustainGroups = None
    if not durationIsVar and durationSource is not None:
        _, sustainGroups = _timing_pattern(
            durationSource, len(notes), 'sus', allowSustainGroups=True)
    offset = float(offset)
    if offset != offset or offset < 0.0 or offset > 4096.0:
        raise ValueError('offset must be between 0 and 4096 beats')
    if stepIsVar and any(value < 0.1 or value > 4096.0 for value in step.values):
        raise ValueError('dur values must be between 0.1 and 4096 beats')
    if durationIsVar and any(value < 0.02 or value > 4096.0 for value in durationSource.values):
        raise ValueError('sus values must be between 0.02 and 4096 beats')
    if _octave_control is not None and any(value < 0.0 or value > 10.0 for value in _octave_control.values):
        raise ValueError('oct values must be from 0 to 10')
    if _attack_control is not None and any(value < 0.0 or value > 3.0 for value in _attack_control.values):
        raise ValueError('atk values must be from 0 to 3 seconds')
    if _release_control is not None and any(value < 0.0 or value > 3.0 for value in _release_control.values):
        raise ValueError('rel values must be from 0 to 3 seconds')
    vibDepthDefault, vibDepthControl = _note_effect_control(
        vibdepth, 'vibdepth', 0.0, 10.0)
    slideDefault, slideControl = _note_effect_control(
        slide, 'slide', -1.0, 4.0)
    slideFromDefault, slideFromControl = _note_effect_control(
        slidefrom, 'slidefrom', -1.0, 4.0)
    slideDelayDefault, slideDelayControl = _note_effect_control(
        slidedelay, 'slidedelay', 0.0, 1.0)
    bendDefault, bendControl = _note_effect_control(
        bend, 'bend', -1.0, 4.0)
    bendDelayDefault, bendDelayControl = _note_effect_control(
        benddelay, 'benddelay', 0.0, 1.0)
    chopDefault, chopControl = _note_effect_control(
        chop, 'chop', 0.0, 32.0)
    spinDefault, spinControl = _note_effect_control(
        spin, 'spin', 0.0, 40.0)
    cutDefault, cutControl = _note_effect_control(cut, 'cut', 0.0, 1.0)
    coarseDefault, coarseControl = _note_effect_control(
        coarse, 'coarse', 0.0, 32.0)
    formantDefault, formantControl = _note_effect_control(
        formant, 'formant', -1.0, 7.0)
    pshiftDefault, pshiftControl = _note_effect_control(
        pshift, 'pshift', -24.0, 24.0)
    if isinstance(bits, bool) or isinstance(crush, bool):
        raise TypeError('bits and crush require numeric controls, not bool')
    bitsDefault, bitsControl = _event_control(bits, 'bits', 0.0, 24.0)
    crushDefault, crushControl = _event_control(crush, 'crush', 1.0, 128.0)
    if _write_control_tokens:
        _dexter_note_effect_control_variables[0] = tuple(
            control.wire() if isinstance(control, _DexterTimeVar) else '-'
            for control in (vibDepthControl, slideControl, slideFromControl,
                            slideDelayControl, bendControl, bendDelayControl,
                            chopControl, spinControl, cutControl, coarseControl,
                            formantControl, pshiftControl))
        _dexter_bitcrusher_controls[0] = (
            bitsDefault, bitsControl.wire()
            if isinstance(bitsControl, _DexterTimeVar) else '-',
            crushDefault, crushControl.wire()
            if isinstance(crushControl, _DexterTimeVar) else '-')
    strumIsVar = isinstance(strum, _DexterTimeVar)
    if strumIsVar:
        if any(value < 0.0 or value > 1.0 for value in strum.values):
            raise ValueError('strum values must be between 0 and 1 beat')
    else:
        strum = float(strum)
        if strum != strum or not 0.0 <= strum <= 1.0:
            raise ValueError('strum must be between 0 and 1 beat')
    velocityIsVar = isinstance(velocity, _DexterTimeVar)
    if velocityIsVar:
        if any(value < 1.0 or value > 127.0 for value in velocity.values):
            raise ValueError('velocity values must be from 1 to 127')
    else:
        velocity = int(velocity)
        if not 1 <= velocity <= 127:
            raise ValueError('velocity must be 1..127')
    if _dexter_slots + len(notes) > 256:
        raise ValueError('a pattern is limited to 256 step slots')
    starts = []
    stepValues = []
    sustainGroupValues = []
    start = offset
    for i in range(len(notes)):
        multiplier = float(timeMultipliers[i])
        if multiplier != multiplier or not 0.0 < multiplier <= 1.0:
            raise ValueError('internal sample timing subdivisions must be in (0, 1]')
        baseStepValue = step.at(start) if stepIsVar else steps[i]
        stepValue = baseStepValue * multiplier
        stepGroupOffsets[i] = [
            delayOffset * multiplier for delayOffset in stepGroupOffsets[i]]
        if durationSource is None:
            durationValue = stepValue
            sustainValues = [durationValue]
        elif durationIsVar:
            durationValue = durationSource.at(start)
            sustainValues = [durationValue]
        else:
            sustainValues = sustainGroups[i]
        if stepValue != stepValue or stepValue < 0.001 or stepValue > 4096.0:
            raise ValueError('subdivided dur values must be between 0.001 and 4096 beats')
        if any(value != value or value in (float('inf'), float('-inf')) or
               value < 0.02 for value in sustainValues):
            raise ValueError('each sus value must be finite and at least 0.02 beats')
        starts.append(start)
        stepValues.append(stepValue)
        sustainGroupValues.append(sustainValues)
        start += stepValue
    totalBeats = sum(stepValues)
    if offset + totalBeats > 4096.0:
        raise ValueError('offset and pattern length must fit within 4096 beats')
    polyphonyLength = max(_dexter_length, offset + totalBeats)
    maxSustain = min(4096.0, polyphonyLength * 8.0)
    if any(value > maxSustain + 1e-9
           for group in sustainGroupValues for value in group):
        raise ValueError('sus cannot exceed 8 cycles of the pattern or 4096 beats')
    additions = []
    for i, item in enumerate(notes):
        start = starts[i]
        noteVelocity = int(round(velocity.at(start))) if velocityIsVar else velocity
        if not 1 <= noteVelocity <= 127:
            raise ValueError('velocity values must be from 1 to 127')
        if item is None:
            continue
        chord = _pzip_numeric_leaves(item)
        if not chord:
            continue
        if _degree_control is not None:
            degree = (int(round(_degree_control.at(start))) +
                      (_base_octave - 5) * _degrees_per_octave)
            if len(chord) > 1:
                anchor = int(chord[0])
                chord = [degree + (int(note) - anchor) for note in chord]
            else:
                chord = [degree]
        if len(chord) > 8:
            raise ValueError('a chord can contain at most 8 notes')
        strumValue = strum.at(start) if strumIsVar else strum
        offsets = [0.0] + stepGroupOffsets[i]
        sustainValues = sustainGroupValues[i]
        groupCount = max(len(chord), len(offsets), len(sustainValues))
        for groupIndex in range(groupCount):
            chordIndex = groupIndex % len(chord)
            note = chord[chordIndex]
            note = int(note)
            if _octave_control is not None:
                octave = int(round(_octave_control.at(start)))
                note += (octave - _base_octave) * _degrees_per_octave
            if degrees:
                octave, degree = divmod(note, len(_dexter_scale))
                rootControl = (_root_control if _root_control is not None
                               else _dexter_root_control)
                rootMidi = (int(round(rootControl.at(start)))
                            if rootControl is not None else _dexter_root)
                note = rootMidi + octave * 12 + _dexter_scale[degree]
            if not 0 <= note <= 127:
                raise ValueError('notes must resolve to MIDI pitches 0..127')
            attackValue = _attack_control.at(start) if _attack_control is not None else float(_attack_default)
            releaseValue = _release_control.at(start) if _release_control is not None else float(_release_default)
            if attackValue != attackValue or not 0.0 <= attackValue <= 3.0:
                raise ValueError('atk must be between 0 and 3 seconds')
            if releaseValue != releaseValue or not 0.0 <= releaseValue <= 3.0:
                raise ValueError('rel must be between 0 and 3 seconds')
            groupOffset = offsets[groupIndex % len(offsets)]
            sustainValue = sustainValues[groupIndex % len(sustainValues)]
            vibDepthValue = _note_effect_value(
                vibDepthDefault, vibDepthControl, start, i)
            slideValue = _note_effect_value(slideDefault, slideControl, start, i)
            slideFromValue = _note_effect_value(
                slideFromDefault, slideFromControl, start, i)
            slideDelayValue = _note_effect_value(
                slideDelayDefault, slideDelayControl, start, i)
            bendValue = _note_effect_value(bendDefault, bendControl, start, i)
            bendDelayValue = _note_effect_value(
                bendDelayDefault, bendDelayControl, start, i)
            chopValue = _note_effect_value(chopDefault, chopControl, start, i)
            spinValue = _note_effect_value(spinDefault, spinControl, start, i)
            coarseValue = _note_effect_value(
                coarseDefault, coarseControl, start, i)
            formantValue = _note_effect_value(
                formantDefault, formantControl, start, i)
            pshiftValue = _note_effect_value(
                pshiftDefault, pshiftControl, start, i)
            eventEffectChain = (
                noteEventEffects[i % len(noteEventEffects)]
                if noteEventEffects else ())
            eventEffectMix = noteEventMixes[i % len(noteEventMixes)]
            eventEffectIndices = list(eventEffectChain)
            eventEffectControls = []
            for eventEffectIndex in eventEffectIndices:
                eventEffectName = _dexter_user_synth_names[eventEffectIndex]
                eventEffectValues, _ = _player_effect_control_values(
                    eventEffectName, {})
                eventEffectValues = list(eventEffectValues)
                mixControl = 0
                for effectControlSpec in _PLAYER_EFFECT_SPECS.get(
                        eventEffectName, ()):
                    if effectControlSpec[0] == 'fx_mix':
                        mixControl = effectControlSpec[1]
                        break
                eventEffectValues[mixControl] = eventEffectMix
                eventEffectControls.append(eventEffectValues)
            defaultEventEffectControls = [
                 0.0, 0.5, 1.0, 0.5, 0.5, 0.0, 1.0]
            firstEventEffectIndex = (
                eventEffectIndices[0] if eventEffectIndices else -1)
            firstEventEffectValues = (
                eventEffectControls[0] if eventEffectControls else
                defaultEventEffectControls)
            secondEventEffectIndex = (
                eventEffectIndices[1] if len(eventEffectIndices) > 1 else -1)
            secondEventEffectValues = (
                eventEffectControls[1] if len(eventEffectControls) > 1 else
                defaultEventEffectControls)
            additions.append((start, sustainValue, note, noteVelocity,
                              attackValue, releaseValue,
                              strumValue * chordIndex + groupOffset,
                              bool(_allow_repeated_notes or
                                   stepGroupOffsets[i] or
                                   len(sustainValues) > 1),
                              i, chordIndex, vibDepthValue, slideValue,
                              slideFromValue, slideDelayValue, bendValue,
                                bendDelayValue, chopValue, spinValue,
                                _note_effect_value(cutDefault, cutControl,
                                                   start, i),
                                 coarseValue, formantValue, pshiftValue,
                                  firstEventEffectIndex,
                                  *firstEventEffectValues,
                                  len(eventEffectIndices),
                                  secondEventEffectIndex,
                                  *secondEventEffectValues))
    if len(_dexter_events) + len(additions) > 256:
        raise ValueError('a pattern is limited to 256 note events')
    candidate = _dexter_events + additions
    boundaries = []
    active = 0
    for event in candidate:
        durationValue = event[1]
        fullCycles = int(durationValue // polyphonyLength)
        active += fullCycles
        if active > 8:
            raise ValueError('pattern exceeds 8-note polyphony across overlapping sustains')
        remainder = durationValue - fullCycles * polyphonyLength
        if remainder <= 1e-9:
            continue
        startBeat = (event[0] + event[6]) % polyphonyLength
        endBeat = startBeat + remainder
        if endBeat <= polyphonyLength:
            boundaries.extend(((startBeat, 1), (endBeat, -1)))
        else:
            boundaries.extend(((0.0, 1), (endBeat - polyphonyLength, -1),
                               (startBeat, 1), (polyphonyLength, -1)))
    for beat, delta in sorted(boundaries, key=lambda item: (item[0], item[1])):
        active += delta
        if active > 8:
            raise ValueError('pattern exceeds 8-note polyphony near beat ' + str(round(beat, 3)))
    _dexter_events.extend(additions)
    _dexter_slots += len(notes)
    _dexter_length = max(_dexter_length, offset + totalBeats)
class _DexterMouseControl:
    def __init__(self, axis):
        self.axis = axis

def MouseX():
    return _DexterMouseControl('x')

def MouseY():
    return _DexterMouseControl('y')

class _DexterTimeVar:
    def __init__(self, values, durations, linear=False):
        self.values = [float(value) for value in (values if isinstance(values, (list, tuple)) else [values])]
        self.durations = [float(value) for value in (durations if isinstance(durations, (list, tuple)) else [durations])]
        if not self.values or len(self.values) > 8:
            raise ValueError('var/linvar supports 1..8 values')
        if len(self.durations) == 1 and len(self.values) > 1:
            self.durations = self.durations * len(self.values)
        if len(self.durations) != len(self.values):
            raise ValueError('var/linvar durations must be one value or match the values')
        if any(value != value or value <= 0.0 or value > 4096.0 for value in self.durations):
            raise ValueError('var/linvar durations must be between 0 and 4096 beats')
        if any(value != value for value in self.values):
            raise ValueError('var/linvar values must be finite numbers')
        self.linear = bool(linear)

    def wire(self):
        mode = 'l' if self.linear else 'v'
        token = mode + ':' + ','.join(str(value) for value in self.values) + ':' + ','.join(str(value) for value in self.durations)
        if len(token) > 256:
            raise ValueError('var/linvar control data exceeds the supported size')
        return token

    def at(self, beat):
        cycle = sum(self.durations)
        position = max(0.0, float(beat)) % cycle
        for index, duration in enumerate(self.durations):
            if position < duration or index + 1 == len(self.durations):
                if not self.linear or len(self.values) == 1:
                    return self.values[index]
                progress = position / duration
                following = self.values[(index + 1) % len(self.values)]
                return self.values[index] + (following - self.values[index]) * progress
            position -= duration
        return self.values[-1]

def var(values, durations=4.0):
    return _DexterTimeVar(values, durations, False)

def linvar(values, durations=4.0):
    return _DexterTimeVar(values, durations, True)

class _DexterRiser(_DexterTimeVar):
    """A bounded one-shot linear control ramp that holds its final value."""
    def __init__(self, duration=32.0, start=0.0, end=1.0):
        for value, label in ((duration, 'duration'), (start, 'start'), (end, 'end')):
            if isinstance(value, bool) or not isinstance(value, (int, float)):
                raise TypeError('riser ' + label + ' must be a finite number')
        try:
            duration, start, end = float(duration), float(start), float(end)
        except (OverflowError, ValueError):
            raise ValueError('riser values must be finite numbers')
        if duration != duration or not 0.001 <= duration <= 4096.0:
            raise ValueError('riser duration must be between 0.001 and 4096 beats')
        if any(value != value or abs(value) > 1000000.0 for value in (start, end)):
            raise ValueError('riser values must be finite and within +/-1000000')
        _DexterTimeVar.__init__(self, [start, end], [duration], True)
        self.riseDuration = duration

    def wire(self):
        token = 'r:' + str(self.values[0]) + ',' + str(self.values[1]) + ':' + str(self.riseDuration)
        if len(token) > 256:
            raise ValueError('riser control data exceeds the supported size')
        return token

    def at(self, beat):
        position = max(0.0, float(beat))
        progress = min(position / self.riseDuration, 1.0)
        return self.values[0] + (self.values[1] - self.values[0]) * progress

def riser(duration=32.0, start=0.0, end=1.0):
    """Limut-inspired one-shot ramp; after duration beats it holds at end."""
    return _DexterRiser(duration, start, end)

def drop(on_beats=30.0, off_beats=2.0, high=1.0, low=0.0):
    """Repeat a Limut-style high/low step pattern, e.g. drop(30, 2)."""
    raw_values = (on_beats, off_beats, high, low)
    names = ('on_beats', 'off_beats', 'high', 'low')
    values = []
    for raw, label in zip(raw_values, names):
        if isinstance(raw, bool) or not isinstance(raw, (int, float)):
            raise TypeError('drop ' + label + ' must be a finite number')
        try:
            value = float(raw)
        except (OverflowError, ValueError):
            raise ValueError('drop values must be finite numbers')
        if value != value or value in (float('inf'), float('-inf')):
            raise ValueError('drop values must be finite numbers')
        values.append(value)
    on_beats, off_beats, high, low = values
    if not 0.001 <= on_beats <= 4096.0 or not 0.001 <= off_beats <= 4096.0:
        raise ValueError('drop on/off durations must be between 0.001 and 4096 beats')
    if any(abs(value) > 1000000.0 for value in (high, low)):
        raise ValueError('drop levels must be within +/-1000000')
    return _DexterTimeVar([high, low], [on_beats, off_beats], False)

class _DexterWow(_DexterTimeVar):
    """Seeded Limut-style smooth noise in a bounded control range."""
    def __init__(self, low, high, period, seed):
        _DexterTimeVar.__init__(self, [low, high], [period, period], False)
        self.wowPeriod = period
        self.wowSeed = seed

    def wire(self):
        token = ('w:' + str(self.values[0]) + ',' + str(self.values[1]) + ':' +
                 str(self.wowPeriod) + ':' + str(self.wowSeed))
        if len(token) > 256:
            raise ValueError('wow control data exceeds the supported size')
        return token

    def _hash(self, value):
        value = (value + 213.43254) ** 2
        return ((value ** 4) % 951.135664) / 951.135664

    def _bnoise(self, value):
        integer = int(value)
        fraction = value - integer
        key = self._hash(integer)
        return (fraction * (fraction - 1.0) *
                ((16.0 * key - 4.0) * fraction * (fraction - 1.0) - 1.0))

    def at(self, beat):
        value = max(0.0, float(beat)) + self.wowSeed
        noise = (self._bnoise(value / self.wowPeriod) * 2.0 +
                 (1.0 - self._bnoise(value * 2.3 / self.wowPeriod))) / 3.0
        return self.values[0] + (self.values[1] - self.values[0]) * noise

def wow(amount=0.3, period=2.0, seed=0, center=0.0):
    """Deterministic Limut-style smooth noise; seed defaults to repeatable zero."""
    for raw, label in ((amount, 'amount'), (period, 'period'), (center, 'center')):
        if isinstance(raw, bool) or not isinstance(raw, (int, float)):
            raise TypeError('wow ' + label + ' must be a finite number')
    try:
        amount, period, center = float(amount), float(period), float(center)
    except (OverflowError, ValueError):
        raise ValueError('wow values must be finite numbers')
    if any(value != value or value in (float('inf'), float('-inf'))
           for value in (amount, period, center)):
        raise ValueError('wow values must be finite numbers')
    if not 0.0 <= amount <= 1000000.0:
        raise ValueError('wow amount must be between 0 and 1000000')
    if not 0.125 <= period <= 4096.0:
        raise ValueError('wow period must be between 0.125 and 4096 beats')
    if abs(center) + amount > 1000000.0:
        raise ValueError('wow output must stay within +/-1000000')
    if isinstance(seed, bool) or not isinstance(seed, int):
        raise TypeError('wow seed must be a bounded integer')
    if abs(seed) > 2147483647:
        raise ValueError('wow seed must be within +/-2147483647')
    return _DexterWow(center - amount, center + amount, period, seed)

def tg(step_beats=0.125, high=1.0, low=0.0):
    """Limut-style alternating trigger gate; each state lasts step_beats."""
    raw_values = (step_beats, high, low)
    names = ('step_beats', 'high', 'low')
    values = []
    for raw, label in zip(raw_values, names):
        if isinstance(raw, bool) or not isinstance(raw, (int, float)):
            raise TypeError('tg ' + label + ' must be a finite number')
        try:
            value = float(raw)
        except (OverflowError, ValueError):
            raise ValueError('tg values must be finite numbers')
        if value != value or value in (float('inf'), float('-inf')):
            raise ValueError('tg values must be finite numbers')
        values.append(value)
    step_beats, high, low = values
    if not 0.015625 <= step_beats <= 4096.0:
        raise ValueError('tg step_beats must be between 1/64 and 4096 beats')
    if abs(high) > 1000000.0 or abs(low) > 1000000.0:
        raise ValueError('tg levels must be within +/-1000000')
    return _DexterTimeVar([high, low], [step_beats, step_beats], False)

class _DexterPVar:
    """A finite sequence of whole patterns selected over explicit beat spans."""
    def __init__(self, patterns, dur=4.0):
        if not isinstance(patterns, (list, tuple, _FoxDotFinitePattern)):
            raise TypeError('Pvar expects a finite list of whole patterns')
        if not 1 <= len(patterns) <= 8:
            raise ValueError('Pvar supports 1 to 8 phrase states')
        normalized = []
        for phrase in patterns:
            if isinstance(phrase, (int, float)) and not isinstance(phrase, bool):
                phrase = [phrase]
            normalized.append(phrase)
        self.patterns, self.kind = _compatible_pattern_sequences(
            normalized, 'Pvar')
        rawDurations = (list(dur) if isinstance(
            dur, (list, tuple, _FoxDotFinitePattern)) else [dur])
        if not rawDurations or len(rawDurations) not in (1, len(self.patterns)):
            raise ValueError('Pvar durations must be one value or match the phrase count')
        if len(rawDurations) == 1 and len(self.patterns) > 1:
            rawDurations *= len(self.patterns)
        self.durations = []
        for value in rawDurations:
            if isinstance(value, bool) or not isinstance(value, (int, float)):
                raise TypeError('Pvar durations must be finite beat values')
            value = float(value)
            if value != value or not 0.001 <= value <= 4096.0:
                raise ValueError('Pvar durations must be between 0.001 and 4096 beats')
            self.durations.append(value)
        if sum(self.durations) > 4096.0:
            raise ValueError('Pvar phrase cycle cannot exceed 4096 beats')

    def expand(self, step, offset=0.0):
        offset = float(offset)
        if offset != offset or offset < 0.0 or offset > 4096.0:
            raise ValueError('Pvar offset must be between 0 and 4096 beats')
        if isinstance(step, _DexterTimeVar):
            if any(value < 0.1 or value > 4096.0 for value in step.values):
                raise ValueError('Pvar var/linvar dur values must be between 0.1 and 4096 beats')
            stepCycle = sum(step.durations)
            phraseCycle = sum(self.durations)
            cycleCount = phraseCycle / stepCycle
            if abs(cycleCount - round(cycleCount)) > 1e-8 * max(1.0, cycleCount):
                raise ValueError(
                    'Pvar cycle must be a whole number of var/linvar dur cycles')
            stepValues = None
        elif isinstance(step, bool):
            raise TypeError('Pvar dur must be a number or finite numeric pattern')
        elif isinstance(step, (int, float)):
            stepValues = [float(step)]
        elif isinstance(step, (list, tuple, _FoxDotFinitePattern)):
            stepValues = list(step)
        else:
            raise TypeError('Pvar dur must be a number or finite numeric pattern')
        if stepValues is not None and (not stepValues or len(stepValues) > 256):
            raise ValueError('Pvar dur patterns are limited to 1..256 values')
        if stepValues is not None:
            normalizedStepValues = []
            for value in stepValues:
                if isinstance(value, _FoxDotDurationGroup):
                    if not value:
                        raise ValueError('Pvar dur groups cannot be empty')
                    base = value[0]
                    offsets = value[1:]
                    if (isinstance(base, bool) or
                            not isinstance(base, (int, float))):
                        raise TypeError('Pvar grouped dur bases must be numeric')
                    base = float(base)
                    if base != base or not 0.001 <= base <= 4096.0:
                        raise ValueError(
                            'Pvar dur values must be between 0.001 and 4096 beats')
                    if len(offsets) > 255:
                        raise ValueError(
                            'Pvar dur groups are limited to 256 note events')
                    for groupOffset in offsets:
                        if (isinstance(groupOffset, bool) or
                                not isinstance(groupOffset, (int, float))):
                            raise TypeError(
                                'Pvar grouped dur offsets must be numeric')
                        groupOffset = float(groupOffset)
                        if (groupOffset != groupOffset or
                                groupOffset < 0.0 or groupOffset > 8.0 or
                                groupOffset > base):
                            raise ValueError(
                                'Pvar grouped dur offsets must be within 8 beats and the base duration')
                    value = base
                else:
                    if isinstance(value, bool) or not isinstance(value, (int, float)):
                        raise TypeError('Pvar dur pattern values must be numeric or PRhythm groups')
                    value = float(value)
                if value != value or not 0.001 <= value <= 4096.0:
                    raise ValueError('Pvar dur values must be between 0.001 and 4096 beats')
                normalizedStepValues.append(value)
            stepValues = normalizedStepValues
        result = []
        stepIndex = 0
        totalElapsed = 0.0
        for phrase, duration in zip(self.patterns, self.durations):
            elapsed = 0.0
            phraseIndex = 0
            while elapsed < duration - 1e-9 * max(1.0, duration):
                tolerance = 1e-8 * max(1.0, duration)
                stepValue = (step.at(offset + totalElapsed)
                             if stepValues is None else
                             stepValues[stepIndex % len(stepValues)])
                nextElapsed = elapsed + stepValue
                if nextElapsed > duration + tolerance:
                    raise ValueError(
                        'Pvar phrase spans must align with the repeated dur pattern')
                if len(result) >= 256:
                    raise ValueError('Pvar expansion is limited to 256 note slots per player')
                result.append(phrase[phraseIndex % len(phrase)])
                elapsed = min(nextElapsed, duration)
                totalElapsed += stepValue
                phraseIndex += 1
                stepIndex += 1
            if abs(elapsed - duration) > 1e-8 * max(1.0, duration):
                raise ValueError(
                    'Pvar phrase spans must end on a note-duration boundary')
        if stepValues is not None and stepIndex % len(stepValues):
            raise ValueError(
                'Pvar cycle must finish at the start of the repeated dur pattern')
        return _FoxDotFinitePattern(result)

def Pvar(patterns, dur=4.0):
    """Switch between finite note or sample phrases after bounded beat spans."""
    return _DexterPVar(patterns, dur)

def _time_unit_number(value, factor, name):
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        raise TypeError(name + ' expects finite numeric values')
    try:
        number = float(value)
    except (OverflowError, ValueError):
        raise ValueError(name + ' values must be finite')
    if (number != number or number in (float('inf'), float('-inf')) or
            abs(number) > 1000000.0):
        raise ValueError(name + ' values must be finite and within +/-1000000')
    converted = number * factor
    if (converted != converted or
            converted in (float('inf'), float('-inf')) or
            abs(converted) > 4096.0):
        raise ValueError(name + ' conversion must stay within +/-4096 beats')
    return converted

def _time_unit_transform(value, factor, name):
    budget = [0]
    def convert(item, depth):
        if depth > 16:
            raise ValueError(name + ' patterns are limited to 16 nested levels')
        if isinstance(item, _DexterWow):
            low = convert(item.values[0], depth + 1)
            high = convert(item.values[1], depth + 1)
            return _DexterWow(low, high, item.wowPeriod, item.wowSeed)
        if isinstance(item, _DexterRiser):
            start = convert(item.values[0], depth + 1)
            end = convert(item.values[1], depth + 1)
            return _DexterRiser(item.riseDuration, start, end)
        if isinstance(item, _DexterTimeVar):
            values = [convert(number, depth + 1) for number in item.values]
            return _DexterTimeVar(values, item.durations, item.linear)
        if isinstance(item, _FoxDotDurationGroup):
            if len(item) > 256:
                raise ValueError(name + ' duration groups are limited to 256 items')
            return _FoxDotDurationGroup(
                [convert(number, depth + 1) for number in item])
        if isinstance(item, _FoxDotChord):
            raise TypeError(name + ' does not accept chord groups as durations')
        if isinstance(item, (list, tuple, _FoxDotFinitePattern)):
            if len(item) > 256:
                raise ValueError(name + ' patterns are limited to 256 items')
            result = []
            for child in item:
                result.append(convert(child, depth + 1))
            if isinstance(item, _FoxDotFinitePattern):
                return _FoxDotFinitePattern(result)
            return tuple(result) if isinstance(item, tuple) else result
        budget[0] += 1
        if budget[0] > 256:
            raise ValueError(name + ' is limited to 256 total pattern values')
        return _time_unit_number(item, factor, name)
    return convert(value, 0)

def beats(value):
    """Mark a scalar, finite pattern, or var/linvar as beat-based."""
    return _time_unit_transform(value, 1.0, 'beats')

def seconds(value, bpm=None):
    """Convert seconds to beats at a fixed BPM; use bpm= explicitly with a variable Clock."""
    if bpm is None:
        if _dexter_bpm_control is not None:
            raise ValueError(
                'seconds requires bpm= when Clock.bpm is time-varying')
        bpm = _dexter_bpm
    if isinstance(bpm, bool) or not isinstance(bpm, (int, float)):
        raise TypeError('seconds bpm must be a fixed finite number')
    try:
        bpm = float(bpm)
    except (OverflowError, ValueError):
        raise ValueError('seconds bpm must be finite')
    if (bpm != bpm or bpm in (float('inf'), float('-inf')) or
            not 0.001 <= bpm <= 1000000.0):
        raise ValueError('seconds bpm must be between 0.001 and 1000000')
    return _time_unit_transform(value, bpm / 60.0, 'seconds')

def bars(value, beats_per_bar=4.0):
    """Convert bars to beats; the embedded Clock uses fixed 4/4 by default."""
    if isinstance(beats_per_bar, bool) or not isinstance(beats_per_bar, (int, float)):
        raise TypeError('bars beats_per_bar must be a finite number')
    try:
        beats_per_bar = float(beats_per_bar)
    except (OverflowError, ValueError):
        raise ValueError('bars beats_per_bar must be finite')
    if (beats_per_bar != beats_per_bar or
            beats_per_bar in (float('inf'), float('-inf')) or
            not 0.25 <= beats_per_bar <= 64.0):
        raise ValueError('bars beats_per_bar must be between 0.25 and 64')
    return _time_unit_transform(value, beats_per_bar, 'bars')

def _normalize_root_control(value):
    if not isinstance(value, _DexterTimeVar):
        return (None, None) if value is None else (_root_midi(value), None)
    values = value.values
    if any(not float(item).is_integer() for item in values):
        raise ValueError('root var/linvar endpoints must be whole pitch classes or MIDI notes')
    if all(0.0 <= item <= 11.0 for item in values):
        midiValues = [60 + int(item) for item in values]
    elif all(12.0 <= item <= 127.0 for item in values):
        midiValues = [int(item) for item in values]
    else:
        raise ValueError(
            'root var/linvar must use pitch classes 0..11 or MIDI notes 12..127')
    control = _DexterTimeVar(midiValues, value.durations, value.linear)
    return midiValues[0], control

def _control_value(value, name, lower, upper):
    if isinstance(value, _DexterTimeVar):
        if any(item < lower or item > upper for item in value.values):
            raise ValueError(name + ' time-var values are outside the supported range')
        return value.values[0], value.wire()
    result = float(value)
    if result != result or result < lower or result > upper:
        raise ValueError(name + ' is outside the supported range')
    return result, '-'

def _event_control(value, name, lower, upper):
    if isinstance(value, _DexterTimeVar):
        if any(item < lower or item > upper for item in value.values):
            raise ValueError(name + ' time-var values are outside the supported range')
        return value.values[0], value
    result = float(value)
    if result != result or result < lower or result > upper:
        raise ValueError(name + ' is outside the supported range')
    return result, None

class _FoxDotNoteEffectPattern:
    def __init__(self, values):
        self.values = tuple(values)

    def at_event(self, index):
        return self.values[index % len(self.values)]

def _note_effect_control(value, name, lower, upper):
    if isinstance(value, _DexterRiser):
        raise TypeError(name + ' note effects do not accept riser; use var/linvar')
    if isinstance(value, bool):
        raise TypeError(name + ' requires a number or var/linvar, not bool')
    if isinstance(value, _FoxDotNoteEffectPattern):
        return value.values[0], value
    if isinstance(value, _FoxDotFinitePattern):
        if not value or len(value) > 256:
            raise ValueError(name + ' P pattern must contain 1 to 256 values')
        values = []
        for item in value:
            if isinstance(item, bool) or isinstance(item, (list, tuple,
                                                          _FoxDotChord,
                                                          _FoxDotFinitePattern)):
                raise TypeError(name + ' P pattern values must be flat numbers')
            number = float(item)
            if number != number or not lower <= number <= upper:
                raise ValueError(name + ' P pattern values are outside the supported range')
            values.append(number)
        pattern = _FoxDotNoteEffectPattern(values)
        return values[0], pattern
    return _event_control(value, name, lower, upper)

def _note_effect_value(default, control, beat, eventIndex):
    if control is None:
        return default
    if isinstance(control, _DexterTimeVar):
        return control.at(beat)
    if isinstance(control, _FoxDotNoteEffectPattern):
        return control.at_event(eventIndex)
    return default

def _player_effect_control(value, name):
    if isinstance(value, bool):
        raise TypeError(name + ' requires a number or var/linvar, not bool')
    return _event_control(value, name, 0.0, 4.0)

def _note_delay_control(value):
    if isinstance(value, _FoxDotFinitePattern):
        if not value or len(value) > 256:
            raise ValueError('delay pattern must contain 1 to 256 offsets')
        offsets = [float(item) for item in value]
        if any(item != item or item < 0.0 or item > 8.0 for item in offsets):
            raise ValueError('delay pattern offsets must be between 0 and 8 beats')
        return offsets[0], _FoxDotFinitePattern(offsets)
    return _event_control(value, 'delay', 0.0, 8.0)

def _sardine_span(value):
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        raise TypeError('span must be a finite number from 0.125 to 8')
    try:
        span = float(value)
    except (OverflowError, ValueError):
        raise ValueError('span must be finite')
    if span != span or span in (float('inf'), float('-inf')) or \
            not 0.125 <= span <= 8.0:
        raise ValueError('span must be from 0.125 to 8')
    return span

def _sardine_until(value):
    if value is None:
        return 0
    if isinstance(value, bool) or not isinstance(value, int):
        raise TypeError('until must be a whole number of cycles from 1 to 256')
    if not 1 <= value <= 256:
        raise ValueError('until must be from 1 to 256 cycles')
    return value

def _sardine_chance(value):
    presets = {
        'always': 1.0,
        'almostalways': 0.9,
        'often': 0.75,
        'sometimes': 0.5,
        'rarely': 0.25,
        'almostnever': 0.1,
        'never': 0.0,
    }
    if value is None:
        return 1.0, 0
    if isinstance(value, str):
        key = value.strip().lower()
        if key not in presets:
            raise ValueError(
                'chance must be a Sardine preset or a probability from 0 to 1')
        probability = presets[key]
    else:
        if isinstance(value, bool) or not isinstance(value, (int, float)):
            raise TypeError('chance must be a preset name or a number from 0 to 1')
        probability = float(value)
        if (probability != probability or
                probability in (float('inf'), float('-inf')) or
                not 0.0 <= probability <= 1.0):
            raise ValueError('chance probability must be from 0 to 1')
    seed = (_random_pattern_seed(None, 'chance')
            if 0.0 < probability < 1.0 else 0)
    return probability, seed

def _sardine_bar_gate(loaf, on):
    if loaf is None and on is None:
        return 0, 0
    if loaf is None:
        # Sardine's on-only form repeats on every Nth bar. Upstream uses
        # the first tuple item as N when a tuple is supplied without loaf.
        values = on if isinstance(on, (tuple, list)) else (on,)
        if not values:
            raise ValueError('on must contain at least one bar number')
        period = values[0]
        if isinstance(period, bool) or not isinstance(period, int):
            raise TypeError('on without loaf must be a whole-number period')
        if not 1 <= period <= 32:
            raise ValueError('on without loaf must be from 1 to 32 bars')
        return period, 1
    if isinstance(loaf, bool) or not isinstance(loaf, int):
        raise TypeError('loaf must be a whole number of bars')
    if not 1 <= loaf <= 32:
        raise ValueError('loaf must be from 1 to 32 bars')
    if on is None:
        return loaf, (1 << loaf) - 1
    values = on if isinstance(on, (tuple, list)) else (on,)
    if not values or len(values) > 32:
        raise ValueError('on must select 1 to 32 bars')
    mask = 0
    for bar in values:
        if isinstance(bar, bool) or not isinstance(bar, int):
            raise TypeError('on bar positions must be whole numbers')
        if not 1 <= bar <= loaf:
            raise ValueError('on bar positions must be within the loaf')
        mask |= 1 << (bar - 1)
    return loaf, mask

class PlayerPattern:
    def __init__(self, notes, step=1.0, duration=None, velocity=100,
                 offset=0.0, degrees=False, synth='sine', amp=1.0, pan=0.0,
                 cutoff=20000.0, echo=0.0, delay=0.0, scaleName=None,
                 atk=0.01, rel=0.04, octaveControl=None, baseOctave=5, degreesPerOctave=7,
                 reverb='freeverb', room=0.0, mix=0.1, damp=0.5, revtime=3.0, spread=15.0,
                   lpf=0.0, lpr=1.0, hpf=0.0, hpr=1.0, bpf=0.0, bpr=1.0, decay=1.0, delaytime=None, echomix=0.35, feedback=None, root=None, strum=0.0, synthRate=None, bpnoise=0.0, swell=0.0,
                    timeMultipliers=None, allowRepeatedNotes=False,
                      shape=0.0, drive=0.0, chop=0.0, spin=0.0,
                      coarse=0.0, formant=-1.0,
                      vib=0.0, depth=None,
                      vibdepth=None, slide=0.0, slidefrom=0.0,
                      slidedelay=0.0, bend=0.0, benddelay=0.0,
                       effect=None, fx_event=None, fx_event_mix=0.5,
                       span=1.0, until=None, chance=None,
                       loaf=None, on=None, **effectControls):
        self.notes = notes
        self.step = step
        self.spanFactor = _sardine_span(span)
        self.untilCycles = _sardine_until(until)
        self.chanceProbability, self.chanceSeed = _sardine_chance(chance)
        self.barLoaf, self.barOnMask = _sardine_bar_gate(loaf, on)
        self.timeMultipliers = timeMultipliers
        self.allowRepeatedNotes = bool(allowRepeatedNotes)
        self.duration = duration
        self.velocity = velocity
        self.offset = offset
        self.degrees = degrees
        self.rootMidi, self.rootControl = _normalize_root_control(root)
        if synth not in _DEXTER_BUILTIN_SYNTHS and \
                synth not in _NEW_SYNTHS and \
                synth not in _dexter_user_synth_names:
            raise ValueError('Unknown embedded synth: ' + str(synth))
        self.synth = synth
        pshift = effectControls.pop('pshift', 0.0)
        bits = effectControls.pop('bits', 0.0)
        crush = effectControls.pop('crush', 1.0)
        self.pshift, self.pshiftControl = _note_effect_control(
            pshift, 'pshift', -24.0, 24.0)
        self.cut, self.cutControl = _note_effect_control(
            effectControls.pop('cut', 1.0), 'cut', 0.0, 1.0)
        self.coarse, self.coarseControl = _note_effect_control(
            coarse, 'coarse', 0.0, 32.0)
        self.formant, self.formantControl = _note_effect_control(
            formant, 'formant', -1.0, 7.0)
        effectChain = effectControls.pop('effects', None)
        self.playerEffects = _player_effect_chain(effect, effectChain, effectControls)
        self.fxEvent = fx_event
        self.fxEventMix = fx_event_mix
        _normalize_note_event_effects(self.fxEvent)
        _normalize_note_event_mix(self.fxEventMix)
        self.playerEffectUserIndex = (
            self.playerEffects[0][0] if self.playerEffects else -1)
        self.synthControls = (0.0, 0.5, 1.0, 0.5, 0.5, 0.0, 1.0)
        if effectControls:
            raise TypeError('Unsupported player control: ' +
                            str(list(effectControls)[0]))
        self.playerEffectControlValues = (
            self.playerEffects[0][1] if self.playerEffects else
            (0.0, 0.5, 1.0, 0.5, 0.5, 0.0, 1.0))
        self.effectControlVariables = (
            self.playerEffects[0][2] if self.playerEffects else
            ('-', '-', '-', '-', '-', '-', '-'))
        if isinstance(vib, bool) or isinstance(vib, _DexterTimeVar):
            raise TypeError('vib requires a scalar rate from 0 to 100')
        self.vibRate = float(vib)
        if self.vibRate != self.vibRate or not 0.0 <= self.vibRate <= 100.0:
            raise ValueError('vib must be between 0 and 100')
        if depth is not None and vibdepth is not None:
            raise ValueError('use depth or vibdepth, not both')
        depthValue = (vibdepth if vibdepth is not None else depth)
        if depthValue is None:
            depthValue = 0.5
        self.vibDepth, self.vibDepthControl = _note_effect_control(
            depthValue, 'vibdepth', 0.0, 10.0)
        self.slide, self.slideControl = _note_effect_control(
            slide, 'slide', -1.0, 4.0)
        self.slideFrom, self.slideFromControl = _note_effect_control(
            slidefrom, 'slidefrom', -1.0, 4.0)
        self.slideDelay, self.slideDelayControl = _note_effect_control(
            slidedelay, 'slidedelay', 0.0, 1.0)
        self.bend, self.bendControl = _note_effect_control(
            bend, 'bend', -1.0, 4.0)
        self.bendDelay, self.bendDelayControl = _note_effect_control(
            benddelay, 'benddelay', 0.0, 1.0)
        self.noteEffectControlVariables = tuple(
            control.wire() if isinstance(control, _DexterTimeVar) else '-'
            for control in (self.vibDepthControl, self.slideControl,
                            self.slideFromControl, self.slideDelayControl,
                            self.bendControl, self.bendDelayControl))
        self.chop, self.chopControl = _note_effect_control(
            chop, 'chop', 0.0, 32.0)
        self.spin, self.spinControl = _note_effect_control(
            spin, 'spin', 0.0, 40.0)
        self.noteEffectControlVariables += tuple(
            control.wire() if isinstance(control, _DexterTimeVar) else '-'
            for control in (self.chopControl, self.spinControl))
        self.noteEffectControlVariables += (
            self.cutControl.wire()
            if isinstance(self.cutControl, _DexterTimeVar) else '-',
        )
        self.noteEffectControlVariables += tuple(
            control.wire() if isinstance(control, _DexterTimeVar) else '-'
            for control in (self.coarseControl, self.formantControl))
        self.noteEffectControlVariables += (
            self.pshiftControl.wire()
            if isinstance(self.pshiftControl, _DexterTimeVar) else '-',
        )
        if isinstance(bits, bool) or isinstance(crush, bool):
            raise TypeError('bits and crush require numeric controls, not bool')
        self.bits, self.bitsControl = _event_control(
            bits, 'bits', 0.0, 24.0)
        self.crush, self.crushControl = _event_control(
            crush, 'crush', 1.0, 128.0)
        self.synthControls = (self.vibRate, self.vibDepth, 1.0, 0.5,
                              0.5, 0.0, 1.0)
        if synthRate is None:
            synthRate = 1.0 if synth == 'bug' else 0.0
        try:
            self.synthRate = float(synthRate)
        except (TypeError, ValueError, OverflowError):
            raise ValueError('rate must be a finite number for the embedded synths')
        if self.synthRate != self.synthRate or not 0.0 <= self.synthRate <= 10.0:
            raise ValueError('rate must be between 0 and 10 for the embedded synths')
        if synth == 'varsaw' and self.synthRate > 1.0:
            raise ValueError('varsaw rate is pulse width and must be between 0 and 1')
        self.scaleName = scaleName
        self.amp, self.ampControl = _control_value(amp, 'amp', 0.0, 1.0)
        self.mousePan = isinstance(pan, _DexterMouseControl)
        if self.mousePan:
            if pan.axis != 'x':
                raise ValueError('pan supports MouseX() only')
            self.pan, self.panControl = 0.0, '-'
        else:
            self.pan, self.panControl = _control_value(pan, 'pan', -1.0, 1.0)
        self.mouseCutoff = isinstance(cutoff, _DexterMouseControl)
        if self.mouseCutoff:
            if cutoff.axis != 'y':
                raise ValueError('cutoff supports MouseY() only')
            self.cutoff, self.cutoffControl = 4100.0, '-'
        else:
            self.cutoff, self.cutoffControl = _control_value(cutoff, 'cutoff', 20.0, 20000.0)
        self.echoBeats, self.echoControl = _control_value(echo, 'echo', 0.0, 64.0)
        self.delayBeats, self.delayControl = _note_delay_control(delay)
        delaytimeValue = 0.0 if delaytime is None else delaytime
        self.delayTimeSeconds, self.delayTimeControl = _control_value(delaytimeValue, 'delaytime', 0.0, 4.0)
        self.echoMix, self.echoMixControl = _control_value(echomix, 'echomix', 0.0, 1.0)
        self.feedback, self.feedbackControl = (-1.0, None) if feedback is None else _control_value(feedback, 'feedback', 0.0, 0.95)
        if reverb not in ('freeverb', 'freeverb2', 'gverb', 'none'):
            raise ValueError('reverb must be freeverb, freeverb2, gverb, or none')
        self.reverb = reverb
        self.reverbIndex = ('none', 'freeverb', 'freeverb2', 'gverb').index(reverb)
        self.room = float(room)
        self.mix = float(mix)
        self.damp = float(damp)
        self.revtime = float(revtime)
        self.spread = float(spread)
        if any(value != value for value in (self.room, self.mix, self.damp, self.revtime, self.spread)):
            raise ValueError('reverb controls must be finite numbers')
        if not 0.0 <= self.room <= 1.0 or not 0.0 <= self.mix <= 1.0 or not 0.0 <= self.damp <= 1.0:
            raise ValueError('room, mix, and damp must be between 0 and 1')
        if not 0.1 <= self.revtime <= 10.0:
            raise ValueError('revtime must be between 0.1 and 10 seconds')
        if not 0.0 <= self.spread <= 100.0:
            raise ValueError('spread must be between 0 and 100')
        self.attackSeconds, self.attackControl = _event_control(atk, 'atk', 0.0, 3.0)
        self.releaseSeconds, self.releaseControl = _event_control(rel, 'rel', 0.0, 3.0)
        self.lpfHz, self.lpfControl = _event_control(lpf, 'lpf', 0.0, 20000.0)
        self.lpr, self.lprControl = _event_control(lpr, 'lpr', 0.05, 1.0)
        self.hpfHz, self.hpfControl = _event_control(hpf, 'hpf', 0.0, 20000.0)
        self.hpr, self.hprControl = _event_control(hpr, 'hpr', 0.05, 1.0)
        self.bpfHz, self.bpfControl = _event_control(bpf, 'bpf', 0.0, 20000.0)
        self.bpr, self.bprControl = _event_control(bpr, 'bpr', 0.05, 1.0)
        self.bpnoise, self.bpnoiseControl = _event_control(bpnoise, 'bpnoise', 0.0, 10.0)
        self.swell, self.swellControl = _event_control(swell, 'swell', 0.0, 4.0)
        self.shape, self.shapeControl = _player_effect_control(shape, 'shape')
        self.drive, self.driveControl = _player_effect_control(drive, 'drive')
        self.echoDecayBeats, self.echoDecayControl = _event_control(decay, 'decay', 0.0, 64.0)
        self.strumBeats, self.strumControl = _event_control(strum, 'strum', 0.0, 1.0)
        self.octaveControl = octaveControl
        self.degreeControl = None
        self.baseOctave = baseOctave
        self.degreesPerOctave = degreesPerOctave
        if self.attackSeconds != self.attackSeconds or not 0.0 <= self.attackSeconds <= 3.0:
            raise ValueError('atk must be between 0 and 3 seconds')
        if self.releaseSeconds != self.releaseSeconds or not 0.0 <= self.releaseSeconds <= 3.0:
            raise ValueError('rel must be between 0 and 3 seconds')

def sequence(notes, step=1.0, duration=None, velocity=100,
             offset=0.0, degrees=False, synth='sine', amp=1.0, pan=0.0,
             cutoff=20000.0, echo=0.0, delay=0.0, atk=0.01, rel=0.04,
             reverb='freeverb', room=0.0, mix=0.1, damp=0.5, revtime=3.0, spread=15.0,
             lpf=0.0, lpr=1.0, hpf=0.0, hpr=1.0, bpf=0.0, bpr=1.0, decay=1.0, delaytime=None, echomix=0.35, feedback=None, root=None, strum=0.0, rate=None, bpnoise=0.0, swell=0.0, shape=0.0, drive=0.0, chop=0.0, spin=0.0, vib=0.0, depth=None, vibdepth=None, slide=0.0, slidefrom=0.0, slidedelay=0.0, bend=0.0, benddelay=0.0, effect=None, span=1.0, until=None, chance=None, loaf=None, on=None, _time_multipliers=None, _allow_repeated_notes=False, **effectControls):
    if isinstance(notes, _FoxDotChord):
        notes = [notes]
    if rate is None:
        rate = 8.0 if synth == 'bass' else 0.0
    return PlayerPattern(notes, step, duration, velocity, offset, degrees,
                        synth, amp, pan, cutoff, echo, delay, atk=atk, rel=rel,
                        reverb=reverb, room=room, mix=mix, damp=damp,
                              revtime=revtime, spread=spread, lpf=lpf, lpr=lpr, hpf=hpf, hpr=hpr, bpf=bpf, bpr=bpr, decay=decay, delaytime=delaytime, echomix=echomix, feedback=feedback, root=root, strum=strum, synthRate=rate, bpnoise=bpnoise, swell=swell, timeMultipliers=_time_multipliers, allowRepeatedNotes=_allow_repeated_notes, shape=shape, drive=drive, chop=chop, spin=spin, vib=vib, depth=depth, vibdepth=vibdepth, slide=slide, slidefrom=slidefrom, slidedelay=slidedelay, bend=bend, benddelay=benddelay, effect=effect, span=span, until=until, chance=chance, loaf=loaf, on=on, **effectControls)

def _fox_wave(synthName, notes=0, dur=1.0, oct=5, sus=None, scale=None,
              amp=1.0, pan=0.0, cutoff=20000.0, echo=0.0, delay=0.0,
              velocity=100, rate=0.0, atk=0.01, rel=0.04,
              reverb='freeverb', room=0.0, mix=0.1, damp=0.5, revtime=3.0, spread=15.0,
                       lpf=0.0, lpr=1.0, hpf=0.0, hpr=1.0, bpf=0.0, bpr=1.0, decay=1.0, delaytime=None, echomix=0.35, feedback=None, root=None, strum=0.0, bpnoise=0.0, swell=0.0, shape=0.0, drive=0.0, chop=0.0, spin=0.0, vib=0.0, depth=None, vibdepth=None, slide=0.0, slidefrom=0.0, slidedelay=0.0, bend=0.0, benddelay=0.0, effect=None, span=1.0, until=None, chance=None, loaf=None, on=None, **effectControls):
    octaveControl = oct if isinstance(oct, _DexterTimeVar) else None
    if octaveControl is not None:
        if any(value < 0.0 or value > 10.0 for value in octaveControl.values):
            raise ValueError('oct values must be from 0 to 10')
        baseOctave = int(round(octaveControl.values[0]))
    else:
        baseOctave = int(oct)
    if not 0 <= baseOctave <= 10:
        raise ValueError('oct must be from 0 to 10 in the embedded FoxDot subset')
    scaleName = None if scale is None else _scale_intervals(scale)
    degreesPerOctave = len(scaleName) if scaleName is not None else len(_dexter_scale)
    shift = (baseOctave - 5) * degreesPerOctave
    if isinstance(notes, _DexterPVar):
        notes = notes.expand(dur)
    def shift_note(note):
        if note is None:
            return None
        if isinstance(note, _FoxDotChord):
            return _FoxDotChord(*[shift_note(value) for value in note])
        if isinstance(note, (list, tuple)): 
            return [shift_note(value) for value in note]
        return int(note) + shift
    if isinstance(notes, _FoxDotChord):
        notes = [notes]
    elif isinstance(notes, (int, float)):
        notes = [notes]
    if isinstance(notes, str):
        raise ValueError('FoxDot sample strings are not included yet; sample support is deferred')
    notes = [shift_note(note) for note in notes]
    return PlayerPattern(notes, dur, sus, velocity,
                         0.0, True, synthName, amp, pan, cutoff, echo, delay,
                         scaleName, atk, rel, octaveControl, baseOctave, degreesPerOctave,
                               reverb, room, mix, damp, revtime, spread, lpf, lpr, hpf, hpr, bpf, bpr, decay=decay, delaytime=delaytime, echomix=echomix, feedback=feedback, root=root, strum=strum, synthRate=rate, bpnoise=bpnoise, swell=swell, shape=shape, drive=drive, chop=chop, spin=spin, vib=vib, depth=depth, vibdepth=vibdepth, slide=slide, slidefrom=slidefrom, slidedelay=slidedelay, bend=bend, benddelay=benddelay, effect=effect, span=span, until=until, chance=chance, loaf=loaf, on=on, **effectControls)
def saw(notes=0, dur=1.0, oct=5, sus=None, scale=None, amp=1.0,
        pan=0.0, cutoff=20000.0, echo=0.0, delay=0.0, velocity=100, rate=0.0, atk=0.01, rel=0.04,
        reverb='freeverb', room=0.0, mix=0.1, damp=0.5, revtime=3.0, spread=15.0,
                  lpf=0.0, lpr=1.0, hpf=0.0, hpr=1.0, bpf=0.0, bpr=1.0, decay=1.0, delaytime=None, echomix=0.35, feedback=None, root=None, strum=0.0, bpnoise=0.0, swell=0.0, shape=0.0, drive=0.0, chop=0.0, spin=0.0, vib=0.0, depth=None, vibdepth=None, slide=0.0, slidefrom=0.0, slidedelay=0.0, bend=0.0, benddelay=0.0, effect=None, **effectControls):
    return _fox_wave('saw', notes, dur, oct, sus, scale, amp, pan, cutoff,
                     echo, delay, velocity, rate, atk, rel,
                          reverb, room, mix, damp, revtime, spread, lpf, lpr, hpf, hpr, bpf, bpr, decay=decay, delaytime=delaytime, echomix=echomix, feedback=feedback, root=root, strum=strum, bpnoise=bpnoise, swell=swell, shape=shape, drive=drive, chop=chop, spin=spin, vib=vib, depth=depth, vibdepth=vibdepth, slide=slide, slidefrom=slidefrom, slidedelay=slidedelay, bend=bend, benddelay=benddelay, effect=effect, **effectControls)

def pulse(notes=0, dur=1.0, oct=5, sus=None, scale=None, amp=1.0,
          pan=0.0, cutoff=20000.0, echo=0.0, delay=0.0, velocity=100, rate=0.0, atk=0.01, rel=0.04,
        reverb='freeverb', room=0.0, mix=0.1, damp=0.5, revtime=3.0, spread=15.0,
          lpf=0.0, lpr=1.0, hpf=0.0, hpr=1.0, bpf=0.0, bpr=1.0, decay=1.0, delaytime=None, echomix=0.35, feedback=None, root=None, strum=0.0, bpnoise=0.0, swell=0.0, shape=0.0, drive=0.0, chop=0.0, spin=0.0, vib=0.0, depth=None, vibdepth=None, slide=0.0, slidefrom=0.0, slidedelay=0.0, bend=0.0, benddelay=0.0, effect=None, **effectControls):
    return _fox_wave('square', notes, dur, oct, sus, scale, amp, pan, cutoff,
                     echo, delay, velocity, rate, atk, rel,
                          reverb, room, mix, damp, revtime, spread, lpf, lpr, hpf, hpr, bpf, bpr, decay=decay, delaytime=delaytime, echomix=echomix, feedback=feedback, root=root, strum=strum, bpnoise=bpnoise, swell=swell, shape=shape, drive=drive, chop=chop, spin=spin, vib=vib, depth=depth, vibdepth=vibdepth, slide=slide, slidefrom=slidefrom, slidedelay=slidedelay, bend=bend, benddelay=benddelay, effect=effect, **effectControls)

def sine(notes=0, dur=1.0, oct=5, sus=None, scale=None, amp=1.0,
         pan=0.0, cutoff=20000.0, echo=0.0, delay=0.0, velocity=100, rate=0.0, atk=0.01, rel=0.04,
        reverb='freeverb', room=0.0, mix=0.1, damp=0.5, revtime=3.0, spread=15.0,
                  lpf=0.0, lpr=1.0, hpf=0.0, hpr=1.0, bpf=0.0, bpr=1.0, decay=1.0, delaytime=None, echomix=0.35, feedback=None, root=None, strum=0.0, bpnoise=0.0, swell=0.0, shape=0.0, drive=0.0, chop=0.0, spin=0.0, vib=0.0, depth=None, vibdepth=None, slide=0.0, slidefrom=0.0, slidedelay=0.0, bend=0.0, benddelay=0.0, effect=None, **effectControls):
    return _fox_wave('sine', notes, dur, oct, sus, scale, amp, pan, cutoff,
                     echo, delay, velocity, rate, atk, rel,
                          reverb, room, mix, damp, revtime, spread, lpf, lpr, hpf, hpr, bpf, bpr, decay=decay, delaytime=delaytime, echomix=echomix, feedback=feedback, root=root, strum=strum, bpnoise=bpnoise, swell=swell, shape=shape, drive=drive, chop=chop, spin=spin, vib=vib, depth=depth, vibdepth=vibdepth, slide=slide, slidefrom=slidefrom, slidedelay=slidedelay, bend=bend, benddelay=benddelay, effect=effect, **effectControls)

def triangle(notes=0, dur=1.0, oct=5, sus=None, scale=None, amp=1.0,
             pan=0.0, cutoff=20000.0, echo=0.0, delay=0.0, velocity=100, rate=0.0, atk=0.01, rel=0.04,
        reverb='freeverb', room=0.0, mix=0.1, damp=0.5, revtime=3.0, spread=15.0,
                 lpf=0.0, lpr=1.0, hpf=0.0, hpr=1.0, bpf=0.0, bpr=1.0, decay=1.0, delaytime=None, echomix=0.35, feedback=None, root=None, strum=0.0, bpnoise=0.0, swell=0.0, shape=0.0, drive=0.0, chop=0.0, spin=0.0, vib=0.0, depth=None, vibdepth=None, slide=0.0, slidefrom=0.0, slidedelay=0.0, bend=0.0, benddelay=0.0, effect=None, **effectControls):
    return _fox_wave('triangle', notes, dur, oct, sus, scale, amp, pan, cutoff,
                     echo, delay, velocity, rate, atk, rel,
                          reverb, room, mix, damp, revtime, spread, lpf, lpr, hpf, hpr, bpf, bpr, decay=decay, delaytime=delaytime, echomix=echomix, feedback=feedback, root=root, strum=strum, bpnoise=bpnoise, swell=swell, shape=shape, drive=drive, chop=chop, spin=spin, vib=vib, depth=depth, vibdepth=vibdepth, slide=slide, slidefrom=slidefrom, slidedelay=slidedelay, bend=bend, benddelay=benddelay, effect=effect, **effectControls)

def _make_named_synth(name, defaultRate):
    def synth(notes=0, **kwargs):
        kwargs.setdefault('rate', defaultRate)
        return _fox_wave(name, notes, **kwargs)
    return synth

def userSynth(name, notes=0, **kwargs):
    if not isinstance(name, str) or name not in _dexter_user_synth_names:
        raise ValueError('userSynth name is not a loaded Portable/SynthDefs entry')
    if name in ('JPverb', 'Greyhole', 'Chorus', 'Flanger', 'Phaser',
                'Tremolo', 'LimutPingPong', 'LimutDuck', 'LimutDisperser',
                'LimutFuzz', 'LimutShifter', 'LimutShimmer',
                'LimutGatedVerb', 'LimutCompressor', 'PortedResonatorFX',
                'PortedFverbFX', 'PortedAnalogTapeFX', 'PortedAnalogChewFX',
                'PortedAnalogDegradeFX', 'PortedAnalogLossFX',
                'PortedAnalogPhaserFX', 'PortedAnalogVintageDistortionFX',
                'PortedLockhartWavefolderFX', 'PortedDCompressorFX'):
        raise ValueError(name + ' is an insert, not a note source; use effect="' +
                         name + '" on a synth or play() player')
    if (name in ('AirwindowsTapeDelay2', 'AirwindowsEchojam') and
            (kwargs.get('effect') is not None or 'effects' in kwargs)):
        raise ValueError('Use a note or sample source with effects=[...] when chaining inserts')
    vib = kwargs.pop('vib', 0.0)
    depth = kwargs.pop('depth', None)
    vibdepth = kwargs.pop('vibdepth', None)
    fxMix = float(kwargs.pop('fx_mix', 1.0))
    if fxMix != fxMix or not 0.0 <= fxMix <= 1.0:
        raise ValueError('fx_mix must be a finite scalar from 0 to 1')
    extraControls = []
    specifications = (
        ('lforate', 1.0, 0.0, 100.0),
        ('lfowidth', 0.5, 0.0, 1.0), ('rq', 0.5, 0.01, 3.0),
        ('fmod', 0.0, -2000.0, 2000.0), ('blur', 1.0, 0.01, 8.0))
    for key, default, minimum, maximum in specifications:
        value = float(kwargs.pop(key, default))
        if value != value or not minimum <= value <= maximum:
            raise ValueError(key + ' must be a finite scalar in the supported range')
        # fmod has no input on these two Airwindows delays. Keep accepting the
        # legacy argument but use that reserved wire slot for the new wet/dry
        # control, leaving all preceding and blur slots stable.
        extraControls.append(fxMix if key == 'fmod' else value)
    pattern = _fox_wave(name, notes, vib=vib, depth=depth,
                        vibdepth=vibdepth, **kwargs)
    pattern.synthControls = tuple(pattern.synthControls[:2] + tuple(extraControls))
    if name in ('AirwindowsTapeDelay2', 'AirwindowsEchojam'):
        pattern.playerEffectUserIndex = _dexter_user_synth_names.index(name)
        pattern.playerEffectControlValues = tuple(
            max(0.0, min(1.0, float(value))) for value in pattern.synthControls)
        pattern.playerEffects = [(
            pattern.playerEffectUserIndex, pattern.playerEffectControlValues,
            pattern.effectControlVariables)]
    return pattern

bass = _make_named_synth('bass', 8.0)
varsaw = _make_named_synth('varsaw', 0.0)
dirt = _make_named_synth('dirt', 0.0)
jbass = _make_named_synth('jbass', 0.0)
noise = _make_named_synth('noise', 0.0)
dub = _make_named_synth('dub', 0.0)
growl = _make_named_synth('growl', 0.0)
soprano = _make_named_synth('soprano', 0.0)
crunch = _make_named_synth('crunch', 0.0)
lazer = _make_named_synth('lazer', 2.0)
rave = _make_named_synth('rave', 1.0)
bell = _make_named_synth('bell', 1.0)
gong = _make_named_synth('gong', 0.0)
marimba = _make_named_synth('marimba', 0.0)
pluck = _make_named_synth('pluck', 0.0)
twang = _make_named_synth('twang', 0.0)
donk = _make_named_synth('donk', 0.0)
squish = _make_named_synth('squish', 0.0)
charm = _make_named_synth('charm', 0.0)
spark = _make_named_synth('spark', 0.0)
blip = _make_named_synth('blip', 8.0)
scatter = _make_named_synth('scatter', 0.0)
orient = _make_named_synth('orient', 0.0)
zap = _make_named_synth('zap', 0.0)
fuzz = _make_named_synth('fuzz', 0.0)
bug = _make_named_synth('bug', 1.0)
ripple = _make_named_synth('ripple', 0.0)

def _make_core_synth(name):
    def synth(notes=0, **kwargs):
        vib = kwargs.pop('vib', 6.0 if name == 'viola' else 0.0)
        depth = kwargs.pop('depth', None)
        vibdepth = kwargs.pop('vibdepth', None)
        extraControls = []
        specifications = (
            ('lforate', 1.0, 0.0, 100.0),
            ('lfowidth', 0.5, 0.0, 1.0), ('rq', 0.5 if name != 'prophet' else 0.4, 0.01, 3.0),
            ('fmod', 0.0, -2000.0, 2000.0), ('blur', 1.0, 0.01, 8.0))
        for key, default, minimum, maximum in specifications:
            value = float(kwargs.pop(key, default))
            if value != value or not minimum <= value <= maximum:
                raise ValueError(key + ' must be a finite scalar in the supported range')
            extraControls.append(value)
        kwargs.setdefault('rate', 0.04 if name == 'scratch' else
                          1.0 if name == 'swell' else
                          0.3 if name == 'razz' else 0.0)
        if name == 'pads':
            kwargs.setdefault('atk', 0.1)
        if name in ('sawbass', 'prophet', 'keys', 'pasha'):
            kwargs.setdefault('cutoff', {'sawbass': 1000.0, 'prophet': 6000.0,
                                         'keys': 400.0, 'pasha': 8000.0}[name])
        pattern = _fox_wave(name, notes, vib=vib, depth=depth,
                            vibdepth=vibdepth, **kwargs)
        pattern.synthControls = tuple(pattern.synthControls[:2] +
                                      tuple(extraControls))
        return pattern
    return synth

viola = _make_core_synth('viola')
nylon = _make_core_synth('nylon')
arpy = _make_core_synth('arpy')
dab = _make_core_synth('dab')
sawbass = _make_core_synth('sawbass')
dbass = _make_core_synth('dbass')
prophet = _make_core_synth('prophet')
pads = _make_core_synth('pads')
pasha = _make_core_synth('pasha')
ambi = _make_core_synth('ambi')
sinepad = _make_core_synth('sinepad')
keys = _make_core_synth('keys')
klank = _make_core_synth('klank')
feel = _make_core_synth('feel')
glass = _make_core_synth('glass')
soft = _make_core_synth('soft')
quin = _make_core_synth('quin')
space = _make_core_synth('space')
scratch = _make_core_synth('scratch')
creep = _make_core_synth('creep')
snick = _make_core_synth('snick')
swell = _make_core_synth('swell')
razz = _make_core_synth('razz')
sitar = _make_core_synth('sitar')
star = _make_core_synth('star')
karp = _make_core_synth('karp')

_SAMPLE_SYMBOLS = 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ&*@^:$=!/#-%+?~\\1234'
_dexter_sample_eval_count = 0

def _sample_symbols_for_item(item):
    if item.__class__ is str and len(item) == 1 and (
            item == ' ' or item in _SAMPLE_SYMBOLS):
        return [] if item == ' ' else [item]
    if isinstance(item, (list, tuple)) and 1 <= len(item) <= 8:
        if all(symbol.__class__ is str and len(symbol) == 1 and
               (symbol == ' ' or symbol in _SAMPLE_SYMBOLS)
               for symbol in item):
            return [symbol for symbol in item if symbol != ' ']
    return None

def _sample_value(value, index, beat, name):
    if isinstance(value, _DexterTimeVar):
        return value.at(beat)
    if isinstance(value, (int, float)):
        return value
    values = list(value)
    if not values:
        raise ValueError(name + ' pattern cannot be empty')
    return values[index % len(values)]

def _sample_timevar_value(control, beat):
    if not control.linear or len(control.values) < 2:
        return control.at(beat)
    cycle = sum(control.durations)
    position = max(0.0, float(beat)) % cycle
    for index, duration in enumerate(control.durations):
        if position < duration or index + 1 == len(control.values):
            following = control.values[(index + 1) % len(control.values)]
            return following if position / duration >= 0.5 else control.values[index]
        position -= duration
    return control.values[-1]

def _sample_fraction_pattern(value, name):
    if isinstance(value, _DexterTimeVar):
        values = value.values
        pattern = value
        patternLength = None
    elif isinstance(value, bool):
        raise ValueError('sample ' + name + ' must contain numeric fractions')
    elif isinstance(value, (int, float)):
        values = [value]
        pattern = float(value)
        patternLength = None
    elif isinstance(value, (list, tuple)):
        if not value:
            raise ValueError('sample ' + name + ' pattern cannot be empty')
        if len(value) > 256:
            raise ValueError('sample ' + name + ' pattern is limited to 256 values')
        values = list(value)
        pattern = []
        for item in values:
            if isinstance(item, bool) or not isinstance(item, (int, float)):
                raise ValueError('sample ' + name + ' must contain numeric fractions')
            pattern.append(float(item))
        values = pattern
        patternLength = len(pattern)
    else:
        raise ValueError('sample ' + name + ' must be a number, P/list pattern, or var/linvar')

    for item in values:
        fraction = float(item)
        if (fraction != fraction or fraction in (float('inf'), float('-inf')) or
                not 0.0 <= fraction <= 1.0):
            raise ValueError('sample ' + name + ' fractions must be finite values from 0 to 1')
    return pattern, patternLength

def _sample_parse_nodes(text, depth=0, closing=None, position=0):
    if depth > 8:
        raise ValueError('sample-string nesting is limited to 8 levels')
    nodes = []
    pairs = {'[':']', '(':')', '{':'}', '<':'>'}
    while position < len(text):
        symbol = text[position]
        if closing is not None and symbol == closing:
            return nodes, position + 1
        if symbol in ')]}>':
            raise ValueError('unmatched closing delimiter ' + symbol + ' in sample string')
        if symbol == '|':
            pipeIndex = text.find('|', position + 1)
            if pipeIndex < 0:
                raise ValueError("missing closing '|' in FoxDot sample-index selector; use |x1|")
            selector = text[position + 1:pipeIndex]
            if (len(selector) != 2 or selector[0] not in _SAMPLE_SYMBOLS or
                    selector[1] not in '0123456789'):
                raise ValueError('sample-index selector must contain one sample symbol and one digit, like |x1|')
            nodes.append(('sample-index', (selector[0], int(selector[1]))))
            position = pipeIndex + 1
            continue
        if symbol in pairs:
            children, nextPosition = _sample_parse_nodes(
                text, depth + 1, pairs[symbol], position + 1)
            if not children:
                raise ValueError('empty ' + symbol + pairs[symbol] + ' group in sample string')
            kind = {'[':'subdivide', '(':'lace', '{':'random', '<':'angle'}[symbol]
            node = (kind, children)
            if kind == 'angle' and nodes and nodes[-1][0] == 'angle':
                nodes[-1] = ('layers', (nodes[-1][1], children))
            elif kind == 'angle' and nodes and nodes[-1][0] == 'layers':
                nodes[-1] = ('layers', nodes[-1][1] + (children,))
            else:
                nodes.append(node)
            position = nextPosition
            continue
        if not symbol.isspace() and symbol not in _SAMPLE_SYMBOLS:
            raise ValueError('unsupported sample-string character ' + repr(symbol))
        nodes.append(('symbol', symbol))
        position += 1
    if closing is not None:
        raise ValueError('missing closing delimiter ' + closing + ' in sample string')
    return nodes, position

def _sample_lcm(left, right):
    a, b = left, right
    while b:
        a, b = b, a % b
    result = left * right // a
    if result > 256:
        raise ValueError('nested sample pattern exceeds the 256-slot limit')
    return result

def _sample_nodes_width(nodes):
    width = 0
    for kind, children in nodes:
        if kind == 'angle':
            width += _sample_nodes_width(children)
        elif kind == 'layers':
            layerWidths = [_sample_nodes_width(layer) for layer in children]
            layerWidth = 1
            for value in layerWidths:
                layerWidth = _sample_lcm(layerWidth, value)
            width += layerWidth
        else:
            width += 1
        if width > 256:
            raise ValueError('nested sample pattern exceeds the 256-slot limit')
    return width

def _sample_lace_period(nodes):
    period = 1
    for kind, children in nodes:
        if kind == 'lace':
            period = _sample_lcm(period, len(children))
        elif kind == 'random':
            period = _sample_lcm(period, 8)
        if kind in ('subdivide', 'lace', 'random', 'angle'):
            period = _sample_lcm(period, _sample_lace_period(children))
        elif kind == 'layers':
            for layer in children:
                period = _sample_lcm(period, _sample_lace_period(layer))
    return period

def _sample_add_event(events, beat, symbols):
    key = round(float(beat), 10)
    if key not in events:
        events[key] = []
    events[key].extend(symbols)

def _sample_layout_sequence(nodes, cycleIndex, randomState):
    events = {}
    boundaries = {0.0}
    position = 0.0
    for node in nodes:
        width, childEvents, childBoundaries = _sample_layout_node(
            node, cycleIndex, randomState)
        for beat, symbols in childEvents.items():
            _sample_add_event(events, position + beat, symbols)
        boundaries.update(position + beat for beat in childBoundaries)
        position += width
        boundaries.add(position)
    return position, events, boundaries

def _sample_layout_node(node, cycleIndex, randomState):
    kind, children = node
    if kind == 'symbol':
        symbol = children
        return 1.0, ({0.0:[(symbol, None)]} if not symbol.isspace() else {}), {0.0, 1.0}
    if kind == 'sample-index':
        symbol, sampleIndex = children
        return 1.0, {0.0:[(symbol, sampleIndex)]}, {0.0, 1.0}
    if kind in ('subdivide', 'lace', 'random'):
        if kind == 'subdivide':
            innerWidth, innerEvents, innerBoundaries = _sample_layout_sequence(
                children, cycleIndex, randomState)
        else:
            if kind == 'lace':
                selected = children[cycleIndex % len(children)]
            else:
                randomState[0] = (1664525 * randomState[0] + 1013904223) & 0xffffffff
                selected = children[randomState[0] % len(children)]
            innerWidth, innerEvents, innerBoundaries = _sample_layout_node(
                selected, cycleIndex, randomState)
        scale = 1.0 / innerWidth
        events = {}
        for beat, symbols in innerEvents.items():
            _sample_add_event(events, beat * scale, symbols)
        boundaries = {beat * scale for beat in innerBoundaries}
        boundaries.update((0.0, 1.0))
        return 1.0, events, boundaries
    if kind == 'angle':
        return _sample_layout_sequence(children, cycleIndex, randomState)
    if kind == 'layers':
        layerWidths = [_sample_nodes_width(layer) for layer in children]
        totalWidth = 1
        for width in layerWidths:
            totalWidth = _sample_lcm(totalWidth, width)
        events = {}
        boundaries = {0.0, float(totalWidth)}
        for layer, width in zip(children, layerWidths):
            repetitions = totalWidth // width
            for repetition in range(repetitions):
                _, layerEvents, layerBoundaries = _sample_layout_sequence(
                    layer, cycleIndex, randomState)
                offset = repetition * width
                for beat, symbols in layerEvents.items():
                    _sample_add_event(events, offset + beat, symbols)
                boundaries.update(offset + beat for beat in layerBoundaries)
        return float(totalWidth), events, boundaries
    raise ValueError('unsupported nested sample pattern')

def _sample_timeline(text, parameterLengths):
    global _dexter_sample_eval_count
    nodes, _ = _sample_parse_nodes(text)
    seed = 2166136261
    for character in text:
        seed = ((seed ^ ord(character)) * 16777619) & 0xffffffff
    _dexter_sample_eval_count += 1
    seed = (seed + _dexter_sample_eval_count * 1013904223) & 0xffffffff
    baseWidth = _sample_nodes_width(nodes)
    lacePeriod = _sample_lace_period(nodes)
    if baseWidth <= 0 or lacePeriod > 256:
        raise ValueError('sample pattern has no bounded playback cycle')
    cycleLayouts = []
    unionBoundaries = set()
    randomState = [seed]
    for cycleIndex in range(lacePeriod):
        layout = _sample_layout_sequence(nodes, cycleIndex, randomState)
        width, events, boundaries = layout
        if abs(width - baseWidth) > 1e-9:
            raise ValueError('nested sample groups produced an inconsistent pattern length')
        cycleLayouts.append((events, boundaries))
        unionBoundaries.update(cycleIndex * baseWidth + beat for beat in boundaries)
    unionBoundaries.add(lacePeriod * baseWidth)
    baseBoundaries = sorted(unionBoundaries)
    slotCount = len(baseBoundaries) - 1
    if slotCount <= 0:
        raise ValueError('sample pattern contains no playback slots')
    period = slotCount
    for length in parameterLengths:
        period = _sample_lcm(period, length)
    controlRepeats = period // slotCount
    totalSlots = slotCount * controlRepeats
    if totalSlots > 256:
        raise ValueError('combined nested sample pattern exceeds 256 step slots')
    notes = []
    multipliers = []
    symbolSlots = []
    for repeat in range(controlRepeats):
        for cycleIndex, (events, _) in enumerate(cycleLayouts):
            for index in range(slotCount):
                start = baseBoundaries[index]
                end = baseBoundaries[index + 1]
                if start < cycleIndex * baseWidth or start >= (cycleIndex + 1) * baseWidth:
                    continue
                localStart = start - cycleIndex * baseWidth
                symbols = events.get(round(localStart, 10), [])
                sampleSymbols = [symbol for symbol, _ in symbols]
                notes.append(None if not sampleSymbols else
                             ord(sampleSymbols[0]) if len(sampleSymbols) == 1 else
                             tuple(ord(symbol) for symbol in sampleSymbols))
                multipliers.append(end - start)
                symbolSlots.append(tuple(symbols))
    return notes, multipliers, symbolSlots

def _sample_timeline_values(values, parameterLengths):
    if not values or len(values) > 256:
        raise ValueError('sample-symbol pattern requires 1 to 256 items')
    period = len(values)
    for length in parameterLengths:
        period = _sample_lcm(period, length)
    if period > 256:
        raise ValueError('combined sample-symbol pattern exceeds the 256-slot limit')
    notes = []
    multipliers = []
    symbolSlots = []
    for index in range(period):
        symbols = _sample_symbols_for_item(values[index % len(values)])
        if symbols is None:
            raise TypeError('play(P[...]) requires sample symbols, space-rests, or zipped sample groups')
        notes.append(None if not symbols else
                     ord(symbols[0]) if len(symbols) == 1 else
                     tuple(ord(symbol) for symbol in symbols))
        multipliers.append(1.0)
        symbolSlots.append(tuple((symbol, None) for symbol in symbols))
    return notes, multipliers, symbolSlots

_PLAYER_EFFECT_SPECS = {
    'AirwindowsTapeDelay2': (
        ('fx_vib', 0, 0.0, 1.0, 0.94),
        ('fx_depth', 1, 0.0, 1.0, 0.28),
        ('fx_lforate', 2, 0.0, 1.0, 0.72),
        ('fx_lfowidth', 3, 0.0, 1.0, 0.28),
        ('fx_rq', 4, 0.0, 1.0, 0.12),
        ('fx_mix', 5, 0.0, 1.0, 1.0),
        ('fx_blur', 6, 0.0, 1.0, 0.5)),
    'AirwindowsEchojam': (
        ('fx_vib', 0, 0.0, 1.0, 0.29),
        ('fx_depth', 1, 0.0, 1.0, 0.32),
        ('fx_lforate', 2, 0.0, 1.0, 0.48),
        ('fx_mix', 5, 0.0, 1.0, 1.0),
        ('fx_blur', 6, 0.0, 1.0, 0.62)),
    'JPverb': (
        ('fx_mix', 0, 0.0, 1.0, 0.32),
        ('fx_t60', 1, 0.1, 60.0, 3.0),
        ('fx_damp', 2, 0.0, 0.999, 0.25),
        ('fx_size', 3, 0.5, 3.0, 1.0),
        ('fx_earlydiff', 4, 0.0, 0.99, 0.707),
        ('fx_moddepth', 5, 0.0, 1.0, 0.1),
        ('fx_modfreq', 6, 0.0, 10.0, 2.0)),
    'Greyhole': (
        ('fx_mix', 0, 0.0, 1.0, 0.32),
        ('fx_delay', 1, 0.001, 1.45, 0.65),
        ('fx_damp', 2, 0.0, 0.99, 0.25),
        ('fx_size', 3, 0.5, 3.0, 1.0),
        ('fx_diff', 4, 0.0, 0.99, 0.707),
        ('fx_feedback', 5, 0.0, 0.98, 0.78),
        ('fx_moddepth', 6, 0.0, 1.0, 0.1)),
    'Chorus': (
        ('fx_mix', 0, 0.0, 1.0, 0.35),
        ('fx_rate', 1, 0.05, 5.0, 0.8),
        ('fx_depth', 2, 0.0, 1.0, 0.35),
        ('fx_delay', 3, 0.005, 0.04, 0.018),
        ('fx_spread', 4, 0.0, 1.0, 0.7),
        ('fx_feedback', 5, 0.0, 0.75, 0.08),
        ('fx_tone', 6, 200.0, 16000.0, 12000.0)),
    'Flanger': (
        ('fx_mix', 0, 0.0, 1.0, 0.35),
        ('fx_rate', 1, 0.05, 4.0, 0.4),
        ('fx_depth', 2, 0.0, 1.0, 0.6),
        ('fx_delay', 3, 0.0005, 0.015, 0.0035),
        ('fx_spread', 4, 0.0, 1.0, 0.6),
        ('fx_feedback', 5, 0.0, 0.95, 0.5),
        ('fx_tone', 6, 200.0, 16000.0, 12000.0)),
    'Phaser': (
        ('fx_mix', 0, 0.0, 1.0, 0.45),
        ('fx_rate', 1, 0.05, 8.0, 0.22),
        ('fx_depth', 2, 0.0, 1.0, 0.65),
        ('fx_center', 3, 150.0, 1800.0, 650.0),
        ('fx_spread', 4, 0.0, 1.0, 0.8),
        ('fx_feedback', 5, 0.0, 0.85, 0.25),
        ('fx_tone', 6, 200.0, 16000.0, 11000.0)),
    'SCLOrkPhazerFX': (
        ('fx_mix', 0, 0.0, 1.0, 0.45),
        ('fx_rate', 1, 0.05, 8.0, 0.22),
        ('fx_depth', 2, 0.0, 1.0, 0.65),
        ('fx_center', 3, 150.0, 1800.0, 650.0),
        ('fx_spread', 4, 0.0, 1.0, 0.8),
        ('fx_q', 5, 0.05, 1.0, 0.25),
        ('fx_tone', 6, 200.0, 16000.0, 11000.0)),
    'SCLOrkDecimatorFX': (
        ('fx_mix', 0, 0.0, 1.0, 0.4),
        ('fx_rate', 1, 80.0, 22000.0, 8000.0),
        ('fx_bits', 2, 1.0, 16.0, 8.0),
        ('fx_drive', 3, 0.5, 8.0, 1.3),
        ('fx_tone', 4, 200.0, 16000.0, 8000.0)),
    'SCLOrkCrossoverDistortionFX': (
        ('fx_mix', 0, 0.0, 1.0, 0.35),
        ('fx_drive', 1, 0.5, 8.0, 2.0),
        ('fx_shape', 2, 0.0, 1.0, 0.75),
        ('fx_tone', 3, 200.0, 16000.0, 9000.0)),
    'Tremolo': (
        ('fx_mix', 0, 0.0, 1.0, 1.0),
        ('fx_rate', 1, 0.05, 20.0, 5.0),
        ('fx_depth', 2, 0.0, 1.0, 0.7),
        ('fx_shape', 3, 0.0, 1.0, 0.0),
        ('fx_spread', 4, 0.0, 1.0, 0.5),
        ('fx_phase', 5, 0.0, 1.0, 0.0),
        ('fx_tone', 6, 200.0, 16000.0, 12000.0)),
    'LimutPingPong': (
        ('fx_mix', 0, 0.0, 1.0, 0.28),
        ('fx_time', 1, 0.01, 2.0, 0.32),
        ('fx_feedback', 2, 0.0, 0.95, 0.45)),
    'LimutDuck': (
        ('fx_mix', 0, 0.0, 1.0, 1.0),
        ('fx_period', 1, 0.05, 8.0, 0.5),
        ('fx_depth', 2, 0.0, 1.0, 0.7),
        ('fx_length', 3, 0.0, 8.0, 0.12),
        ('fx_attack', 4, 0.001, 8.0, 0.18)),
    'LimutDisperser': (
        ('fx_mix', 0, 0.0, 1.0, 0.35),
        ('fx_frequency', 1, 30.0, 18000.0, 440.0),
        ('fx_q', 2, 0.1, 10.0, 3.0),
        ('fx_stages', 3, 1.0, 24.0, 24.0)),
    'LimutFuzz': (
        ('fx_mix', 0, 0.0, 1.0, 0.35),
        ('fx_drive', 1, 0.0, 36.0, 18.0),
        ('fx_tone', 2, 200.0, 16000.0, 9000.0)),
    'LimutShifter': (
        ('fx_mix', 0, 0.0, 1.0, 0.5),
        ('fx_ratio', 1, 0.5, 2.0, 1.5),
        ('fx_window', 2, 0.02, 0.5, 0.12)),
    'LimutShimmer': (
        ('fx_mix', 0, 0.0, 1.0, 0.35),
        ('fx_ratio', 1, 0.5, 2.0, 2.0),
        ('fx_window', 2, 0.02, 0.5, 0.12),
        ('fx_room', 3, 0.0, 1.0, 0.8),
        ('fx_damp', 4, 0.0, 1.0, 0.35)),
    'LimutGatedVerb': (
        ('fx_mix', 0, 0.0, 1.0, 0.65),
        ('fx_room', 1, 0.0, 1.0, 0.75),
        ('fx_damp', 2, 0.0, 1.0, 0.5),
        ('fx_threshold', 3, 0.001, 0.25, 0.02),
        ('fx_hold', 4, 0.0, 2.0, 0.25),
        ('fx_attack', 5, 0.001, 0.25, 0.015),
        ('fx_release', 6, 0.01, 1.0, 0.15)),
    'LimutCompressor': (
        ('fx_mix', 0, 0.0, 1.0, 0.5),
        ('fx_threshold', 1, -60.0, 0.0, -24.0),
        ('fx_ratio', 2, 0.0, 20.0, 6.0),
        ('fx_attack', 3, 0.0, 1.0, 0.01),
        ('fx_release', 4, 0.001, 3.0, 0.1),
        ('fx_knee', 5, 0.0, 24.0, 3.0)),
    'PortedResonatorFX': (
        ('fx_mix', 0, 0.0, 1.0, 0.28),
        ('fx_freq', 1, 35.0, 6000.0, 220.0),
        ('fx_structure', 2, 0.0, 1.0, 0.45),
        ('fx_brightness', 3, 0.0, 1.0, 0.35),
        ('fx_damping', 4, 0.0, 1.0, 0.55)),
    'PortedFverbFX': (
        ('fx_mix', 0, 0.0, 1.0, 0.3),
        ('fx_predelay', 1, 0.0, 10.0, 0.0),
        ('fx_decay', 2, 0.0, 100.0, 50.0),
        ('fx_damping', 3, 10.0, 20000.0, 5500.0),
        ('fx_mod_depth', 4, 0.0, 1.0, 0.5)),
    'PortedAnalogTapeFX': (
        ('fx_mix', 0, 0.0, 1.0, 0.25),
        ('fx_bias', 1, 0.0, 1.0, 0.5),
        ('fx_saturation', 2, 0.0, 1.0, 0.3),
        ('fx_drive', 3, 0.0, 1.0, 0.25)),
    'PortedAnalogChewFX': (
        ('fx_mix', 0, 0.0, 1.0, 0.25),
        ('fx_depth', 1, 0.0, 1.0, 0.2),
        ('fx_frequency', 2, 0.0, 1.0, 0.5),
        ('fx_variance', 3, 0.0, 1.0, 0.1)),
    'PortedAnalogDegradeFX': (
        ('fx_mix', 0, 0.0, 1.0, 0.25),
        ('fx_depth', 1, 0.0, 1.0, 0.2),
        ('fx_amount', 2, 0.0, 1.0, 0.2),
        ('fx_variance', 3, 0.0, 1.0, 0.1),
        ('fx_envelope', 4, 0.0, 1.0, 0.25)),
    'PortedAnalogLossFX': (
        ('fx_mix', 0, 0.0, 1.0, 0.25),
        ('fx_gap', 1, 0.0, 1.0, 0.25),
        ('fx_thick', 2, 0.0, 1.0, 0.5),
        ('fx_space', 3, 0.0, 1.0, 0.35),
        ('fx_speed', 4, 0.0, 1.0, 0.5)),
    'PortedAnalogPhaserFX': (
        ('fx_mix', 0, 0.0, 1.0, 0.3),
        ('fx_rate', 1, 0.05, 8.0, 0.25),
        ('fx_skew', 2, -1.0, 1.0, 0.0),
        ('fx_feedback', 3, 0.0, 0.95, 0.25),
        ('fx_modulation', 4, 0.0, 1.0, 0.5),
        ('fx_stages', 5, 1.0, 50.0, 8.0)),
    'PortedAnalogVintageDistortionFX': (
        ('fx_mix', 0, 0.0, 1.0, 0.3),
        ('fx_drivegain', 1, 0.0, 1.0, 0.25),
        ('fx_bias', 2, 0.0, 2.5, 0.0),
        ('fx_lowgain', 3, 0.0001, 0.3, 0.08),
        ('fx_highgain', 4, 0.001, 0.3, 0.08),
        ('fx_shelvingfreq', 5, 20.0, 20000.0, 600.0)),
    'PortedLockhartWavefolderFX': (
        ('fx_mix', 0, 0.0, 1.0, 0.25),
        ('fx_bias', 1, 0.0, 1.0, 0.1),
        ('fx_pregain', 2, 1.0, 20.0, 2.0)),
    'PortedDCompressorFX': (
        ('fx_mix', 0, 0.0, 1.0, 0.5),
        ('fx_ratio', 1, 1.0, 40.0, 4.0),
        ('fx_threshold', 2, -80.0, 0.0, -24.0),
        ('fx_attack', 3, 0.001, 10.0, 0.01),
        ('fx_release', 4, 0.001, 10.0, 0.1),
        ('fx_makeup', 5, 0.0, 24.0, 0.5),
        ('fx_automakeup', 6, 0.0, 1.0, 1.0)),
    'DexterGranularFX': (
        ('fx_mix', 0, 0.0, 1.0, 0.3),
        ('fx_mode', 1, 0.0, 3.0, 0.0),
        ('fx_density', 2, 1.0, 40.0, 12.0),
        ('fx_size', 3, 0.01, 0.25, 0.08),
        ('fx_pitch', 4, 0.5, 2.0, 1.0),
        ('fx_position', 5, 0.0, 1.0, 0.5),
        ('fx_freeze', 6, 0.0, 1.0, 0.0)),
    'DexterMultiTapDelayFX': (
        ('fx_mix', 0, 0.0, 1.0, 0.3),
        ('fx_mode', 1, 0.0, 2.0, 0.0),
        ('fx_time', 2, 0.015, 1.0, 0.25),
        ('fx_taps', 3, 1.0, 4.0, 4.0),
        ('fx_feedback', 4, 0.0, 0.92, 0.35),
        ('fx_probability', 5, 0.0, 1.0, 0.7),
        ('fx_bpm', 6, 0.001, 300.0, 120.0)),
    'DexterFeedbackDelayFX': (
        ('fx_mix', 0, 0.0, 1.0, 0.3),
        ('fx_time', 1, 0.015, 3.8, 0.28),
        ('fx_feedback', 2, 0.0, 0.92, 0.55),
        ('fx_mode', 3, 0.0, 4.0, 0.0),
        ('fx_pitch', 4, 0.5, 2.0, 1.25),
        ('fx_interval', 5, 0.1, 60.0, 1.0),
        ('fx_probability', 6, 0.0, 1.0, 0.65)),
    'AVLivePlateFX': (
        ('fx_mix', 0, 0.0, 1.0, 0.4),
        ('fx_decay', 1, 0.5, 5.0, 2.5),
        ('fx_damp', 2, 0.0, 1.0, 0.3)),
    'AVLiveSpringFX': (
        ('fx_mix', 0, 0.0, 1.0, 0.4),
        ('fx_decay', 1, 0.1, 8.0, 1.5)),
    'AVLiveMoogFilterFX': (
        ('fx_mix', 0, 0.0, 1.0, 1.0),
        ('fx_freq', 1, 40.0, 18000.0, 1500.0),
        ('fx_gain', 2, 0.0, 4.0, 2.0),
        ('fx_drive', 3, 0.5, 4.0, 1.0)),
    'AVLiveMS20FilterFX': (
        ('fx_mix', 0, 0.0, 1.0, 1.0),
        ('fx_freq', 1, 40.0, 18000.0, 1500.0),
        ('fx_q', 2, 0.5, 8.0, 1.5),
        ('fx_drive', 3, 0.5, 4.0, 1.2)),
    'AVLiveLadderFilterFX': (
        ('fx_mix', 0, 0.0, 1.0, 1.0),
        ('fx_freq', 1, 40.0, 18000.0, 1500.0),
        ('fx_q', 2, 0.5, 8.0, 1.0),
        ('fx_drive', 3, 0.5, 4.0, 1.0))
}
def _player_effect_control_values(effect, controls):
    provided = [key for key in controls if key.startswith('fx_')]
    if effect is None:
        if provided:
            raise ValueError('fx_* controls require effect= with a named per-player effect')
        return None, ('-', '-', '-', '-', '-', '-', '-')
    if effect == 'LimutVocoder':
        raise ValueError(
            'LimutVocoder requires a separate modulator bus; the current '
            'player effect insert accepts only one player signal')
    specs = _PLAYER_EFFECT_SPECS.get(effect)
    if specs is None:
        raise ValueError('unsupported persistent player effect: ' + str(effect))
    supported = {spec[0] for spec in specs}
    unsupported = [key for key in provided if key not in supported]
    if unsupported:
        raise ValueError(unsupported[0] + ' is not a control on ' + effect)

    values = [0.0, 0.5, 1.0, 0.5, 0.5, 0.0, 1.0]
    variables = ['-', '-', '-', '-', '-', '-', '-']
    for key, index, minimum, maximum, default in specs:
        raw = controls.pop(key, default)
        def normalized(value):
            if isinstance(value, bool):
                raise TypeError(key + ' must be a finite number or var/linvar')
            try:
                number = float(value)
            except (TypeError, ValueError, OverflowError):
                raise TypeError(key + ' must be a finite number or var/linvar')
            if (number != number or number in (float('inf'), float('-inf')) or
                    number < minimum or number > maximum):
                raise ValueError(key + ' must be between ' + str(minimum) +
                                 ' and ' + str(maximum))
            if maximum == minimum:
                return 0.0
            return (number - minimum) / (maximum - minimum)
        if isinstance(raw, _DexterRiser):
            normalizedValues = [normalized(value) for value in raw.values]
            normalizedVar = _DexterRiser(
                raw.riseDuration, normalizedValues[0], normalizedValues[1])
            values[index] = normalizedValues[0]
            variables[index] = normalizedVar.wire()
        elif isinstance(raw, _DexterWow):
            normalizedValues = [normalized(value) for value in raw.values]
            normalizedVar = _DexterWow(
                normalizedValues[0], normalizedValues[1],
                raw.wowPeriod, raw.wowSeed)
            values[index] = normalizedValues[0]
            variables[index] = normalizedVar.wire()
        elif isinstance(raw, _DexterTimeVar):
            normalizedValues = [normalized(value) for value in raw.values]
            normalizedVar = _DexterTimeVar(
                normalizedValues, raw.durations, raw.linear)
            values[index] = normalizedValues[0]
            variables[index] = normalizedVar.wire()
        else:
            values[index] = normalized(raw)
    return tuple(values), tuple(variables)

def _player_effect_chain(effect, effects, controls):
    if effects is None:
        if effect is None:
            _player_effect_control_values(None, controls)
            return []
        if effect == 'LimutVocoder':
            raise ValueError(
                'LimutVocoder requires a separate modulator bus; it is not a '
                'single-player insert')
        if effect not in _PLAYER_EFFECT_SPECS:
            raise ValueError('unsupported persistent player effect: ' + str(effect))
        if effect not in _dexter_user_synth_names:
            raise ValueError(
                'player effect ' + effect +
                ' is not loaded; install its UGen pack and SynthDef, then restart the DAW')
        values, variables = _player_effect_control_values(effect, controls)
        return [(_dexter_user_synth_names.index(effect), values, variables)]
    if effect is not None:
        raise ValueError('use effect= or effects=, not both')
    if not isinstance(effects, (list, tuple)):
        raise TypeError('effects must be a list of (name, controls) pairs')
    if len(effects) > 4:
        raise ValueError('a player effect chain is limited to four inserts')
    if any(key.startswith('fx_') for key in controls):
        raise TypeError('do not mix effects=[...] with standalone fx_* controls')
    result = []
    for item in effects:
        if not isinstance(item, (list, tuple)) or len(item) != 2:
            raise TypeError('each effects item must be (name, controls)')
        name, effectValues = item
        if name == 'LimutVocoder':
            raise ValueError(
                'LimutVocoder requires a separate modulator bus; it is not a '
                'single-player insert')
        if not isinstance(name, str) or name not in _PLAYER_EFFECT_SPECS:
            raise ValueError('unsupported persistent player effect: ' + str(name))
        if name not in _dexter_user_synth_names:
            raise ValueError(
                'player effect ' + name +
                ' is not loaded; install its UGen pack and SynthDef, then restart the DAW')
        if not isinstance(effectValues, dict):
            raise TypeError('effect controls must be a dictionary')
        if any(not isinstance(key, str) for key in effectValues):
            raise TypeError('effect control names must be fx_* strings')
        effectValues = dict(effectValues)
        values, variables = _player_effect_control_values(name, effectValues)
        if effectValues:
            raise TypeError('Unsupported effect-chain control: ' +
                            str(list(effectValues)[0]))
        result.append((_dexter_user_synth_names.index(name), values, variables))
    return result

_NOTE_EVENT_EFFECT_NAMES = {
    'Chorus', 'Flanger', 'Phaser', 'Tremolo',
    'JPverb', 'Greyhole',
    'LimutPingPong', 'LimutShimmer', 'LimutGatedVerb',
    'AirwindowsTapeDelay2', 'AirwindowsEchojam'}

def _is_note_event_effect_choice(value):
    if value is None:
        return True
    if isinstance(value, str):
        return value in _NOTE_EVENT_EFFECT_NAMES
    return (isinstance(value, (list, tuple)) and
            1 <= len(value) <= 2 and
            all(isinstance(name, str) and name in _NOTE_EVENT_EFFECT_NAMES
                for name in value))

def _normalize_note_event_effects(value):
    if value is None:
        return ()
    values = list(value) if isinstance(value, (list, tuple, _FoxDotFinitePattern)) else [value]
    if not values or len(values) > 256:
        raise ValueError('fx_event is limited to 1..256 event choices')
    result = []
    for specification in values:
        if specification is None:
            result.append(())
            continue
        names = ([specification] if isinstance(specification, str) else
                 list(specification) if isinstance(specification, (list, tuple))
                 else None)
        if (not names or len(names) > 2 or
                any(not isinstance(name, str) or
                    name not in _NOTE_EVENT_EFFECT_NAMES for name in names)):
            raise ValueError(
                'fx_event supports an installed insert or an ordered chain of at most two inserts')
        indices = []
        for name in names:
            if name not in _dexter_user_synth_names:
                raise ValueError(
                    'fx_event effect ' + name +
                    ' is not loaded; install its player-effect SynthDef and restart the DAW')
            indices.append(_dexter_user_synth_names.index(name))
        result.append(tuple(indices))
    return tuple(result)

def _normalize_note_event_mix(value):
    values = (list(value) if isinstance(value, (list, tuple, _FoxDotFinitePattern))
              else [value])
    if not values or len(values) > 256:
        raise ValueError('fx_event_mix is limited to 1..256 values')
    result = []
    for mix in values:
        if isinstance(mix, bool):
            raise TypeError('fx_event_mix requires finite numbers from 0 to 1')
        try:
            number = float(mix)
        except (TypeError, ValueError, OverflowError):
            raise TypeError('fx_event_mix requires finite numbers from 0 to 1')
        if number != number or number in (float('inf'), float('-inf')) or not 0.0 <= number <= 1.0:
            raise ValueError('fx_event_mix values must be from 0 to 1')
        result.append(number)
    return tuple(result)

def _sample_pattern(text, dur=1.0, sus=None, sample=0, rate=1.0,
                    start=0.0, end=1.0, loop=False, effect=None,
                    fx_event=None, fx_event_mix=0.5,
                    span=1.0, until=None, chance=None, loaf=None, on=None,
                    **controls):
    playerEffectUserIndex = -1
    if isinstance(text, _DexterPVar):
        text = text.expand(dur)
    effectChain = controls.pop('effects', None)
    playerEffects = _player_effect_chain(effect, effectChain, controls)
    playerEffectUserIndex = playerEffects[0][0] if playerEffects else -1
    effectControlValues = (
        playerEffects[0][1] if playerEffects else
        (0.0, 0.5, 1.0, 0.5, 0.5, 0.0, 1.0))
    effectControlVariables = (
        playerEffects[0][2] if playerEffects else
        ('-', '-', '-', '-', '-', '-', '-'))
    start, startPatternLength = _sample_fraction_pattern(start, 'start')
    end, endPatternLength = _sample_fraction_pattern(end, 'end')
    if not isinstance(loop, bool):
        raise ValueError('sample loop must be True or False')
    samplePatternValues = None
    if isinstance(text, _FoxDotFinitePattern):
        if any(_sample_symbols_for_item(item) is None for item in text):
            raise TypeError('play(P[...]) sample patterns require sample symbols, space-rests, or zipped sample groups')
        if any(isinstance(item, (list, tuple)) for item in text):
            samplePatternValues = list(text)
        else:
            text = ''.join(text)
    if samplePatternValues is None and (not isinstance(text, str) or not text):
        raise ValueError('sample pattern cannot be empty')
    if samplePatternValues is None and len(text) > 256:
        raise ValueError('sample pattern text is limited to 256 characters')
    if isinstance(sample, _DexterRiser) or isinstance(rate, _DexterRiser):
        raise TypeError('riser cannot be used for sample or rate selection')
    sampleControl = sample if isinstance(sample, _DexterTimeVar) else None
    rateControl = rate if isinstance(rate, _DexterTimeVar) else None
    selections = ([sample.values[0]] if sampleControl is not None else
                  [sample] if isinstance(sample, (int, float)) else list(sample))
    rates = ([rate.values[0]] if rateControl is not None else
             [rate] if isinstance(rate, (int, float)) else list(rate))
    if not selections or not rates:
        raise ValueError('sample and rate patterns cannot be empty')
    if sampleControl is not None:
        if any(not float(value).is_integer() or abs(value) > 1000000
               for value in sampleControl.values):
            raise ValueError('sample var/linvar values must be whole sample indexes from -1000000 to 1000000')
    if rateControl is not None:
        if any(not 0.0625 <= abs(value) <= 8.0 for value in rateControl.values):
            raise ValueError('rate var/linvar values must have magnitude 0.0625 to 8')
        if rateControl.linear and any(value * rateControl.values[0] <= 0.0
                                      for value in rateControl.values):
            raise ValueError('rate linvar values must keep the same sign; use var() to switch direction')
    lengths = [len(selections), len(rates)]
    if startPatternLength is not None:
        lengths.append(startPatternLength)
    if endPatternLength is not None:
        lengths.append(endPatternLength)
    if not isinstance(dur, (int, float, _DexterTimeVar)):
        dur = list(dur)
        if not dur:
            raise ValueError('dur pattern cannot be empty')
        lengths.append(len(dur))
    if sus is not None and not isinstance(
            sus, (int, float, _DexterTimeVar, _FoxDotChord)):
        sus = list(sus)
        if not sus:
            raise ValueError('sus pattern cannot be empty')
        lengths.append(len(sus))
    notes, multipliers, symbolSlots = (
        _sample_timeline_values(samplePatternValues, lengths)
        if samplePatternValues is not None else
        _sample_timeline(text, lengths))
    positions = []
    symbolEvents = []
    for position, symbols in enumerate(symbolSlots):
        for symbol, sampleOverride in symbols:
            positions.append(position)
            symbolEvents.append((symbol, position, sampleOverride))
    if not any(symbols for symbols in symbolSlots):
        raise ValueError('sample pattern contains only rests')
    controls.setdefault('atk', 0.001)
    controls.setdefault('rel', 0.005)
    controls.setdefault('reverb', 'none')
    pattern = sequence(notes, step=dur, duration=sus,
                       span=span, until=until, chance=chance, loaf=loaf, on=on,
                       _time_multipliers=multipliers,
                       _allow_repeated_notes=True, fx_event=fx_event,
                       fx_event_mix=fx_event_mix, **controls)
    pattern.synth = 'sample'
    pattern.synthRate = 1.0
    pattern.sampleSpec = (selections, rates, sus is not None or loop, positions,
                          sampleControl, rateControl, symbolEvents,
                          start, end, loop)
    pattern.playerEffectUserIndex = playerEffectUserIndex
    pattern.playerEffects = playerEffects
    if effectControlValues is not None:
        pattern.playerEffectControlValues = effectControlValues
        pattern.effectControlVariables = effectControlVariables
    return pattern

def play(notes, *args, **kwargs):
    if (isinstance(notes, (str, _FoxDotFinitePattern)) or
            isinstance(notes, _DexterPVar) and notes.kind == 'sample'):
        return _sample_pattern(notes, *args, **kwargs)
    return _play_notes(notes, *args, **kwargs)

_GROUP_PATTERN_FIELDS = {
    'amp': 'amp', 'pan': 'pan', 'cutoff': 'cutoff',
    'echo': 'echoBeats', 'delaytime': 'delayTimeSeconds',
    'atk': 'attackSeconds', 'rel': 'releaseSeconds',
    'reverb': 'reverb', 'room': 'room', 'mix': 'mix', 'damp': 'damp',
    'revtime': 'revtime', 'spread': 'spread', 'lpf': 'lpfHz',
    'lpr': 'lpr', 'hpf': 'hpfHz', 'hpr': 'hpr', 'bpf': 'bpfHz',
    'bpr': 'bpr', 'decay': 'echoDecayBeats', 'echomix': 'echoMix',
    'feedback': 'feedback', 'bpnoise': 'bpnoise', 'swell': 'swell',
    'shape': 'shape', 'drive': 'drive', 'chop': 'chop', 'spin': 'spin',
    'cut': 'cut', 'coarse': 'coarse', 'formant': 'formant',
    'pshift': 'pshift', 'bits': 'bits', 'crush': 'crush',
    'degree': 'degreeControl', 'dur': 'step', 'sus': 'duration',
    'oct': 'octaveControl', 'scale': 'scaleName', 'root': 'rootMidi'
}

def _group_degree_items(value):
    if isinstance(value, _DexterTimeVar):
        if any(item < -128.0 or item > 127.0 for item in value.values):
            raise ValueError('Group.degree var/linvar values must be from -128 to 127')
        return value
    if isinstance(value, _FoxDotChord):
        items = [value]
    elif value is None or _finite_note_number(value):
        items = [value]
    elif isinstance(value, (list, tuple, _FoxDotFinitePattern)):
        items = list(value)
    else:
        raise TypeError('Group.degree requires finite numeric notes, rests, or chords')
    if not items or len(items) > 256:
        raise ValueError('Group.degree is limited to 1..256 note steps')
    _, kind = _pattern_items(items, 'Group.degree')
    if kind not in (None, 'numeric'):
        raise TypeError('Group.degree accepts numeric note patterns, not sample symbols')
    return _FoxDotFinitePattern(items)

def _group_shift_notes(notes, semitones):
    def shift_item(item):
        if item is None:
            return None
        if isinstance(item, (list, tuple)):
            values = [shift_item(value) for value in item]
            return tuple(values) if isinstance(item, tuple) else values
        if not _finite_note_number(item):
            raise TypeError('Group pitch controls require finite numeric degrees')
        return item + semitones
    return [shift_item(item) for item in notes]

def _validate_group_time_pattern(value, name):
    lower = 0.001 if name == 'dur' else 0.02
    source = value.values if isinstance(value, _DexterTimeVar) else value
    if isinstance(source, (int, float)) and not isinstance(source, bool):
        items = [source]
    elif isinstance(source, _FoxDotDurationGroup):
        items = [source]
    elif name == 'sus' and isinstance(source, _FoxDotChord):
        items = [source]
    elif isinstance(source, (list, tuple, _FoxDotFinitePattern)):
        items = list(source)
    else:
        raise TypeError('Group.' + name + ' requires a number or bounded pattern')
    if not items or len(items) > 256:
        raise ValueError('Group.' + name + ' is limited to 1..256 values')
    for item in items:
        values = list(item) if name == 'sus' and isinstance(
            item, _FoxDotChord) else [item]
        if isinstance(item, _FoxDotDurationGroup):
            if name != 'dur' or not item:
                raise TypeError('PRhythm duration groups are supported only in Group.dur')
            base = float(item[0])
            offsets = [float(offset) for offset in item[1:]]
            if (base != base or not lower <= base <= 4096.0 or
                    len(offsets) > 255 or
                    any(offset != offset or offset < 0.0 or
                        offset > 8.0 or offset > base for offset in offsets)):
                raise ValueError('Group.dur PRhythm values are outside the supported bounds')
            continue
        for numeric in values:
            if (isinstance(numeric, bool) or
                    not isinstance(numeric, (int, float))):
                raise TypeError('Group.' + name + ' values must be numeric')
            numeric = float(numeric)
            if (numeric != numeric or numeric in
                    (float('inf'), float('-inf')) or
                    not lower <= numeric <= 4096.0):
                raise ValueError(
                    'Group.' + name + ' values must be between ' +
                    str(lower) + ' and 4096 beats')

def _normalize_group_control(name, value):
    if name == 'root':
        return _normalize_root_control(value)
    if name == 'degree':
        return _group_degree_items(value)
    if name in ('dur', 'sus'):
        _validate_group_time_pattern(value, name)
        return value
    if name == 'oct':
        if isinstance(value, _DexterTimeVar):
            if any(item < 0.0 or item > 10.0 for item in value.values):
                raise ValueError('Group.oct values must be from 0 to 10')
            return value
        if isinstance(value, bool) or not _finite_note_number(value):
            raise TypeError('Group.oct requires a finite number or var/linvar')
        octave = int(value)
        if not 0 <= octave <= 10:
            raise ValueError('Group.oct must be from 0 to 10')
        return octave
    if name == 'scale':
        if isinstance(value, _DexterTimeVar):
            raise TypeError('Group.scale does not accept var/linvar')
        return _scale_intervals(value)
    if name in ('shape', 'drive'):
        _player_effect_control(value, name)
        return value
    if name in ('bits', 'crush'):
        lower, upper = (0.0, 24.0) if name == 'bits' else (1.0, 128.0)
        _event_control(value, name, lower, upper)
        return value
    if name in ('chop', 'spin', 'coarse', 'formant', 'pshift'):
        lower, upper = {
            'chop': (0.0, 32.0), 'spin': (0.0, 40.0),
            'coarse': (0.0, 32.0), 'formant': (-1.0, 7.0),
            'pshift': (-24.0, 24.0)
        }[name]
        _note_effect_control(value, name, lower, upper)
        return value
    return value

def _set_group_pattern_control(pattern, name, value):
    if name == 'root':
        if pattern.synth == 'sample' or not pattern.degrees:
            raise ValueError('Group.root applies only to scale-degree note players')
        pattern.rootMidi, pattern.rootControl = value
    elif name == 'degree':
        if pattern.synth == 'sample':
            raise ValueError('Group.degree applies to numeric note players, not sample players')
        if not pattern.degrees:
            raise ValueError('Group.degree applies only to scale-degree note players')
        if isinstance(value, _DexterTimeVar):
            pattern.degreeControl = value
            return
        pattern.degreeControl = None
        shift = (pattern.baseOctave - 5) * pattern.degreesPerOctave
        pattern.notes = _group_shift_notes(value, shift)
    elif name == 'dur':
        pattern.step = value
    elif name == 'sus':
        pattern.duration = value
    elif name == 'cut':
        pattern.cut, pattern.cutControl = _note_effect_control(
            value, 'cut', 0.0, 1.0)
        pattern.noteEffectControlVariables = pattern.noteEffectControlVariables[:8] + (
            pattern.cutControl.wire()
            if isinstance(pattern.cutControl, _DexterTimeVar) else '-',
        ) + pattern.noteEffectControlVariables[9:]
    elif name == 'coarse':
        pattern.coarse, pattern.coarseControl = _note_effect_control(
            value, 'coarse', 0.0, 32.0)
        pattern.noteEffectControlVariables = pattern.noteEffectControlVariables[:9] + (
            pattern.coarseControl.wire()
            if isinstance(pattern.coarseControl, _DexterTimeVar) else '-',
        ) + pattern.noteEffectControlVariables[10:]
    elif name == 'formant':
        pattern.formant, pattern.formantControl = _note_effect_control(
            value, 'formant', -1.0, 7.0)
        pattern.noteEffectControlVariables = pattern.noteEffectControlVariables[:10] + (
            pattern.formantControl.wire()
            if isinstance(pattern.formantControl, _DexterTimeVar) else '-',
        ) + pattern.noteEffectControlVariables[11:]
    elif name == 'pshift':
        pattern.pshift, pattern.pshiftControl = _note_effect_control(
            value, 'pshift', -24.0, 24.0)
        pattern.noteEffectControlVariables = pattern.noteEffectControlVariables[:11] + (
            pattern.pshiftControl.wire()
            if isinstance(pattern.pshiftControl, _DexterTimeVar) else '-',
        )
    elif name == 'bits':
        pattern.bits, pattern.bitsControl = _event_control(
            value, 'bits', 0.0, 24.0)
    elif name == 'crush':
        pattern.crush, pattern.crushControl = _event_control(
            value, 'crush', 1.0, 128.0)
    elif name == 'oct':
        if pattern.synth == 'sample' or not pattern.degrees:
            raise ValueError('Group.oct applies only to scale-degree note players')
        if isinstance(value, _DexterTimeVar):
            baseOctave = int(round(value.values[0]))
            octaveControl = value
        else:
            baseOctave = int(value)
            octaveControl = None
        oldShift = (pattern.baseOctave - 5) * pattern.degreesPerOctave
        rawNotes = _group_shift_notes(pattern.notes, -oldShift)
        newShift = (baseOctave - 5) * pattern.degreesPerOctave
        pattern.notes = _group_shift_notes(rawNotes, newShift)
        pattern.baseOctave = baseOctave
        pattern.octaveControl = octaveControl
    elif name == 'scale':
        if pattern.synth == 'sample' or not pattern.degrees:
            raise ValueError('Group.scale applies only to scale-degree note players')
        oldShift = (pattern.baseOctave - 5) * pattern.degreesPerOctave
        rawNotes = _group_shift_notes(pattern.notes, -oldShift)
        intervals = _scale_intervals(value)
        pattern.scaleName = intervals
        pattern.degreesPerOctave = len(intervals)
        newShift = (pattern.baseOctave - 5) * pattern.degreesPerOctave
        pattern.notes = _group_shift_notes(rawNotes, newShift)
    elif name == 'amp':
        pattern.amp, pattern.ampControl = _control_value(value, 'amp', 0.0, 1.0)
    elif name == 'pan':
        pattern.pan, pattern.panControl = _control_value(value, 'pan', -1.0, 1.0)
        pattern.mousePan = False
    elif name == 'cutoff':
        pattern.cutoff, pattern.cutoffControl = _control_value(
            value, 'cutoff', 20.0, 20000.0)
        pattern.mouseCutoff = False
    elif name == 'echo':
        pattern.echoBeats, pattern.echoControl = _control_value(
            value, 'echo', 0.0, 64.0)
    elif name == 'delaytime':
        pattern.delayTimeSeconds, pattern.delayTimeControl = _control_value(
            value, 'delaytime', 0.0, 4.0)
    elif name == 'atk':
        pattern.attackSeconds, pattern.attackControl = _event_control(
            value, 'atk', 0.0, 3.0)
    elif name == 'rel':
        pattern.releaseSeconds, pattern.releaseControl = _event_control(
            value, 'rel', 0.0, 3.0)
    elif name == 'reverb':
        if value not in ('freeverb', 'freeverb2', 'gverb', 'none'):
            raise ValueError('reverb must be freeverb, freeverb2, gverb, or none')
        pattern.reverb = value
        pattern.reverbIndex = ('none', 'freeverb', 'freeverb2', 'gverb').index(value)
    elif name in ('room', 'mix', 'damp'):
        result = float(value)
        if result != result or not 0.0 <= result <= 1.0:
            raise ValueError(name + ' must be between 0 and 1')
        if name == 'room':
            pattern.room = result
        elif name == 'mix':
            pattern.mix = result
        else:
            pattern.damp = result
    elif name == 'revtime':
        result = float(value)
        if result != result or not 0.1 <= result <= 10.0:
            raise ValueError('revtime must be between 0.1 and 10 seconds')
        pattern.revtime = result
    elif name == 'spread':
        result = float(value)
        if result != result or not 0.0 <= result <= 100.0:
            raise ValueError('spread must be between 0 and 100')
        pattern.spread = result
    elif name in ('lpf', 'lpr', 'hpf', 'hpr', 'bpf', 'bpr'):
        lower, upper = ((0.05, 1.0) if name in ('lpr', 'hpr', 'bpr')
                        else (0.0, 20000.0))
        normalized, control = _event_control(value, name, lower, upper)
        if name == 'lpf':
            pattern.lpfHz, pattern.lpfControl = normalized, control
        elif name == 'lpr':
            pattern.lpr, pattern.lprControl = normalized, control
        elif name == 'hpf':
            pattern.hpfHz, pattern.hpfControl = normalized, control
        elif name == 'hpr':
            pattern.hpr, pattern.hprControl = normalized, control
        elif name == 'bpf':
            pattern.bpfHz, pattern.bpfControl = normalized, control
        else:
            pattern.bpr, pattern.bprControl = normalized, control
    elif name == 'decay':
        pattern.echoDecayBeats, pattern.echoDecayControl = _event_control(
            value, 'decay', 0.0, 64.0)
    elif name == 'echomix':
        pattern.echoMix, pattern.echoMixControl = _control_value(
            value, 'echomix', 0.0, 1.0)
    elif name == 'feedback':
        if value is None:
            pattern.feedback, pattern.feedbackControl = -1.0, None
        else:
            pattern.feedback, pattern.feedbackControl = _control_value(
                value, 'feedback', 0.0, 0.95)
    elif name == 'bpnoise':
        pattern.bpnoise, pattern.bpnoiseControl = _event_control(
            value, 'bpnoise', 0.0, 10.0)
    elif name == 'swell':
        pattern.swell, pattern.swellControl = _event_control(
            value, 'swell', 0.0, 4.0)
    elif name == 'shape':
        pattern.shape, pattern.shapeControl = _player_effect_control(value, 'shape')
    elif name == 'drive':
        pattern.drive, pattern.driveControl = _player_effect_control(value, 'drive')
    elif name == 'chop':
        pattern.chop, pattern.chopControl = _note_effect_control(
            value, 'chop', 0.0, 32.0)
        pattern.noteEffectControlVariables = pattern.noteEffectControlVariables[:6] + (
            pattern.chopControl.wire()
            if isinstance(pattern.chopControl, _DexterTimeVar) else '-',
            pattern.spinControl.wire()
            if isinstance(pattern.spinControl, _DexterTimeVar) else '-',
        ) + pattern.noteEffectControlVariables[8:]
    elif name == 'spin':
        pattern.spin, pattern.spinControl = _note_effect_control(
            value, 'spin', 0.0, 40.0)
        pattern.noteEffectControlVariables = pattern.noteEffectControlVariables[:6] + (
            pattern.chopControl.wire()
            if isinstance(pattern.chopControl, _DexterTimeVar) else '-',
            pattern.spinControl.wire()
            if isinstance(pattern.spinControl, _DexterTimeVar) else '-',
        ) + pattern.noteEffectControlVariables[8:]
    elif name == 'cut':
        pattern.cut, pattern.cutControl = _note_effect_control(
            value, 'cut', 0.0, 1.0)
        pattern.noteEffectControlVariables = pattern.noteEffectControlVariables[:8] + (
            pattern.cutControl.wire()
            if isinstance(pattern.cutControl, _DexterTimeVar) else '-',
        ) + pattern.noteEffectControlVariables[9:]
    else:
        raise AttributeError('unsupported shared player control ' + name)

class Player:
    def __init__(self, number):
        self.number = number
        self._currentPattern = None
        self._active = False
        self._groupOverrides = {}
        self._follows = None
        self._followers = []
        self._applyingFollow = False
        self._baseUpdate = None
        self._scheduledTransforms = []

    def __getattr__(self, name):
        if name == 'degree':
            if self._currentPattern is None:
                raise ValueError('Assign a pattern to this player before referencing its degree.')
            return _PlayerDegreeReference(self)
        raise AttributeError(name)

    def __setattr__(self, name, value):
        if name == 'degree':
            if not isinstance(value, _PlayerDegreeReference):
                raise TypeError('Player degree references must use another player, e.g. p2.degree = p1.degree.')
            self.follow(value.player)
            return
        self.__dict__[name] = value

    def __rshift__(self, pattern):
        global _dexter_events, _dexter_length, _dexter_slots
        global _dexter_default_touched, _dexter_scale, _dexter_root
        global _dexter_root_control
        global _dexter_sample_controls
        if not isinstance(pattern, PlayerPattern):
            raise TypeError('assign sequence(...) to a player using >>')
        if self._groupOverrides:
            copiedPattern = PlayerPattern.__new__(PlayerPattern)
            copiedPattern.__dict__ = dict(pattern.__dict__)
            for controlName, controlValue in self._groupOverrides.items():
                _set_group_pattern_control(
                    copiedPattern, controlName, controlValue)
            pattern = copiedPattern
        saved = (_dexter_events, _dexter_length, _dexter_slots,
                 _dexter_default_touched, _dexter_scale, _dexter_root,
                 _dexter_root_control)
        _dexter_events = []
        _dexter_length = 1.0
        _dexter_slots = 0
        _dexter_default_touched = False
        try:
            if pattern.scaleName is not None:
                _dexter_scale = _scale_intervals(pattern.scaleName)
            if pattern.rootMidi is not None:
                _dexter_root = pattern.rootMidi
                _dexter_root_control = pattern.rootControl
            play(pattern.notes, step=pattern.step, duration=pattern.duration,
                 velocity=pattern.velocity, offset=pattern.offset,
                 degrees=pattern.degrees, _octave_control=pattern.octaveControl,
                 _base_octave=pattern.baseOctave,
                 _degrees_per_octave=pattern.degreesPerOctave,
                 _attack_control=pattern.attackControl,
                 _release_control=pattern.releaseControl,
                 _attack_default=pattern.attackSeconds,
                  _release_default=pattern.releaseSeconds,
                   _time_multipliers=pattern.timeMultipliers,
                   _allow_repeated_notes=pattern.allowRepeatedNotes,
                   _degree_control=pattern.degreeControl,
                    _root_control=pattern.rootControl,
                    _write_control_tokens=False,
                  strum=pattern.strumControl if pattern.strumControl is not None else pattern.strumBeats,
                   bits=pattern.bitsControl if pattern.bitsControl is not None else pattern.bits,
                   crush=pattern.crushControl if pattern.crushControl is not None else pattern.crush,
                  vibdepth=pattern.vibDepthControl if pattern.vibDepthControl is not None else pattern.vibDepth,
                  slide=pattern.slideControl if pattern.slideControl is not None else pattern.slide,
                  slidefrom=pattern.slideFromControl if pattern.slideFromControl is not None else pattern.slideFrom,
                  slidedelay=pattern.slideDelayControl if pattern.slideDelayControl is not None else pattern.slideDelay,
                  bend=pattern.bendControl if pattern.bendControl is not None else pattern.bend,
                    benddelay=pattern.bendDelayControl if pattern.bendDelayControl is not None else pattern.bendDelay,
                   pshift=pattern.pshiftControl if pattern.pshiftControl is not None else pattern.pshift,
                   chop=pattern.chopControl if pattern.chopControl is not None else pattern.chop,
                    spin=pattern.spinControl if pattern.spinControl is not None else pattern.spin,
                    cut=pattern.cutControl if pattern.cutControl is not None else pattern.cut,
                    coarse=pattern.coarseControl if pattern.coarseControl is not None else pattern.coarse,
                    formant=pattern.formantControl if pattern.formantControl is not None else pattern.formant,
                    _fx_event=pattern.fxEvent, _fx_event_mix=pattern.fxEventMix)
            compiledLength = _dexter_length
            delayPattern = isinstance(pattern.delayControl, _FoxDotFinitePattern)
            if delayPattern:
                delayValues = list(pattern.delayControl)
                if len(_dexter_events) * len(delayValues) > 256:
                    raise ValueError('PDelay is limited to 256 expanded note events per player')
                compiledEvents = []
                for event in _dexter_events:
                    for delayValue in delayValues:
                        compiledEvents.append(
                            event[:6] + (event[6] + delayValue,) + event[7:])
                serializedDelayControl = None
            else:
                compiledEvents = [
                    event[:6] + (event[6] +
                                 (0.0 if pattern.delayControl is not None else pattern.delayBeats),) +
                    event[7:]
                    for event in _dexter_events
                ]
                serializedDelayControl = pattern.delayControl
            spanFactor = pattern.spanFactor
            scaledLength = compiledLength * spanFactor
            if scaledLength != scaledLength or \
                    scaledLength in (float('inf'), float('-inf')) or \
                    not 0.0 < scaledLength <= 4096.0:
                raise ValueError('span-scaled pattern length must be from 0 to 4096 beats')
            if pattern.untilCycles and \
                    scaledLength * pattern.untilCycles > 4096.0:
                raise ValueError(
                    'span times until is limited to 4096 total beats')
            if spanFactor != 1.0:
                scaledEvents = []
                for event in compiledEvents:
                    values = list(event)
                    values[0] *= spanFactor
                    values[1] *= spanFactor
                    values[6] *= spanFactor
                    if (values[0] < 0.0 or values[0] > 4096.0 or
                            values[1] <= 0.0 or values[1] > 4096.0 or
                            values[6] < 0.0 or values[6] > 15.0):
                        raise ValueError(
                            'span-scaled event timing exceeds player bounds')
                    scaledEvents.append(tuple(values))
                compiledEvents = scaledEvents
                if isinstance(serializedDelayControl, _DexterTimeVar):
                    scaledDelayValues = [
                        value * spanFactor
                        for value in serializedDelayControl.values]
                    scaledDelayDurations = [
                        value * spanFactor
                        for value in serializedDelayControl.durations]
                    if any(value < 0.0 or value > 8.0
                           for value in scaledDelayValues) or \
                            any(value <= 0.0 or value > 4096.0
                                for value in scaledDelayDurations):
                        raise ValueError(
                            'span-scaled delay automation exceeds its timing bounds')
                    serializedDelayControl = _DexterTimeVar(
                        scaledDelayValues, scaledDelayDurations,
                        serializedDelayControl.linear)
            compiledLength = scaledLength
        finally:
            _dexter_events, _dexter_length, _dexter_slots, _dexter_default_touched = saved[:4]
            _dexter_scale, _dexter_root = saved[4], saved[5]
            _dexter_root_control = saved[6]
        playerIndex = self.number - 1
        if not 0 <= playerIndex < 8:
            raise ValueError('player number must be 1..8')
        synthIndex = (_DEXTER_BUILTIN_SYNTHS.index(pattern.synth)
                      if pattern.synth in _DEXTER_BUILTIN_SYNTHS else
                      len(_DEXTER_BUILTIN_SYNTHS) +
                      _dexter_user_synth_names.index(pattern.synth))
        if pattern.synth == 'sample':
            requests = []
            adjusted = []
            assignedMidiIntervals = []
            (selection, rates, gate, positions, sampleControl, rateControl,
             symbolEvents, sampleStart, sampleEnd, sampleLoop) = pattern.sampleSpec
            symbolsByPosition = {}
            for symbolEvent in symbolEvents:
                symbolsByPosition.setdefault(symbolEvent[1], []).append(symbolEvent)
            for event in compiledEvents:
                sourcePosition = event[8]
                chordIndex = event[9]
                symbol, position, sampleOverride = \
                    symbolsByPosition[sourcePosition][chordIndex]
                symbol = ord(symbol)
                sampleIndex = (sampleOverride if sampleOverride is not None else
                               _sample_timevar_value(sampleControl, event[0])
                               if sampleControl is not None else
                               _sample_value(selection, position, event[0], 'sample'))
                playbackRate = float(_sample_value(rates, position, event[0], 'rate'))
                if int(sampleIndex) != sampleIndex or not -1000000 <= sampleIndex <= 1000000:
                    raise ValueError('sample selection must be an integer from -1000000 to 1000000')
                if playbackRate != playbackRate or not 0.0625 <= abs(playbackRate) <= 8.0:
                    raise ValueError('sample rate magnitude must be 0.0625 to 8; negative plays backwards')
                sliceStart = float(_sample_value(sampleStart, position, event[0], 'start'))
                sliceEnd = float(_sample_value(sampleEnd, position, event[0], 'end'))
                if not 0.0 <= sliceStart < sliceEnd <= 1.0:
                    raise ValueError(
                        'sample start/end must satisfy 0 <= start < end <= 1 at every hit')
                requests.append((symbol, int(sampleIndex), playbackRate, int(gate),
                                 sliceStart, sliceEnd, int(sampleLoop)))
                note = list(event)
                baseMidiNote = {120: 36, 88: 36, 111: 38, 79: 38,
                                45: 42, 61: 46, 42: 39}.get(symbol, symbol)
                startBeat = event[0] + event[6]
                endBeat = startBeat + event[1]
                candidates = list(range(baseMidiNote, 128)) + list(range(baseMidiNote - 1, -1, -1))
                midiNote = None
                for candidate in candidates:
                    if all(candidate != oldNote or startBeat >= oldEnd - 1e-9 or
                           oldStart >= endBeat - 1e-9
                           for oldNote, oldStart, oldEnd in assignedMidiIntervals):
                        midiNote = candidate
                        break
                if midiNote is None:
                    raise ValueError('sample layers exceed the available MIDI pitch range')
                assignedMidiIntervals.append((midiNote, startBeat, endBeat))
                note[2] = midiNote
                adjusted.append(tuple(note))
            compiledEvents = adjusted
            _dexter_sample_events[playerIndex] = requests
            _dexter_sample_base_events[playerIndex] = list(requests)
            _dexter_sample_controls[playerIndex] = (
                sampleControl.wire() if sampleControl is not None else '-',
                rateControl.wire() if rateControl is not None else '-')
        _dexter_synth_controls[playerIndex] = pattern.synthControls
        _dexter_player_effect_chains[playerIndex] = tuple(pattern.playerEffects)
        _dexter_player_effect_indices[playerIndex] = pattern.playerEffectUserIndex
        _dexter_effect_control_values[playerIndex] = pattern.playerEffectControlValues
        _dexter_effect_control_variables[playerIndex] = pattern.effectControlVariables
        _dexter_note_effect_control_variables[playerIndex] = \
            pattern.noteEffectControlVariables
        _dexter_bitcrusher_controls[playerIndex] = (
            pattern.bits, pattern.bitsControl.wire()
            if isinstance(pattern.bitsControl, _DexterTimeVar) else '-',
            pattern.crush, pattern.crushControl.wire()
            if isinstance(pattern.crushControl, _DexterTimeVar) else '-')
        _dexter_updates[playerIndex] = (False, _dexter_bpm, compiledLength,
                                        compiledEvents, synthIndex, pattern.amp,
                                        pattern.pan, pattern.cutoff, pattern.echoBeats,
                                        pattern.delayTimeSeconds, pattern.mousePan, pattern.mouseCutoff,
                                        pattern.attackSeconds, pattern.releaseSeconds, pattern.ampControl,
                                        pattern.panControl, pattern.cutoffControl,
                                        pattern.echoControl, pattern.delayTimeControl,
                                        pattern.reverbIndex, pattern.mix, pattern.room, pattern.damp,
                                        pattern.revtime, pattern.spread,
                                         pattern.lpfHz, pattern.lpr, pattern.hpfHz, pattern.hpr,
                                         pattern.bpfHz, pattern.bpr,
                                         pattern.lpfControl, pattern.lprControl,
                                         pattern.hpfControl, pattern.hprControl,
                                         pattern.bpfControl, pattern.bprControl, pattern.echoDecayBeats, pattern.echoDecayControl,
                                         pattern.echoMix, pattern.echoMixControl, pattern.feedback, pattern.feedbackControl, serializedDelayControl, pattern.synthRate,
                                         pattern.bpnoise, pattern.bpnoiseControl, pattern.swell, pattern.swellControl,
                                         pattern.shape, pattern.shapeControl, pattern.drive, pattern.driveControl,
                                         _dexter_swing_seconds,
                                          pattern.untilCycles,
                                          pattern.chanceProbability,
                                          pattern.chanceSeed,
                                          pattern.barLoaf,
                                          pattern.barOnMask)
        if _dexter_swim_context is not None:
            _dexter_record_swim_update(playerIndex)
        else:
            _dexter_unregister_swim_player(playerIndex)
        if playerIndex == 0:
            _dexter_default_touched = False
        self._currentPattern = pattern
        self._baseUpdate = _dexter_updates[playerIndex]
        if self._scheduledTransforms:
            self._apply_scheduled_transform()
        if self._follows is not None and not self._applyingFollow:
            self._copy_followed_degree(self._follows)
        self._refresh_followers()
        self._active = True
        return self

    def _apply_sample_stutter(self, operations):
        base = self._baseUpdate
        pattern = self._currentPattern
        playerIndex = self.number - 1
        if any(operation[0] != 'stutter' for operation in operations):
            raise ValueError('Sample players currently support scheduled stutter only.')
        events = list(base[3])
        requests = list(_dexter_sample_base_events.get(playerIndex, ()))
        if not events or len(events) != len(requests):
            raise ValueError('Sample stutter needs matching playable hits and sample requests.')
        if (pattern.strumControl is not None or pattern.strumBeats != 0.0 or
                pattern.delayControl is not None or pattern.delayBeats != 0.0):
            raise ValueError('Sample stutter currently needs unstrummed hits without per-note delay.')
        baseLength = float(base[2])
        if not 0.0 < baseLength <= 4096.0:
            raise ValueError('Sample stutter phrase length must be between 0 and 4096 beats.')
        def hitsAt(beat):
            phase = float(beat) % baseLength
            hits = []
            for event, request in zip(events, requests):
                start = (float(event[0]) + float(event[6])) % baseLength
                distance = ((start - phase + baseLength * 0.5) %
                            baseLength) - baseLength * 0.5
                if abs(distance) <= 1e-8:
                    hits.append((event, request))
            return hits

        schedules = [
            self._compile_scheduled_operation(
                operation, baseLength, len(events))
            for operation in operations
        ]
        longestPeriod = max(schedule['period'] for schedule in schedules)
        commonLength = None
        maxMultiplier = max(1, int(4096.0 / longestPeriod))
        for multiplier in range(1, maxMultiplier + 1):
            candidate = longestPeriod * multiplier
            if all(abs(candidate / schedule['period'] -
                       round(candidate / schedule['period'])) <= 1e-8
                   for schedule in schedules):
                commonLength = candidate
                break
        if commonLength is None:
            raise ValueError('Combined sample stutters do not form a repeating phrase within 4096 beats.')
        cycles = round(commonLength / baseLength)
        if (cycles < 1 or
                abs(commonLength - cycles * baseLength) > 1e-7):
            raise ValueError('Combined sample stutters do not align with the drum pattern.')

        scheduledBeats = []
        for scheduleIndex, schedule in enumerate(schedules):
            localCycles = round(commonLength / schedule['period'])
            callLimit = (len(schedule['calls']) - 1
                         if schedule['closureAtPeriod'] and
                         schedule['method'] != 'stutter'
                         else len(schedule['calls']))
            for localCycle in range(localCycles):
                cycleOffset = localCycle * schedule['period']
                for callIndex in range(callLimit):
                    beat = cycleOffset + schedule['calls'][callIndex]
                    if beat >= commonLength - 1e-8:
                        if (schedule['closureAtPeriod'] and
                                schedule['method'] == 'stutter' and
                                abs(beat - commonLength) <= 1e-8):
                            beat = 0.0
                        else:
                            continue
                    scheduledBeats.append((beat, scheduleIndex))
                    if len(scheduledBeats) > 256:
                        raise ValueError('Combined sample stutters exceed 256 scheduled calls.')
        scheduledBeats.sort(key=lambda item: (item[0], item[1]))
        stutterCalls = [
            (beat, scheduleIndex, hitsAt(beat))
            for beat, scheduleIndex in scheduledBeats
        ]
        extraCount = sum(
            len(hits) * (schedules[scheduleIndex]['amount'] - 1)
            for _, scheduleIndex, hits in stutterCalls)
        if len(events) * cycles + extraCount > 256:
            raise ValueError('Sample stutter expands beyond the 256-event limit; use fewer hits, fewer triggers, or a smaller stutter count.')

        outputPairs = []
        for cycleIndex in range(cycles):
            cycleOffset = cycleIndex * baseLength
            for event, request in zip(events, requests):
                repeatedEvent = list(event)
                repeatedEvent[0] = float(event[0]) + cycleOffset
                outputPairs.append((tuple(repeatedEvent), request))

        hitStarts = sorted(set(
            (float(event[0]) + float(event[6])) % baseLength
            for event in events))
        for scheduledBeat, scheduleIndex, hits in stutterCalls:
            if not hits:
                continue
            amount = schedules[scheduleIndex]['amount']
            callBeat = scheduledBeat % commonLength
            phase = callBeat % baseLength
            nextStarts = [start for start in hitStarts
                          if start > phase + 1e-8]
            nextHit = (nextStarts[0] if nextStarts else
                       hitStarts[0] + baseLength)
            remaining = nextHit - phase
            if remaining <= 1e-9:
                continue
            spacing = remaining / float(amount)
            for event, request in hits:
                for repeatIndex in range(1, amount):
                    repeatedEvent = list(event)
                    repeatedStart = (
                        callBeat + spacing * repeatIndex) % commonLength
                    repeatedEvent[0] = repeatedStart - float(event[6])
                    repeatedEvent[1] = min(float(event[1]), spacing)
                    outputPairs.append((tuple(repeatedEvent), request))

        outputPairs.sort(
            key=lambda item: float(item[0][0]) + float(item[0][6]))
        expanded = list(base)
        expanded[2] = commonLength
        expanded[3] = [event for event, _ in outputPairs]
        _dexter_updates[playerIndex] = tuple(expanded)
        _dexter_sample_events[playerIndex] = [
            request for _, request in outputPairs]

    def _compile_scheduled_operation(self, operation, baseLength, eventCount):
        (method, amount, intervals, intervalRange, phase, repeatCycle,
         scheduleKey, explicitCycle) = operation
        calls = []
        elapsed = 0.0
        cycles = 0
        reverseState = False
        rotation = 0
        shuffleOrders = []
        if explicitCycle:
            for cycleIndex in range(1, 257):
                callBeat = (
                    float(phase[(cycleIndex - 1) % len(phase)]) +
                    (cycleIndex - 1) * float(repeatCycle))
                calls.append(callBeat)
                if method == 'reverse':
                    reverseState = not reverseState
                elif method == 'rotate':
                    rotation = (rotation + amount) % eventCount
                elif method == 'shuffle':
                    shuffleOrders.append(list(
                        PShuf(_FoxDotFinitePattern(list(range(eventCount))))))
                elapsed = cycleIndex * float(repeatCycle)
                if elapsed > 4096.0:
                    break
                candidateCycles = round(elapsed / baseLength)
                aligned = abs(elapsed - candidateCycles * baseLength) <= 1e-8
                reset = (
                    not reverseState if method == 'reverse' else
                    rotation == 0 if method == 'rotate' else
                    True)
                if (cycleIndex % len(phase) != 0 or
                        candidateCycles < 1 or not aligned or not reset):
                    continue
                if (method == 'stutter' and
                        eventCount * candidateCycles +
                        len(calls) * (amount - 1) > 256):
                    continue
                elapsed = candidateCycles * baseLength
                cycles = candidateCycles
                return {
                    'method': method,
                    'amount': amount,
                    'calls': tuple(calls),
                    'period': elapsed,
                    'shuffleOrders': tuple(shuffleOrders),
                    'closureAtPeriod': False,
                }
            raise ValueError('Scheduled operation could not form a bounded repeating phrase; use a shorter cycle or another interval.')
        for index in range(256):
            elapsed += float(intervals[index % len(intervals)])
            calls.append(elapsed)
            if elapsed > 4096.0:
                break
            if method == 'reverse':
                reverseState = not reverseState
            elif method == 'rotate':
                rotation = (rotation + amount) % eventCount
            elif method == 'shuffle':
                shuffleOrders.append(list(
                    PShuf(_FoxDotFinitePattern(list(range(eventCount))))))
            candidateCycles = round(elapsed / baseLength)
            aligned = abs(elapsed - candidateCycles * baseLength) <= 1e-8
            reset = (
                not reverseState if method == 'reverse' else
                rotation == 0 if method == 'rotate' else
                True)
            if candidateCycles < 1 or not reset:
                continue
            if not aligned:
                previousElapsed = (
                    elapsed - float(intervals[index % len(intervals)]))
                lowInterval, highInterval = intervalRange
                lowCyclesValue = (
                    previousElapsed + lowInterval) / baseLength
                lowCycles = int(lowCyclesValue)
                if lowCycles < lowCyclesValue - 1e-9:
                    lowCycles += 1
                highCycles = int(
                    (previousElapsed + highInterval + 1e-9) / baseLength)
                eventBudget = 256
                if method == 'stutter':
                    eventBudget -= len(calls) * (amount - 1)
                maxCycles = min(
                    int(4096.0 / baseLength),
                    max(0, eventBudget // max(1, eventCount)))
                highCycles = min(highCycles, maxCycles)
                if lowCycles <= highCycles:
                    targetCycles = max(
                        lowCycles, min(highCycles, candidateCycles))
                    adjustedInterval = (
                        targetCycles * baseLength - previousElapsed)
                    if (lowInterval - 1e-9 <= adjustedInterval <=
                            highInterval + 1e-9):
                        elapsed = targetCycles * baseLength
                        calls[-1] = elapsed
                        aligned = True
                        candidateCycles = targetCycles
            if aligned:
                elapsed = candidateCycles * baseLength
                calls[-1] = elapsed
                cycles = candidateCycles
                break
        if not calls or elapsed > 4096.0 or cycles < 1:
            raise ValueError('Scheduled operation could not form a bounded repeating phrase; use a shorter pattern or another interval.')
        if (method == 'stutter' and
                eventCount * cycles + len(calls) * (amount - 1) > 256):
            raise ValueError('Scheduled stutter expands beyond the 256-event limit; use fewer notes, fewer triggers, or a smaller count.')
        return {
            'method': method,
            'amount': amount,
            'calls': tuple(calls),
            'period': elapsed,
            'shuffleOrders': tuple(shuffleOrders),
            'closureAtPeriod': True,
        }

    def _apply_stacked_scheduled_transforms(self):
        pattern = self._currentPattern
        base = self._baseUpdate
        if pattern is None or base is None:
            raise ValueError('Assign a note pattern before scheduling player operations.')
        if pattern.synth == 'sample':
            raise ValueError('Sample players currently support scheduled stutter only.')
        if (pattern.octaveControl is not None or
                pattern.strumControl is not None or
                pattern.strumBeats != 0.0 or
                pattern.delayControl is not None or
                pattern.delayBeats != 0.0):
            raise ValueError('Scheduled player operations require fixed-octave, unstrummed notes without per-note delay.')

        def noteItems(value):
            if isinstance(value, _FoxDotChord):
                return [value]
            if isinstance(value, (list, tuple, _FoxDotFinitePattern)):
                return list(value)
            return [value]

        notes = noteItems(pattern.notes)
        if (not notes or len(notes) > 256 or
                any(isinstance(note, bool) or not isinstance(note, (int, float))
                    for note in notes)):
            raise ValueError('Scheduled player operations need a dense, monophonic numeric degree pattern.')
        events = list(base[3])
        if len(events) != len(notes):
            raise ValueError('Scheduled player operations need exactly one note event per pattern step.')
        byPosition = {}
        for event in events:
            position = event[8]
            if (isinstance(position, bool) or not isinstance(position, int) or
                    not 0 <= position < len(notes) or event[9] != 0 or
                    position in byPosition):
                raise ValueError('Scheduled player operations need one ungrouped note at each pattern step.')
            byPosition[position] = event
        if len(byPosition) != len(notes):
            raise ValueError('Scheduled player operations cannot move notes into rests.')

        baseLength = float(base[2])
        if not 0.0 < baseLength <= 4096.0:
            raise ValueError('Scheduled phrase length must be between 0 and 4096 beats.')
        operations = [
            self._compile_scheduled_operation(
                operation, baseLength, len(events))
            for operation in self._scheduledTransforms
        ]
        longestPeriod = max(operation['period'] for operation in operations)
        commonLength = None
        maxMultiplier = max(1, int(4096.0 / longestPeriod))
        for multiplier in range(1, maxMultiplier + 1):
            candidate = longestPeriod * multiplier
            if all(abs(candidate / operation['period'] -
                       round(candidate / operation['period'])) <= 1e-8
                   for operation in operations):
                commonLength = candidate
                break
        if commonLength is None:
            raise ValueError('Combined schedules do not form a repeating phrase within 4096 beats.')
        baseCycles = round(commonLength / baseLength)
        if (baseCycles < 1 or
                abs(commonLength - baseCycles * baseLength) > 1e-7):
            raise ValueError('Combined schedules do not align with the player pattern.')

        triggers = []
        for operationIndex, operation in enumerate(operations):
            localCycles = round(commonLength / operation['period'])
            method = operation['method']
            callLimit = (len(operation['calls']) - 1
                         if operation['closureAtPeriod'] and
                         method != 'stutter' else len(operation['calls']))
            for localCycle in range(localCycles):
                cycleOffset = localCycle * operation['period']
                for callIndex in range(callLimit):
                    beat = cycleOffset + operation['calls'][callIndex]
                    if beat >= commonLength - 1e-8:
                        if (operation['closureAtPeriod'] and
                                method == 'stutter' and
                                abs(beat - commonLength) <= 1e-8):
                            beat = 0.0
                        else:
                            continue
                    triggers.append((beat, operationIndex, callIndex))
                    if len(triggers) > 256:
                        raise ValueError('Combined schedules exceed 256 scheduled calls; lengthen intervals or use fewer operations.')
        triggers.sort(key=lambda item: (item[0], item[1], item[2]))
        stutterCalls = [
            trigger for trigger in triggers
            if operations[trigger[1]]['method'] == 'stutter'
        ]
        stutterExtraEvents = sum(
            operations[operationIndex]['amount'] - 1
            for _, operationIndex, _ in stutterCalls)
        if len(events) * baseCycles + stutterExtraEvents > 256:
            raise ValueError('Combined scheduled operations exceed the 256-event limit; use a shorter phrase, fewer calls, or smaller stutter counts.')

        states = []
        for operation in operations:
            if operation['method'] == 'reverse':
                states.append(False)
            elif operation['method'] == 'rotate':
                states.append(0)
            elif operation['method'] == 'shuffle':
                states.append(list(operation['shuffleOrders'][-1]))
            else:
                states.append(None)

        outputEvents = []
        triggerIndex = 0
        for cycleIndex in range(baseCycles):
            cycleOffset = cycleIndex * baseLength
            for position in range(len(notes)):
                event = byPosition[position]
                eventBeat = (cycleOffset + float(event[0]) +
                             float(event[6]))
                while (triggerIndex < len(triggers) and
                       triggers[triggerIndex][0] <= eventBeat + 1e-9):
                    _, operationIndex, callIndex = triggers[triggerIndex]
                    operation = operations[operationIndex]
                    method = operation['method']
                    if method == 'reverse':
                        states[operationIndex] = not states[operationIndex]
                    elif method == 'rotate':
                        states[operationIndex] = (
                            states[operationIndex] + operation['amount']
                        ) % len(notes)
                    elif method == 'shuffle':
                        states[operationIndex] = list(
                            operation['shuffleOrders'][callIndex])
                    triggerIndex += 1

                sourcePosition = position
                for operationIndex, operation in enumerate(operations):
                    method = operation['method']
                    if method == 'reverse' and states[operationIndex]:
                        sourcePosition = len(notes) - 1 - sourcePosition
                    elif method == 'rotate':
                        sourcePosition = (
                            sourcePosition - states[operationIndex]
                        ) % len(notes)
                    elif method == 'shuffle':
                        sourcePosition = states[operationIndex][sourcePosition]
                repeatedEvent = list(event)
                repeatedEvent[0] = float(event[0]) + cycleOffset
                repeatedEvent[2] = byPosition[sourcePosition][2]
                outputEvents.append(tuple(repeatedEvent))

        stepStarts = sorted(set(
            (float(event[0]) + float(event[6])) % baseLength
            for event in events))
        for beat, operationIndex, _ in stutterCalls:
            amount = operations[operationIndex]['amount']
            callBeat = beat % commonLength
            phase = callBeat % baseLength
            previousEvents = [
                event for event in outputEvents
                if float(event[0]) + float(event[6]) <= callBeat + 1e-9
            ]
            if previousEvents:
                event = previousEvents[-1]
            else:
                event = outputEvents[-1]
            nextStarts = [start for start in stepStarts
                          if start > phase + 1e-8]
            nextStart = (nextStarts[0] if nextStarts else
                         stepStarts[0] + baseLength)
            remaining = nextStart - phase
            if remaining <= 1e-9:
                continue
            spacing = remaining / float(amount)
            for repeatIndex in range(1, amount):
                repeatedEvent = list(event)
                repeatedStart = (
                    callBeat + spacing * repeatIndex) % commonLength
                repeatedEvent[0] = repeatedStart - float(event[6])
                repeatedEvent[1] = min(float(event[1]), spacing)
                outputEvents.append(tuple(repeatedEvent))
        outputEvents.sort(
            key=lambda event: float(event[0]) + float(event[6]))
        if len(outputEvents) > 256:
            raise ValueError('Combined scheduled operations exceed the 256-event limit.')
        expanded = list(base)
        expanded[2] = commonLength
        expanded[3] = outputEvents
        _dexter_updates[self.number - 1] = tuple(expanded)

    def _apply_scheduled_transform(self):
        pattern = self._currentPattern
        base = self._baseUpdate
        if pattern is None or base is None:
            raise ValueError('Assign a note pattern before scheduling a player transform.')
        if pattern.synth == 'sample':
            self._apply_sample_stutter(self._scheduledTransforms)
            return
        if (len(self._scheduledTransforms) > 1 or
                self._scheduledTransforms[0][5] is not None or
                self._scheduledTransforms[0][6] is not None):
            self._apply_stacked_scheduled_transforms()
            return
        if (pattern.octaveControl is not None or pattern.strumControl is not None or
                pattern.strumBeats != 0.0 or pattern.delayControl is not None or
                pattern.delayBeats != 0.0):
            raise ValueError('Scheduled player operations currently require fixed-octave, unstrummed notes without per-note delay.')

        def noteItems(value):
            if isinstance(value, _FoxDotChord):
                return [value]
            if isinstance(value, (list, tuple, _FoxDotFinitePattern)):
                return list(value)
            return [value]

        notes = noteItems(pattern.notes)
        if (not notes or len(notes) > 256 or
                any(isinstance(note, bool) or not isinstance(note, (int, float))
                    for note in notes)):
            raise ValueError('Scheduled player operations currently need a dense, monophonic numeric degree pattern (no rests or chords).')
        events = list(base[3])
        if len(events) != len(notes):
            raise ValueError('Scheduled player operations need exactly one note event per pattern step.')
        byPosition = {}
        for event in events:
            position = event[8]
            if (isinstance(position, bool) or not isinstance(position, int) or
                    not 0 <= position < len(notes) or event[9] != 0 or
                    position in byPosition):
                raise ValueError('Scheduled player operations currently need one ungrouped note at each pattern step.')
            byPosition[position] = event
        if len(byPosition) != len(notes):
            raise ValueError('Scheduled player operations cannot move notes into rests; use a dense degree pattern.')

        transform, amount, intervals, intervalRange = \
            self._scheduledTransforms[0][:4]
        baseLength = float(base[2])
        if not 0.0 < baseLength <= 4096.0:
            raise ValueError('Scheduled transform phrase length must be between 0 and 4096 beats.')
        calls = []
        elapsed = 0.0
        cycles = 0
        reverseState = False
        rotation = 0
        shuffleOrders = []
        for index in range(256):
            elapsed += float(intervals[index % len(intervals)])
            calls.append(elapsed)
            if elapsed > 4096.0:
                break
            if transform == 'reverse':
                reverseState = not reverseState
            elif transform == 'rotate':
                rotation = (rotation + amount) % len(notes)
            elif transform == 'shuffle':
                shuffleOrders.append(list(
                    PShuf(_FoxDotFinitePattern(list(range(len(notes)))))))
            candidateCycles = round(elapsed / baseLength)
            aligned = abs(elapsed - candidateCycles * baseLength) <= 1e-8
            reset = (
                not reverseState if transform == 'reverse' else
                rotation == 0 if transform == 'rotate' else
                True)
            if candidateCycles >= 1 and reset:
                if not aligned:
                    previousElapsed = elapsed - float(intervals[index % len(intervals)])
                    lowInterval, highInterval = intervalRange
                    lowCyclesValue = (previousElapsed + lowInterval) / baseLength
                    lowCycles = int(lowCyclesValue)
                    if lowCycles < lowCyclesValue - 1e-9:
                        lowCycles += 1
                    highCycles = int(
                        (previousElapsed + highInterval + 1e-9) / baseLength)
                    eventBudget = 256
                    if transform == 'stutter':
                        eventBudget -= len(calls) * (amount - 1)
                    maxCycles = min(
                        int(4096.0 / baseLength),
                        max(0, eventBudget // len(events)))
                    highCycles = min(highCycles, maxCycles)
                    if lowCycles <= highCycles:
                        targetCycles = max(
                            lowCycles, min(highCycles, candidateCycles))
                        adjustedInterval = (
                            targetCycles * baseLength - previousElapsed)
                        if lowInterval - 1e-9 <= adjustedInterval <= highInterval + 1e-9:
                            elapsed = targetCycles * baseLength
                            calls[-1] = elapsed
                            aligned = True
                            candidateCycles = targetCycles
                if aligned:
                    cycles = candidateCycles
                    break
        if (not calls or elapsed > 4096.0 or cycles < 1):
            raise ValueError('Scheduled transform could not form a bounded repeating phrase under the 256-event limit; use a shorter phrase or another interval.')
        scheduledExtraEvents = (
            len(calls) * (amount - 1) if transform == 'stutter' else 0)
        if len(events) * cycles + scheduledExtraEvents > 256:
            raise ValueError('Scheduled transform expands beyond the 256-event limit; use a shorter phrase or fewer note steps.')

        outputEvents = []
        callIndex = 0
        reverseState = False
        rotation = 0
        shuffleOrder = shuffleOrders[-1] if shuffleOrders else None
        for cycleIndex in range(cycles):
            cycleOffset = cycleIndex * baseLength
            for position in range(len(notes)):
                event = byPosition[position]
                eventBeat = cycleOffset + float(event[0])
                while callIndex < len(calls) and calls[callIndex] <= eventBeat + 1e-9:
                    if transform == 'reverse':
                        reverseState = not reverseState
                    elif transform == 'rotate':
                        rotation = (rotation + amount) % len(notes)
                    elif transform == 'shuffle':
                        shuffleOrder = shuffleOrders[callIndex]
                    callIndex += 1
                sourcePosition = (
                    len(notes) - 1 - position if reverseState else
                    (position - rotation) % len(notes) if transform == 'rotate' else
                    shuffleOrder[position] if transform == 'shuffle' else
                    position)
                repeatedEvent = list(event)
                repeatedEvent[0] = float(event[0]) + cycleOffset
                repeatedEvent[2] = byPosition[sourcePosition][2]
                outputEvents.append(tuple(repeatedEvent))

        if transform == 'stutter':
            stepStarts = sorted(
                ((float(event[0]), event) for event in byPosition.values()),
                key=lambda item: item[0])
            for scheduledBeat in calls:
                callBeat = scheduledBeat % elapsed
                phase = callBeat % baseLength
                selectedIndex = len(stepStarts) - 1
                for stepIndex, (stepBeat, _) in enumerate(stepStarts):
                    if stepBeat <= phase + 1e-9:
                        selectedIndex = stepIndex
                    else:
                        break
                stepBeat, event = stepStarts[selectedIndex]
                if phase + 1e-9 < stepBeat:
                    nextStepBeat = stepStarts[0][0] + baseLength
                    remaining = nextStepBeat - phase
                elif selectedIndex + 1 < len(stepStarts):
                    nextStepBeat = stepStarts[selectedIndex + 1][0]
                    remaining = nextStepBeat - phase
                else:
                    nextStepBeat = stepStarts[0][0] + baseLength
                    remaining = nextStepBeat - phase
                if remaining <= 1e-9:
                    remaining = baseLength / len(stepStarts)
                spacing = remaining / float(amount)
                for repeatIndex in range(1, amount):
                    repeatedEvent = list(event)
                    repeatedEvent[0] = (callBeat + spacing * repeatIndex) % elapsed
                    repeatedEvent[1] = min(float(event[1]), spacing)
                    outputEvents.append(tuple(repeatedEvent))
                    if len(outputEvents) > 256:
                        raise ValueError('Scheduled stutter expands beyond the 256-event limit; use fewer notes, fewer triggers, or a smaller stutter count.')
            outputEvents.sort(key=lambda event: float(event[0]))

        expanded = list(base)
        expanded[2] = elapsed
        expanded[3] = outputEvents
        _dexter_updates[self.number - 1] = tuple(expanded)

    def _set_scheduled_transform(self, method, amount, intervals,
                                 intervalRange=None, phase=0.0,
                                 repeatCycle=None, ident=None):
        if self._currentPattern is None or self._baseUpdate is None:
            raise ValueError('Assign a player pattern before scheduling a transform.')
        if self._follows is not None or self._followers:
            raise ValueError('Scheduled transforms and degree-follow relationships cannot be combined on the same player yet.')
        if (method in {'reverse', 'shuffle'} and
                (isinstance(amount, bool) or amount != 1)) or (
                method == 'rotate' and
                (isinstance(amount, bool) or not isinstance(amount, int) or
                 not -256 <= amount <= 256)) or (
                method == 'stutter' and
                (isinstance(amount, bool) or not isinstance(amount, int) or
                 not 1 <= amount <= 16)):
            raise ValueError('Rotate amount must be -256 to 256, stutter count 1 to 16, and reverse/shuffle take no amount.')
        if method not in {'reverse', 'rotate', 'shuffle', 'stutter'}:
            raise ValueError('Embedded scheduled transforms support reverse, rotate, shuffle, and stutter.')
        if intervalRange is None:
            intervalRange = (min(intervals), max(intervals))
        if repeatCycle is not None:
            if (isinstance(repeatCycle, bool) or
                    not isinstance(repeatCycle, (int, float)) or
                    repeatCycle != repeatCycle or
                    repeatCycle in (float('inf'), float('-inf')) or
                    not 0.05 <= repeatCycle <= 4096.0):
                raise ValueError('Schedule cycle must be a finite interval from 0.05 to 4096 beats.')
            repeatCycle = float(repeatCycle)
        phaseValues = (tuple(phase) if isinstance(phase, (tuple, list))
                       else (phase,))
        if not phaseValues:
            raise ValueError('A scheduled cycle needs at least one phase offset.')
        for phaseValue in phaseValues:
            if (isinstance(phaseValue, bool) or
                    not isinstance(phaseValue, (int, float)) or
                    phaseValue != phaseValue or
                    phaseValue in (float('inf'), float('-inf')) or
                    phaseValue < 0.0 or
                    (repeatCycle is not None and
                     phaseValue >= repeatCycle)):
                raise ValueError('Scheduled cycle offsets must be finite and within their cycle.')
        if ident is not None:
            if isinstance(ident, bool) or not isinstance(ident, (str, int)):
                raise ValueError('Schedule ident must be a short string or integer.')
            ident = str(ident)
            if (not ident or len(ident) > 64 or
                    any(not (character.isalnum() or character in '_-')
                        for character in ident)):
                raise ValueError('Schedule ident may contain only letters, digits, underscore, and hyphen.')
        existingIndex = None
        for index in range(len(self._scheduledTransforms)):
            if (self._scheduledTransforms[index][0] == method and
                    self._scheduledTransforms[index][6] == ident):
                existingIndex = index
                break
        operation = (method, amount, tuple(intervals), tuple(intervalRange),
                     tuple(float(value) for value in phaseValues),
                     repeatCycle, ident,
                     repeatCycle is not None)
        previous = (self._scheduledTransforms[existingIndex]
                    if existingIndex is not None else None)
        if existingIndex is None:
            self._scheduledTransforms.append(operation)
        else:
            self._scheduledTransforms[existingIndex] = operation
        try:
            self._apply_scheduled_transform()
        except Exception:
            if existingIndex is None:
                self._scheduledTransforms.pop()
            else:
                self._scheduledTransforms[existingIndex] = previous
            raise

    def every(self, occurrence, command, *args, **kwargs):
        cycle = kwargs.pop('cycle', None)
        ident = kwargs.pop('ident', None)
        if kwargs or len(args) > 1:
            raise ValueError('Embedded .every() accepts one transform amount and the optional cycle= and ident= arguments.')
        if command not in {'reverse', 'rotate', 'shuffle', 'stutter'}:
            raise ValueError("Embedded .every() supports 'reverse', 'rotate', 'shuffle', and 'stutter'.")
        if (isinstance(occurrence, bool) or
                not isinstance(occurrence, (int, float)) or
                occurrence != occurrence or occurrence in (float('inf'), float('-inf'))):
            raise ValueError('.every() occurrence must be a finite number.')
        amount = args[0] if args else (2 if command == 'stutter' else 1)
        if cycle is None:
            if not 0.05 <= occurrence <= 4096.0:
                raise ValueError('.every() interval must be from 0.05 to 4096 beats.')
            intervals = [float(occurrence)]
            intervalRange = (float(occurrence), float(occurrence))
            phase = (0.0,)
        else:
            if (isinstance(cycle, bool) or
                    not isinstance(cycle, (int, float)) or
                    cycle != cycle or cycle in (float('inf'), float('-inf')) or
                    not 0.05 <= cycle <= 4096.0):
                raise ValueError('.every() cycle must be a finite interval from 0.05 to 4096 beats.')
            if not 0.0 <= occurrence < cycle:
                raise ValueError('.every() cycle offset must be at least zero and less than cycle.')
            intervals = [float(cycle)]
            intervalRange = (float(cycle), float(cycle))
            phase = (float(occurrence),)
        self._set_scheduled_transform(
            command, amount, intervals, intervalRange,
            phase=phase, repeatCycle=cycle, ident=ident)
        return self

    def _random_transform_seed(self, command, ident):
        seed = (_dexter_shuffle_seed ^
                ((self.number * 2654435761) & 0xffffffff)) & 0xffffffff
        salt = str(command) + ':' + ('' if ident is None else str(ident))
        for index in range(len(salt)):
            seed = (seed ^ (
                ord(salt[index]) * (index + 1) * 16777619)) & 0xffffffff
        return seed

    def _random_transform_intervals(self, low, high, command, ident):
        seed = self._random_transform_seed(command, ident)
        intervals = [value / 2.0 for value in
                     PRand(low, high, length=256, seed=seed)]
        return intervals, (low / 2.0, high / 2.0)

    def _random_transform_phases(self, low, high, command, ident, cycle):
        seed = self._random_transform_seed(command, ident)
        return tuple((value / 2.0) % cycle for value in
                     PRand(low, high, length=4, seed=seed))

    def often(self, command, *args, **kwargs):
        ident = kwargs.pop('ident', None)
        cycle = kwargs.pop('cycle', None)
        if kwargs or len(args) > 1:
            raise ValueError('Embedded .often() accepts a transform, optional amount, ident=, and cycle=.')
        if command not in {'reverse', 'rotate', 'shuffle', 'stutter'}:
            raise ValueError("Embedded .often() supports 'reverse', 'rotate', 'shuffle', and 'stutter'.")
        amount = args[0] if args else (2 if command == 'stutter' else 1)
        if cycle is None:
            intervals, intervalRange = self._random_transform_intervals(
                1, 8, command, ident)
            phase = (0.0,)
        else:
            intervals = [float(cycle)]
            intervalRange = (float(cycle), float(cycle))
            phase = self._random_transform_phases(
                1, 8, command, ident, float(cycle))
        self._set_scheduled_transform(
            command, amount, intervals, intervalRange,
            phase=phase, repeatCycle=cycle, ident=ident)
        return self

    def sometimes(self, command, *args, **kwargs):
        ident = kwargs.pop('ident', None)
        cycle = kwargs.pop('cycle', None)
        if kwargs or len(args) > 1:
            raise ValueError('Embedded .sometimes() accepts a transform, optional amount, ident=, and cycle=.')
        if command not in {'reverse', 'rotate', 'shuffle', 'stutter'}:
            raise ValueError("Embedded .sometimes() supports 'reverse', 'rotate', 'shuffle', and 'stutter'.")
        amount = args[0] if args else (2 if command == 'stutter' else 1)
        if cycle is None:
            intervals, intervalRange = self._random_transform_intervals(
                8, 32, command, ident)
            phase = (0.0,)
        else:
            intervals = [float(cycle)]
            intervalRange = (float(cycle), float(cycle))
            phase = self._random_transform_phases(
                8, 32, command, ident, float(cycle))
        self._set_scheduled_transform(
            command, amount, intervals, intervalRange,
            phase=phase, repeatCycle=cycle, ident=ident)
        return self

    def rarely(self, command, *args, **kwargs):
        ident = kwargs.pop('ident', None)
        cycle = kwargs.pop('cycle', None)
        if kwargs or len(args) > 1:
            raise ValueError('Embedded .rarely() accepts a transform, optional amount, ident=, and cycle=.')
        if command not in {'reverse', 'rotate', 'shuffle', 'stutter'}:
            raise ValueError("Embedded .rarely() supports 'reverse', 'rotate', 'shuffle', and 'stutter'.")
        amount = args[0] if args else (2 if command == 'stutter' else 1)
        if cycle is None:
            intervals, intervalRange = self._random_transform_intervals(
                32, 64, command, ident)
            phase = (0.0,)
        else:
            intervals = [float(cycle)]
            intervalRange = (float(cycle), float(cycle))
            phase = self._random_transform_phases(
                32, 64, command, ident, float(cycle))
        self._set_scheduled_transform(
            command, amount, intervals, intervalRange,
            phase=phase, repeatCycle=cycle, ident=ident)
        return self

    def _copy_followed_degree(self, source):
        if source._currentPattern is None or self._currentPattern is None:
            return
        if (source._currentPattern.synth == 'sample' or
                self._currentPattern.synth == 'sample'):
            raise ValueError('Player degree following is for numeric note patterns, not sample players.')
        if self._scheduledTransforms or source._scheduledTransforms:
            raise ValueError('Scheduled transforms and degree-follow relationships cannot be combined on the same player yet.')
        def noteItems(pattern):
            notes = pattern.notes
            if isinstance(notes, _FoxDotChord):
                return [notes]
            if isinstance(notes, (list, tuple, _FoxDotFinitePattern)):
                return list(notes)
            return [notes]

        sourceNotes = noteItems(source._currentPattern)
        targetNotes = noteItems(self._currentPattern)
        if not sourceNotes or not targetNotes or len(sourceNotes) > 256:
            raise ValueError('Player degree following needs non-empty patterns with at most 256 source steps.')
        clone = PlayerPattern.__new__(PlayerPattern)
        clone.__dict__ = dict(self._currentPattern.__dict__)
        clone.notes = [sourceNotes[index % len(sourceNotes)]
                       for index in range(len(targetNotes))]
        clone.degrees = source._currentPattern.degrees
        self._currentPattern = clone
        self._applyingFollow = True
        try:
            self.__rshift__(clone)
        finally:
            self._applyingFollow = False

    def _refresh_followers(self):
        for follower in list(self._followers):
            follower._copy_followed_degree(self)

    def follow(self, other=False):
        if not isinstance(other, Player) or not 1 <= other.number <= 8:
            raise TypeError('Player.follow requires one player from p1 through p8.')
        if other is self:
            raise ValueError('A player cannot follow itself.')
        if self._scheduledTransforms or other._scheduledTransforms:
            raise ValueError('Scheduled transforms and degree-follow relationships cannot be combined on the same player yet.')
        if (self._currentPattern is not None and
                other._currentPattern is not None and
                (self._currentPattern.synth == 'sample' or
                 other._currentPattern.synth == 'sample')):
            raise ValueError('Player degree following is for numeric note patterns, not sample players.')
        cursor = other
        while cursor is not None:
            if cursor is self:
                raise ValueError('Circular player degree reference.')
            cursor = cursor._follows
        previous = self._follows
        if previous is not None and self in previous._followers:
            previous._followers.remove(self)
        self._follows = other
        if self not in other._followers:
            other._followers.append(self)
        self._copy_followed_degree(other)
        return self

    def stop(self):
        _dexter_unregister_swim_player(self.number - 1)
        _dexter_player_effect_chains[self.number - 1] = ()
        _dexter_player_effect_indices[self.number - 1] = -1
        _dexter_effect_control_values[self.number - 1] = (0.0, 0.5, 1.0, 0.5, 0.5, 0.0, 1.0)
        _dexter_effect_control_variables[self.number - 1] = ('-', '-', '-', '-', '-', '-', '-')
        _dexter_note_effect_control_variables[self.number - 1] = \
            ('-', '-', '-', '-', '-', '-', '-', '-', '-', '-', '-', '-')
        _dexter_bitcrusher_controls[self.number - 1] = (0.0, '-', 1.0, '-')
        _dexter_updates[self.number - 1] = (True, _dexter_bpm, 1.0, [], 0, 1.0,
                                             0.0, 20000.0, 0.0, 0.0, False, False, 0.01, 0.04, '-', '-', '-', '-', '-', 1, 0.1, 0.0, 0.5, 3.0, 15.0, 0.0, 1.0, 0.0, 1.0, 0.0, 1.0, None, None, None, None, None, None, 1.0, None, 0.35, '-', -1.0, '-', '-', 0.0, 0.0, None, 0.0, None, 0.0, None, 0.0, None, _dexter_swing_seconds, 0, 1.0, 0, 0, 0)
        self._active = False
        return self

    def mute(self):
        _dexter_mutes[self.number - 1] = True
        return self

    def unmute(self):
        _dexter_mutes[self.number - 1] = False
        return self

p1 = Player(1)
p2 = Player(2)
p3 = Player(3)
p4 = Player(4)
p5 = Player(5)
p6 = Player(6)
p7 = Player(7)
p8 = Player(8)

_DEXTER_PLAYERS = (p1, p2, p3, p4, p5, p6, p7, p8)

_DEXTER_SWIM_SIDE_MAPS = (
    _dexter_synth_controls,
    _dexter_player_effect_chains,
    _dexter_player_effect_indices,
    _dexter_effect_control_values,
    _dexter_effect_control_variables,
    _dexter_note_effect_control_variables,
    _dexter_bitcrusher_controls,
    _dexter_sample_controls,
)

def _dexter_swim_number(value, name):
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        raise TypeError('@swim ' + name + ' must be a finite number')
    result = float(value)
    if result != result or result in (float('inf'), float('-inf')):
        raise ValueError('@swim ' + name + ' must be finite')
    return result

def sleep(beats):
    """Offset later sends; bounded offsets may extend beyond the current cycle."""
    context = _dexter_swim_context
    if context is None:
        raise ValueError('sleep() is available only inside an active @swim function')
    if isinstance(beats, _FoxDotFinitePattern):
        values = list(beats)
    elif isinstance(beats, (list, tuple)):
        values = list(beats)
    else:
        values = [beats]
    if not 1 <= len(values) <= 256:
        raise ValueError('@swim sleep pattern is limited to 1..256 beat values')
    beat_value = values[context['iteration'] % len(values)]
    amount = _dexter_swim_number(beat_value, 'sleep duration')
    if not 0.0 <= amount <= 4096.0:
        raise ValueError('@swim sleep duration must be from 0 to 4096 beats')
    next_offset = context['sleep_offset'] + amount
    if next_offset > 4096.0 + 1e-9:
        raise ValueError('@swim combined sleep offset may not exceed 4096 beats per cycle')
    context['sleep_offset'] = next_offset

def _dexter_record_swim_update(player_index):
    context = _dexter_swim_context
    if context is None:
        return
    if player_index in context['written']:
        raise ValueError('@swim may assign each player only once per cycle')
    context['written'].add(player_index)
    update = _dexter_updates[player_index]
    config = update[:2] + update[4:]
    # Chance controls allocate a seed for each PlayerPattern construction.
    # A @swim builds many cycles into one pattern, so keep the first cycle's
    # seed and compare all other controls without that per-construction value.
    chance_seed_config_index = 2 + 56 - 4
    comparable_config = (
        config[:chance_seed_config_index] +
        config[chance_seed_config_index + 1:])
    side_state = tuple(
        (player_index in values, values.get(player_index))
        for values in _DEXTER_SWIM_SIDE_MAPS
    )
    record = context['players'].get(player_index)
    if record is None:
        record = {
            'base': update,
            'config': comparable_config,
            'side_state': side_state,
            'events': [],
            'sample_requests': [],
        }
        context['players'][player_index] = record
    elif (comparable_config != record['config'] or
          side_state != record['side_state']):
        raise ValueError(
            '@swim keeps each player on the same synth/effect controls; '
            'vary notes and sample hits across cycles')
    events = update[3]
    if len(record['events']) + len(events) > 256:
        raise ValueError('@swim is limited to 256 expanded events per player')
    for event in events:
        shifted = list(event)
        shifted[0] = (
            float(shifted[0]) + context['offset'] +
            context['sleep_offset'])
        record['events'].append(tuple(shifted))
    if update[4] == 57:
        requests = list(_dexter_sample_events.get(player_index, ()))
        if len(requests) != len(events):
            raise ValueError('@swim sample hits need matching sample requests')
        record['sample_requests'].extend(requests)

def again(function, p=None, i=None):
    context = _dexter_swim_context
    if context is None:
        raise ValueError('again() is available only inside an active @swim function')
    if function is not context['function']:
        raise ValueError('again() must schedule the current @swim function')
    if context['next'] is not None:
        raise ValueError('an @swim cycle may call again() only once')
    if p is None and context['periods'] is not None:
        period = context['periods'][
            (context['cycle_index'] + 1) % len(context['periods'])]
    else:
        period = context['period'] if p is None else _dexter_swim_number(p, 'period')
    if not 0.001 <= period <= 4096.0:
        raise ValueError('@swim period must be between 0.001 and 4096 beats')
    iteration = context['iteration'] + 1 if i is None else i
    if isinstance(iteration, bool) or not isinstance(iteration, int):
        raise TypeError('@swim iterator i must be an integer')
    if not -1000000 <= iteration <= 1000000:
        raise ValueError('@swim iterator i must be between -1000000 and 1000000')
    context['next'] = (period, iteration)

def every(count, offset=0):
    context = _dexter_swim_context
    if context is None:
        raise ValueError('every() is available only inside an active @swim function')
    if isinstance(count, bool) or not isinstance(count, int):
        raise TypeError('@swim every count must be a whole number')
    if not 1 <= count <= 32:
        raise ValueError('@swim every count must be from 1 to 32 cycles')
    if isinstance(offset, bool) or not isinstance(offset, int):
        raise TypeError('@swim every offset must be a whole number')
    if not 0 <= offset < count:
        raise ValueError('@swim every offset must be within its cycle count')
    return context['iteration'] % count == offset

def die(function):
    if not isinstance(function, _dexter_function_type):
        raise TypeError('@die decorates a function')
    swim_name = function.__name__
    player_indices = _dexter_swim_players_by_name.pop(swim_name, None)
    if not player_indices:
        raise ValueError(
            'No current bounded @swim schedule named ' + swim_name + ' to stop')
    for player_index in sorted(player_indices):
        _DEXTER_PLAYERS[player_index].stop()
    return function

def _dexter_compile_swim(function, cycles=8, period=None, periods=None):
    if not isinstance(function, _dexter_function_type):
        raise TypeError('@swim decorates a function')
    if isinstance(cycles, bool) or not isinstance(cycles, int) or not 1 <= cycles <= 32:
        raise ValueError('@swim cycles must be from 1 to 32')
    code = function.__code__
    if (code.co_varnames[:code.co_argcount] != ('p', 'i') or
            code.co_kwonlyargcount or code.co_flags & 0x0c):
        raise TypeError('@swim functions must accept only p and i')
    defaults = function.__defaults__ or ()
    if len(defaults) != 2:
        raise TypeError('@swim functions need p and i defaults, e.g. (p=1, i=0)')
    if periods is not None:
        if period is not None:
            raise ValueError('@swim period and periods cannot be specified together')
        if not isinstance(periods, (list, tuple)) or not 1 <= len(periods) <= 32:
            raise ValueError('@swim periods must contain from 1 to 32 beat values')
        period_values = []
        for value in periods:
            if isinstance(value, bool) or not isinstance(value, (int, float)):
                raise TypeError('@swim periods must contain finite numeric beat values')
            value = float(value)
            if value != value or value in (float('inf'), float('-inf')):
                raise ValueError('@swim periods must contain finite numeric beat values')
            if not 0.001 <= value <= 4096.0:
                raise ValueError('@swim periods must be from 0.001 to 4096 beats')
            period_values.append(value)
        period_values = tuple(period_values)
        initial_period = period_values[0]
    else:
        period_values = None
        initial_period = _dexter_swim_number(
            defaults[0] if period is None else period, 'period')
    initial_iteration = defaults[1]
    if not 0.001 <= initial_period <= 4096.0:
        raise ValueError('@swim period must be between 0.001 and 4096 beats')
    if (isinstance(initial_iteration, bool) or
            not isinstance(initial_iteration, int) or
            not -1000000 <= initial_iteration <= 1000000):
        raise ValueError('@swim default i must be an integer from -1000000 to 1000000')

    global _dexter_swim_context
    if _dexter_swim_context is not None:
        raise ValueError('nested @swim evaluation is not supported')
    context = {
        'function': function,
        'period': initial_period,
        'periods': period_values,
        'cycle_index': 0,
        'iteration': initial_iteration,
        'offset': 0.0,
        'sleep_offset': 0.0,
        'next': None,
        'written': set(),
        'players': {},
    }
    function_globals = function.__globals__
    function_had_global = function.__name__ in function_globals
    previous_function_global = function_globals.get(function.__name__)
    function_globals[function.__name__] = function
    _dexter_swim_context = context
    total_beats = 0.0
    try:
        for cycle in range(cycles):
            context['written'] = set()
            context['next'] = None
            context['cycle_index'] = cycle
            context['sleep_offset'] = 0.0
            function(p=context['period'], i=context['iteration'])
            cycle_end = context['offset'] + context['period']
            if cycle_end > 4096.0:
                raise ValueError('@swim timeline is limited to 4096 beats')
            total_beats = cycle_end
            next_state = context['next']
            if next_state is None or cycle + 1 == cycles:
                break
            context['offset'] = cycle_end
            context['period'], context['iteration'] = next_state
    finally:
        _dexter_swim_context = None
        if function_had_global:
            function_globals[function.__name__] = previous_function_global
        else:
            function_globals.pop(function.__name__, None)

    if not context['players']:
        raise ValueError('@swim must assign at least one supported player')
    owned_players = set(
        _dexter_swim_players_by_name.get(function.__name__, ()))
    for player_index, record in context['players'].items():
        if not record['events']:
            raise ValueError('@swim player assignments must produce at least one event')
        update = list(record['base'])
        event_order = sorted(
            range(len(record['events'])),
            key=lambda index: (float(record['events'][index][0]), index)
        )
        record['events'] = [record['events'][index] for index in event_order]
        if update[4] == 57:
            if len(record['sample_requests']) != len(event_order):
                raise ValueError('@swim sample events lost their request mapping while sorting')
            record['sample_requests'] = [
                record['sample_requests'][index] for index in event_order]
        latest_start = max(
            (event[0] + (event[6] if len(event) > 6 else 0.0)
             for event in record['events']),
            default=0.0)
        update[2] = max(total_beats, latest_start + 0.001)
        if update[2] > 4096.0:
            raise ValueError('@swim expanded timeline exceeds 4096 beats')
        update[3] = record['events']
        update[-5] = 1
        _dexter_unregister_swim_player(player_index)
        _dexter_updates[player_index] = tuple(update)
        for values, state in zip(_DEXTER_SWIM_SIDE_MAPS, record['side_state']):
            present, value = state
            if present:
                values[player_index] = value
            else:
                values.pop(player_index, None)
        if update[4] == 57:
            if len(record['sample_requests']) != len(record['events']):
                raise ValueError('@swim sample event expansion is inconsistent')
            _dexter_sample_events[player_index] = list(record['sample_requests'])
            _dexter_sample_base_events[player_index] = list(record['sample_requests'])
        _DEXTER_PLAYERS[player_index]._baseUpdate = _dexter_updates[player_index]
        owned_players.add(player_index)
    _dexter_swim_players_by_name[function.__name__] = owned_players
    return function

def swim(function=None, *, cycles=8, period=None, periods=None):
    if function is None:
        return lambda target: _dexter_compile_swim(
            target, cycles, period, periods)
    return _dexter_compile_swim(function, cycles, period, periods)

class Group:
    def __init__(self, *players):
        if len(players) > 8:
            raise ValueError('Group is limited to eight players.')
        if any(not isinstance(player, Player) or
               not 1 <= player.number <= 8 for player in players):
            raise TypeError('Group accepts only players p1 through p8.')
        if len(set(player.number for player in players)) != len(players):
            raise ValueError('Group cannot contain the same player twice.')
        self.__dict__['players'] = list(players)

    def __len__(self):
        return len(self.players)

    def __iter__(self):
        return iter(self.players)

    def __getattr__(self, name):
        if name in _GROUP_PATTERN_FIELDS:
            fieldName = _GROUP_PATTERN_FIELDS[name]
            values = []
            for player in self.players:
                pattern = player._currentPattern
                if pattern is None:
                    values.append(None)
                elif name == 'degree':
                    if pattern.degreeControl is not None:
                        values.append(pattern.degreeControl)
                    else:
                        shift = ((pattern.baseOctave - 5) *
                                 pattern.degreesPerOctave)
                        values.append(_group_shift_notes(
                            pattern.notes, -shift) if pattern.degrees else
                            pattern.notes)
                elif name == 'oct':
                    values.append(pattern.octaveControl
                                  if pattern.octaveControl is not None else
                                  pattern.baseOctave)
                elif name == 'root':
                    values.append(pattern.rootControl
                                  if pattern.rootControl is not None else
                                  pattern.rootMidi)
                else:
                    values.append(pattern.__dict__.get(fieldName))
            return values
        raise AttributeError('unsupported Group attribute ' + name)

    def __setattr__(self, name, value):
        if name not in _GROUP_PATTERN_FIELDS:
            raise AttributeError('Group assignments support shared sound/effect and pitch/timing controls.')
        value = _normalize_group_control(name, value)
        prepared = []
        for player in self.players:
            if player._currentPattern is not None:
                copiedPattern = PlayerPattern.__new__(PlayerPattern)
                copiedPattern.__dict__ = dict(player._currentPattern.__dict__)
                _set_group_pattern_control(copiedPattern, name, value)
                prepared.append((player, copiedPattern))
        for player in self.players:
            player._groupOverrides[name] = value
        for player, pattern in prepared:
            player.__rshift__(pattern)
        return self

    def add(self, player):
        if not isinstance(player, Player) or not 1 <= player.number <= 8:
            raise TypeError('Group.add accepts only a player from p1 through p8.')
        if player.number in [item.number for item in self.players]:
            raise ValueError('Group already contains that player.')
        if len(self.players) >= 8:
            raise ValueError('Group is limited to eight players.')
        self.players.append(player)
        return self

    def stop(self):
        for player in self.players:
            player.stop()
        return self

    def mute(self):
        for player in self.players:
            player.mute()
        return self

    def unmute(self):
        for player in self.players:
            player.unmute()
        return self

    def solo(self, enabled=True):
        if not isinstance(enabled, bool):
            raise TypeError('Group.solo accepts a boolean.')
        selected = set(player.number - 1 for player in self.players)
        for index in range(8):
            _dexter_mutes[index] = bool(enabled and index not in selected)
        return self

    def only(self):
        selected = set(player.number for player in self.players)
        for player in _DEXTER_PLAYERS:
            if player.number not in selected and player._active:
                player.stop()
        return self

    def _schedule(self, method, *args, **kwargs):
        for player in self.players:
            if method == 'every':
                player.every(*args, **kwargs)
            elif method == 'often':
                player.often(*args, **kwargs)
            elif method == 'sometimes':
                player.sometimes(*args, **kwargs)
            elif method == 'rarely':
                player.rarely(*args, **kwargs)
        return self

    def every(self, *args, **kwargs):
        return self._schedule('every', *args, **kwargs)

    def often(self, *args, **kwargs):
        return self._schedule('often', *args, **kwargs)

    def sometimes(self, *args, **kwargs):
        return self._schedule('sometimes', *args, **kwargs)

    def rarely(self, *args, **kwargs):
        return self._schedule('rarely', *args, **kwargs)

def Master():
    return Group(*(player for player in _DEXTER_PLAYERS if player._active))

p_all = Group(*_DEXTER_PLAYERS)

class _PlayerDegreeReference:
    def __init__(self, player):
        self.player = player

# Explicit VST extensions, not claims of upstream FoxDot Buffer/sclang APIs.
def _disk_number(value, name, lo, hi):
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        raise TypeError(name + ' requires a finite scalar number')
    value = float(value)
    if value != value or not lo <= value <= hi:
        raise ValueError(name + ' is outside the supported range')
    return value

def _disk_slot(slot):
    if isinstance(slot, bool) or not isinstance(slot, int) or not 1 <= slot <= 8:
        raise ValueError('Disk stream slot must be a whole number from 1 to 8')
    return slot - 1

def _disk_command(command):
    if len(_dexter_disk_commands) >= 16:
        raise ValueError('One Run may contain at most 16 disk lifecycle operations')
    _dexter_disk_commands.append(command)

class _DiskReader:
    def __init__(self, mode):
        self.mode = mode
    def play(self, path, slot=1, loop=False, amp=0.5, pan=0.0, rate=1.0):
        if not isinstance(path, str) or not 1 <= len(path) <= 512:
            raise ValueError('Disk input needs a relative file path under Portable/Samples')
        normalized = path.replace('\\', '/')
        if (normalized.startswith('/') or ':' in normalized or
                any(part in ('', '.', '..') for part in normalized.split('/')) or
                any(ord(character) < 32 for character in normalized)):
            raise ValueError('Disk input cannot be absolute, escape Portable/Samples, or contain control characters')
        if not isinstance(loop, bool):
            raise TypeError('Disk loop must be True or False')
        rate = _disk_number(rate, 'Disk rate', 0.0625, 8.0)
        if self.mode == 1 and rate != 1.0:
            raise ValueError('DiskIn has no rate control; use VDiskIn.play(..., rate=...)')
        _disk_command((self.mode, _disk_slot(slot), rate,
                       _disk_number(amp, 'Disk amp', 0.0, 2.0),
                       _disk_number(pan, 'Disk pan', -1.0, 1.0), 0.0,
                       int(loop), normalized.encode('utf-8').hex()))
    def stop(self, slot=1):
        _disk_command((0, _disk_slot(slot), 1.0, 0.0, 0.0, 0.0, 0, '-'))

class _DiskRecorder:
    def record(self, seconds=30.0):
        _disk_command((3, 0, 1.0, 0.0, 0.0,
                       _disk_number(seconds, 'Recording seconds', 0.05, 3600.0), 0, '-'))
    def stop(self):
        _disk_command((4, 0, 1.0, 0.0, 0.0, 0.0, 0, '-'))

DiskIn = _DiskReader(1)
VDiskIn = _DiskReader(2)
DiskOut = _DiskRecorder()
)PY";

    std::ostringstream script;
    script << "import builtins, traceback, sys, time, dis, types, math\n"
           << "_dexter_scope = globals().setdefault(" << pythonLiteral(namespaceName) << ", {})\n"
           << "_dexter_scope['__name__'] = 'dexter'\n"
           << "_dexter_scope.update({'_dexter_events': [], '_dexter_bpm': 120.0, '_dexter_bpm_control': None, "
           << "'_dexter_length': 1.0, '_dexter_slots': 0, '_dexter_updates': {}, '_dexter_default_touched': False, "
             << "'_dexter_scale': (0, 2, 4, 5, 7, 9, 11), '_dexter_root': 60, "
             << "'_dexter_root_control': None, '_dexter_mutes': {}, "
            << "'_dexter_swing_seconds': 0.0, '_dexter_disk_commands': [], "
           << "'_dexter_shuffle_seed': int(time.monotonic_ns() & 0xffffffff)})\n"
           << "_dexter_scope['__builtins__'] = {name: getattr(builtins, name) for name in "
            << "('abs', 'all', 'any', 'bool', 'dict', 'divmod', 'enumerate', 'filter', 'float', "
           << "'int', 'isinstance', 'len', 'list', 'map', 'max', 'min', 'range', 'ord', 'chr', "
           << "'reversed', 'round', 'set', 'slice', 'sorted', 'str', 'sum', 'tuple', "
           << "'zip', 'ValueError', 'TypeError', 'ZeroDivisionError', "
              << "'AttributeError', 'Exception', 'IndexError', 'OverflowError', "
              << "'__build_class__')}\n"
             << "_dexter_scope['_dexter_dis'] = dis\n"
             << "_dexter_scope['_dexter_math'] = math\n"
            << "_dexter_scope['_dexter_function_type'] = types.FunctionType\n"
            << "_dexter_scope['_dexter_builtin_module'] = builtins\n"
            << "_dexter_scope['_dexter_pure_map_builtins'] = {name: getattr(builtins, name) for name in "
            << "('abs', 'bool', 'float', 'int', 'len', 'max', 'min', 'round', 'str')}\n"
           << "exec(compile(" << pythonLiteral(api) << ", '<Dexter API>', 'exec'), "
            << "_dexter_scope, _dexter_scope)\n"
            << "_dexter_scope['_dexter_user_synth_names'] = "
            << pythonStringTuple(userSynthNames) << "\n"
           << "_dexter_deadline = time.monotonic() + 2.0\n"
           << "def _dexter_time_limit(frame, event, arg):\n"
           << "    if time.monotonic() > _dexter_deadline:\n"
           << "        raise TimeoutError('live-code evaluation exceeded 2 seconds')\n"
           << "    return _dexter_time_limit\n"
           << "sys.settrace(_dexter_time_limit)\n"
           << "try:\n"
           << "    try:\n"
           << "        with open(" << pythonLiteral(sourcePath) << ", 'r', encoding='utf-8') as _f:\n"
           << "            _src = _f.read()\n"
           << "        exec(compile(_src, '<Dexter live code>', 'exec'), _dexter_scope, _dexter_scope)\n"
           << "    finally:\n"
           << "        sys.settrace(None)\n"
           << "    with open(" << pythonLiteral(resultPath) << ", 'w', encoding='utf-8') as _f:\n"
            << "        if _dexter_scope['_dexter_default_touched']:\n"
             << "            _dexter_scope['_dexter_updates'][0] = (False, _dexter_scope['_dexter_bpm'], _dexter_scope['_dexter_length'], list(_dexter_scope['_dexter_events']), 0, 1.0, 0.0, 20000.0, 0.0, 0.0, False, False, 0.01, 0.04, '-', '-', '-', '-', '-', 1, 0.1, 0.0, 0.5, 3.0, 15.0, 0.0, 1.0, 0.0, 1.0, 0.0, 1.0, None, None, None, None, None, None, 1.0, None, 0.35, '-', -1.0, '-', '-', 0.0, 0.0, None, 0.0, None, 0.0, None, 0.0, None) + (_dexter_scope['_dexter_swing_seconds'], 0, 1.0, 0, 0, 0)\n"
            << "        _updates = _dexter_scope['_dexter_updates']\n"
            << "        _mutes = _dexter_scope['_dexter_mutes']\n"
            << "        _f.write('OK\\t{}\\t{}\\t{}\\n'.format(len(_updates), len(_mutes), len(_dexter_scope['_dexter_disk_commands'])))\n"
            << "        for _player in sorted(_updates):\n"
              << "            _stopped, _bpm, _length, _events, _synth, _amp, _pan, _cutoff, _echo, _delay, _mouse_pan, _mouse_cutoff, _attack, _release, _amp_control, _pan_control, _cutoff_control, _echo_control, _delay_control, _reverb, _mix, _room, _damp, _revtime, _spread, _lpf, _lpr, _hpf, _hpr, _bpf, _bpr, _lpf_control, _lpr_control, _hpf_control, _hpr_control, _bpf_control, _bpr_control, _decay, _decay_control, _echo_mix, _echo_mix_control, _feedback, _feedback_control, _note_delay_control, _synth_rate, _bpnoise, _bpnoise_control, _swell, _swell_control, _shape, _shape_control, _drive, _drive_control, _swing_seconds, _until_cycles, _chance_probability, _chance_seed, _bar_loaf, _bar_on_mask = _updates[_player]\n"
             << "            _bpm = _dexter_scope['_dexter_bpm']\n"
             << "            _tempo_control = _dexter_scope['_dexter_bpm_control']\n"
             << "            _p_values = (_player, int(_stopped), _bpm, _length, len(_events), _synth, _amp, _pan, _cutoff, _echo, _delay, int(_mouse_pan), int(_mouse_cutoff), _attack, _release, _amp_control, _pan_control, _cutoff_control, _echo_control, _delay_control, _synth_rate, _swing_seconds, _until_cycles)\n"
             << "            _f.write('P' + chr(9) + chr(9).join(map(str, _p_values)) + chr(10))\n"
              << "            _f.write('C\\t{}\\t{}\\t{}\\t{}\\t{}\\n'.format(_player, _chance_probability, _chance_seed, _bar_loaf, _bar_on_mask))\n"
             << "            _f.write('T\\t{}\\t{}\\n'.format(_player, _tempo_control.wire() if _tempo_control is not None else '-'))\n"
            << "            _f.write('R\t{}\t{}\t{}\t{}\t{}\t{}\t{}\\n'.format(_player, _reverb, _mix, _room, _damp, _revtime, _spread))\n"
             << "            _f.write('E\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\\n'.format(_player, _decay, _decay_control.wire() if _decay_control is not None else '-', _echo_mix, _echo_mix_control, _feedback, _feedback_control if _feedback_control is not None else '-', _note_delay_control.wire() if hasattr(_note_delay_control, 'wire') else (_note_delay_control if _note_delay_control is not None else '-')))\n"
              << "            _controls = (_lpf_control, _lpr_control, _hpf_control, _hpr_control, _bpf_control, _bpr_control)\n"
             << "            _f.write('F\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\\n'.format(_player, _lpf, _lpr, _hpf, _hpr, _bpf, _bpr, *[control.wire() if control is not None else '-' for control in _controls]))\n"
            << "            _bits, _bits_control, _crush, _crush_control = _dexter_scope['_dexter_bitcrusher_controls'].get(_player, (0.0, '-', 1.0, '-'))\n"
            << "            _modulation_values = (_player, _bpnoise, _swell, _shape, _drive, _bpnoise_control.wire() if _bpnoise_control is not None else '-', _swell_control.wire() if _swell_control is not None else '-', _shape_control.wire() if _shape_control is not None else '-', _drive_control.wire() if _drive_control is not None else '-', _bits, _bits_control, _crush, _crush_control)\n"
            << "            _f.write('G' + chr(9) + chr(9).join(map(str, _modulation_values)) + chr(10))\n"
            << "            _synth_controls = _dexter_scope['_dexter_synth_controls'].get(_player, (0.0, 0.5, 1.0, 0.5, 0.5, 0.0, 1.0))\n"
            << "            _f.write('S' + chr(9) + str(_player) + chr(9) + chr(9).join(map(str, _synth_controls)) + chr(10))\n"
              << "            _effect_chain = _dexter_scope['_dexter_player_effect_chains'].get(_player, ())\n"
              << "            _effect_user_indices = tuple(item[0] for item in _effect_chain)\n"
              << "            _chain_values = tuple(item[1] for item in _effect_chain)\n"
              << "            _chain_variables = tuple(item[2] for item in _effect_chain)\n"
              << "            _effect_user_index = _effect_user_indices[0] if _effect_user_indices else -1\n"
              << "            _effect_control_values = _chain_values[0] if _chain_values else (0.0, 0.5, 1.0, 0.5, 0.5, 0.0, 1.0)\n"
              << "            _effect_control_variables = _chain_variables[0] if _chain_variables else ('-', '-', '-', '-', '-', '-', '-')\n"
              << "            _f.write('A' + chr(9) + str(_player) + chr(9) + str(_effect_user_index) + chr(10))\n"
              << "            _f.write('W' + chr(9) + str(_player) + chr(9) + chr(9).join(map(str, _effect_control_values)) + chr(10))\n"
              << "            _f.write('X' + chr(9) + str(_player) + chr(9) + chr(9).join(_effect_control_variables) + chr(10))\n"
              << "            _extra_effects = [value for index, values, variables in zip(_effect_user_indices[1:], _chain_values[1:], _chain_variables[1:]) for value in (index,) + tuple(values) + tuple(variables)]\n"
              << "            _f.write('J' + chr(9) + str(_player) + chr(9) + str(max(0, len(_effect_user_indices) - 1)) + ''.join(chr(9) + str(value) for value in _extra_effects) + chr(10))\n"
              << "            _note_effect_control_variables = _dexter_scope['_dexter_note_effect_control_variables'].get(_player, ('-', '-', '-', '-', '-', '-', '-', '-', '-', '-', '-', '-'))\n"
             << "            _f.write('Y' + chr(9) + str(_player) + chr(9) + chr(9).join(_note_effect_control_variables) + chr(10))\n"
             << "            if _synth == 57:\n"
             << "                _sample_control, _rate_control = _dexter_scope['_dexter_sample_controls'].get(_player, ('-', '-'))\n"
             << "                _f.write('Q' + chr(9) + str(_player) + chr(9) + _sample_control + chr(9) + _rate_control + chr(10))\n"
            << "            for _event_index, _e in enumerate(_events):\n"
               << "                _fx = _e[10:18] if len(_e) >= 18 else (0.5, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0)\n"
               << "                _cut = _e[18:19] if len(_e) >= 19 else (1.0,)\n"
               << "                _extra_note_fx = _e[19:22] if len(_e) >= 22 else (0.0, -1.0, 0.0)\n"
               << "                _event_fx = _e[22:30] if len(_e) >= 30 else (-1, 0.0, 0.5, 1.0, 0.5, 0.5, 0.0, 1.0)\n"
                << "                _event_chain = _e[30:39] if len(_e) >= 39 else (int(_event_fx[0] >= 0), -1, 0.0, 0.5, 1.0, 0.5, 0.5, 0.0, 1.0)\n"
                << "                _f.write('N' + chr(9) + chr(9).join(map(str, _e[:7] + _fx + _cut + _extra_note_fx + _event_fx + _event_chain)) + chr(10))\n"
            << "                if _synth == 57:\n"
            << "                    _f.write('B\\t{}\\t{}\\t{}\\t{}\\t{}\\t{}\\t{}\\n'.format(*_dexter_scope['_dexter_sample_events'][_player][_event_index]))\n"
            << "        for _player, _muted in sorted(_mutes.items()):\n"
            << "            _f.write('M\\t{}\\t{}\\n'.format(_player, int(_muted)))\n"
            << "        for _command in _dexter_scope['_dexter_disk_commands']:\n"
            << "            _f.write('D' + chr(9) + chr(9).join(map(str, _command)) + chr(10))\n"
            << "except BaseException:\n"
           << "    with open(" << pythonLiteral(resultPath) << ", 'w', encoding='utf-8') as _f:\n"
           << "        _f.write('ERROR\\n' + traceback.format_exc())\n";
    return script.str();
}

bool parseResult(const std::filesystem::path& resultPath,
                 PythonPattern& pattern,
                 std::size_t userSynthCount,
                 std::string& error) {
    std::ifstream input(resultPath, std::ios::binary);
    if (!input) {
        error = "Python did not produce a result file.";
        return false;
    }
    std::string header;
    std::getline(input, header);
    // Python opens text files with CRLF on Windows; std::getline removes LF only.
    if (!header.empty() && header.back() == '\r')
        header.pop_back();
    if (header == "ERROR") {
        std::ostringstream message;
        message << input.rdbuf();
        error = message.str();
        return false;
    }
    std::istringstream fields(header);
    std::string marker;
    std::size_t updateCount = 0;
    std::size_t muteCount = 0;
    if (!(fields >> marker >> updateCount >> muteCount) || marker != "OK" ||
        updateCount > 8 || muteCount > 8) {
        error = "Python returned an invalid player update header: " + header;
        return false;
    }
    std::size_t diskCount = 0;
    fields >> std::ws;
    if (!fields.eof() && (!(fields >> diskCount) || diskCount > 16)) {
        error = "Python returned an invalid DiskIO command count."; return false;
    }
    pattern.diskCommands.clear();
    pattern.players.clear();
    pattern.players.reserve(updateCount);
    pattern.mutes.clear();
    pattern.mutes.reserve(muteCount);
    std::array<bool, 8> seenPlayers{};
    for (std::size_t playerNumber = 0; playerNumber < updateCount; ++playerNumber) {
        char record = 0;
        int stopped = 0;
        std::size_t eventCount = 0;
        PythonPlayerUpdate update;
        int mousePan = 0;
        int mouseCutoff = 0;
        if (!(input >> record >> update.playerIndex >> stopped >> update.bpm >>
              update.lengthBeats >> eventCount >> update.synthIndex >> update.amplitude >>
              update.pan >> update.cutoffHz >> update.echoBeats >> update.delayTimeSeconds >>
              mousePan >> mouseCutoff >> update.attackSeconds >> update.releaseSeconds >>
              update.ampControlToken >> update.panControlToken >> update.cutoffControlToken >>
              update.echoControlToken >> update.delayTimeControlToken >> update.synthRate >>
              update.swingSeconds >> update.untilCycles) ||
            record != 'P' || update.playerIndex < 0 || update.playerIndex >= 8 ||
            stopped < 0 || stopped > 1 ||
            seenPlayers[static_cast<std::size_t>(update.playerIndex)] || eventCount > 256 ||
            !std::isfinite(update.bpm) || update.bpm < 0.001 ||
             !std::isfinite(update.lengthBeats) || update.lengthBeats <= 0.0 ||
               update.lengthBeats > 4096.0 || update.synthIndex < 0 ||
               static_cast<std::size_t>(update.synthIndex) >=
                    kEmbeddedSynthCount + userSynthCount ||
             !std::isfinite(update.synthRate) || update.synthRate < 0.0 ||
             update.synthRate > 10.0 ||
              (update.synthIndex == 5 && update.synthRate > 1.0) ||
              !std::isfinite(update.swingSeconds) ||
              std::abs(update.swingSeconds * update.bpm / 60.0) >= 0.49 ||
              update.untilCycles < 0 || update.untilCycles > 256 ||
              (update.untilCycles > 0 &&
               update.lengthBeats * update.untilCycles > 4096.0) ||
            !std::isfinite(update.amplitude) || update.amplitude < 0.0 || update.amplitude > 1.0 ||
            !std::isfinite(update.pan) || update.pan < -1.0 || update.pan > 1.0 ||
            !std::isfinite(update.cutoffHz) || update.cutoffHz < 20.0 ||
            update.cutoffHz > 20000.0 || !std::isfinite(update.echoBeats) ||
            update.echoBeats < 0.0 || update.echoBeats > 64.0 ||
            !std::isfinite(update.delayTimeSeconds) || update.delayTimeSeconds < 0.0 ||
            update.delayTimeSeconds > 4.0 || mousePan < 0 || mousePan > 1 ||
            mouseCutoff < 0 || mouseCutoff > 1 ||
            !std::isfinite(update.attackSeconds) || update.attackSeconds < 0.0 ||
            update.attackSeconds > 3.0 || !std::isfinite(update.releaseSeconds) ||
            update.releaseSeconds < 0.0 || update.releaseSeconds > 3.0) {
            std::ostringstream detail;
            detail << "Python returned malformed player update data (record=" << record
                   << ", player=" << update.playerIndex + 1
                   << ", stopped=" << stopped << ", events=" << eventCount
                   << ", BPM=" << update.bpm << ", synth=" << update.synthIndex
                   << "). Check the copied diagnostic for the full exception.";
            error = detail.str();
            return false;
        }
        char chanceRecord = 0;
        int chancePlayer = -1;
        long long chanceSeed = -1;
        long long barLoaf = -1;
        long long barOnMask = -1;
        if (!(input >> chanceRecord >> chancePlayer >> update.chanceProbability >>
              chanceSeed >> barLoaf >> barOnMask) ||
            chanceRecord != 'C' || chancePlayer != update.playerIndex ||
            !std::isfinite(update.chanceProbability) ||
            update.chanceProbability < 0.0 || update.chanceProbability > 1.0 ||
            chanceSeed < 0 || chanceSeed > 4294967295LL ||
            barLoaf < 0 || barLoaf > 32 || barOnMask < 0 ||
            (barLoaf == 0 && barOnMask != 0) ||
            (barLoaf > 0 &&
             (barOnMask == 0 ||
              (static_cast<std::uint64_t>(barOnMask) >>
                   static_cast<unsigned>(barLoaf)) != 0))) {
            error = "Python returned malformed Sardine chance/loaf/on controls.";
            return false;
        }
        update.chanceSeed = static_cast<std::uint32_t>(chanceSeed);
        update.barLoaf = static_cast<std::uint16_t>(barLoaf);
        update.barOnMask = static_cast<std::uint32_t>(barOnMask);
        char tempoRecord = 0;
        int tempoPlayer = -1;
        if (!(input >> tempoRecord >> tempoPlayer >> update.bpmControlToken) ||
            tempoRecord != 'T' || tempoPlayer != update.playerIndex ||
            update.bpmControlToken.size() > 256) {
            error = "Python returned malformed Clock.bpm automation.";
            return false;
        }
        if (update.bpmControlToken != "-") {
            const auto& token = update.bpmControlToken;
            const auto delimiter = token.find(':', 2);
            if (token.size() < 5 || (token[0] != 'v' && token[0] != 'l') ||
                token[1] != ':' || delimiter == std::string::npos ||
                delimiter == 2 || delimiter + 1 == token.size() ||
                token.find(':', delimiter + 1) != std::string::npos) {
                error = "Python returned malformed Clock.bpm automation.";
                return false;
            }
        }
        char effectRecord = 0;
        int effectPlayer = -1;
        if (!(input >> effectRecord >> effectPlayer >> update.reverbIndex >> update.reverbMix >>
              update.reverbRoom >> update.reverbDamp >> update.reverbTime >>
              update.reverbSpread) ||
            effectRecord != 'R' || effectPlayer != update.playerIndex ||
            update.reverbIndex < 0 || update.reverbIndex > 3 ||
            !std::isfinite(update.reverbMix) || update.reverbMix < 0.0 || update.reverbMix > 1.0 ||
            !std::isfinite(update.reverbRoom) || update.reverbRoom < 0.0 || update.reverbRoom > 1.0 ||
            !std::isfinite(update.reverbDamp) || update.reverbDamp < 0.0 || update.reverbDamp > 1.0 ||
            !std::isfinite(update.reverbTime) || update.reverbTime < 0.1 || update.reverbTime > 10.0 ||
            !std::isfinite(update.reverbSpread) || update.reverbSpread < 0.0 || update.reverbSpread > 100.0) {
            error = "Python returned malformed reverb controls.";
            return false;
        }
        char decayRecord = 0;
        int decayPlayer = -1;
        if (!(input >> decayRecord >> decayPlayer >> update.echoDecayBeats >> update.echoDecayControlToken >>
              update.echoMix >> update.echoMixControlToken >> update.echoFeedback >> update.echoFeedbackControlToken >> update.noteDelayControlToken) ||
            decayRecord != 'E' || decayPlayer != update.playerIndex ||
            !std::isfinite(update.echoDecayBeats) || update.echoDecayBeats < 0.0 || update.echoDecayBeats > 64.0 ||
            !std::isfinite(update.echoMix) || update.echoMix < 0.0 || update.echoMix > 1.0 ||
            !std::isfinite(update.echoFeedback) ||
            (update.echoFeedback < 0.0 && update.echoFeedback != -1.0) || update.echoFeedback > 0.95) {
            error = "Python returned malformed FoxDot echo and plugin echo controls.";
            return false;
        }
        char filterRecord = 0;
        int filterPlayer = -1;
        if (!(input >> filterRecord >> filterPlayer >> update.lpfHz >> update.lpr >>
              update.hpfHz >> update.hpr >> update.bpfHz >> update.bpr >>
              update.lpfControlToken >> update.lprControlToken >>
              update.hpfControlToken >> update.hprControlToken >>
              update.bpfControlToken >> update.bprControlToken) ||
            filterRecord != 'F' || filterPlayer != update.playerIndex ||
            !std::isfinite(update.lpfHz) || update.lpfHz < 0.0 || update.lpfHz > 20000.0 ||
            !std::isfinite(update.lpr) || update.lpr < 0.05 || update.lpr > 1.0 ||
            !std::isfinite(update.hpfHz) || update.hpfHz < 0.0 || update.hpfHz > 20000.0 ||
            !std::isfinite(update.hpr) || update.hpr < 0.05 || update.hpr > 1.0 ||
            !std::isfinite(update.bpfHz) || update.bpfHz < 0.0 || update.bpfHz > 20000.0 ||
            !std::isfinite(update.bpr) || update.bpr < 0.05 || update.bpr > 1.0) {
            error = "Python returned malformed filter controls.";
            return false;
        }
        const auto validPlayerEffectControlToken = [](const std::string& token,
                                                       double minimum,
                                                       double maximum) {
            if (token == "-")
                return true;
            if (token.size() > 256 || token.size() < 5 ||
                (token[0] != 'v' && token[0] != 'l') || token[1] != ':')
                return false;
            const auto middle = token.find(':', 2);
            if (middle == std::string::npos || middle == 2 ||
                middle + 1 >= token.size() ||
                token.find(':', middle + 1) != std::string::npos)
                return false;
            const auto parseList = [](const std::string& text, double minimum,
                                      double maximum, bool positive,
                                      std::vector<double>& output) {
                std::istringstream values(text);
                std::string part;
                while (std::getline(values, part, ',')) {
                    if (part.empty() || output.size() >= 8)
                        return false;
                    try {
                        std::size_t used = 0;
                        const double value = std::stod(part, &used);
                        if (used != part.size() || !std::isfinite(value) ||
                            (positive ? value <= 0.0 || value > maximum
                                      : value < minimum || value > maximum))
                            return false;
                        output.push_back(value);
                    } catch (...) {
                        return false;
                    }
                }
                return !output.empty();
            };
            std::vector<double> values;
            std::vector<double> durations;
            return parseList(token.substr(2, middle - 2), minimum, maximum, false,
                             values) &&
                   parseList(token.substr(middle + 1), 0.0, 4096.0, true,
                             durations) &&
                   values.size() == durations.size();
        };
        char modulationRecord = 0;
        int modulationPlayer = -1;
        if (!(input >> modulationRecord >> modulationPlayer >> update.bpnoise >>
              update.swell >> update.shape >> update.drive >>
              update.bpnoiseControlToken >> update.swellControlToken >>
              update.shapeControlToken >> update.driveControlToken >>
              update.bits >> update.bitsControlToken >>
              update.crush >> update.crushControlToken) ||
            modulationRecord != 'G' || modulationPlayer != update.playerIndex ||
            !std::isfinite(update.bpnoise) || update.bpnoise < 0.0 ||
            update.bpnoise > 10.0 || !std::isfinite(update.swell) ||
            update.swell < 0.0 || update.swell > 4.0 ||
            !std::isfinite(update.shape) || update.shape < 0.0 ||
            update.shape > 4.0 || !std::isfinite(update.drive) ||
            update.drive < 0.0 || update.drive > 4.0 ||
            !std::isfinite(update.bits) || update.bits < 0.0 ||
            update.bits > 24.0 ||
            !std::isfinite(update.crush) || update.crush < 1.0 ||
            update.crush > 128.0 ||
            !validPlayerEffectControlToken(update.shapeControlToken, 0.0, 4.0) ||
            !validPlayerEffectControlToken(update.driveControlToken, 0.0, 4.0) ||
            !validPlayerEffectControlToken(update.bitsControlToken, 0.0, 24.0) ||
            !validPlayerEffectControlToken(update.crushControlToken, 1.0, 128.0)) {
            error = "Python returned malformed filter-modulation controls.";
            return false;
        }
        char synthRecord = 0;
        int synthPlayer = -1;
        if (!(input >> synthRecord >> synthPlayer) ||
            synthRecord != 'S' || synthPlayer != update.playerIndex) {
            error = "Python returned malformed synth controls.";
            return false;
        }
        constexpr std::array<double, 7> minimum{0, 0, 0, 0, 0.01, -2000, 0.01};
        constexpr std::array<double, 7> maximum{100, 10, 100, 1, 3, 2000, 8};
        for (std::size_t index = 0; index < update.synthControls.size(); ++index) {
            auto& value = update.synthControls[index];
            if (!(input >> value) || !std::isfinite(value) ||
                value < minimum[index] || value > maximum[index]) {
                error = "Python returned an invalid synth control.";
                return false;
            }
        }
        char playerEffectRecord = 0;
        int playerEffectPlayer = -1;
        if (!(input >> playerEffectRecord >> playerEffectPlayer >>
              update.playerEffectUserIndex) ||
            playerEffectRecord != 'A' ||
            playerEffectPlayer != update.playerIndex ||
            update.playerEffectUserIndex < -1 ||
            (update.playerEffectUserIndex >= 0 &&
             static_cast<std::size_t>(update.playerEffectUserIndex) >=
                 userSynthCount)) {
            error = "Python returned an invalid persistent player-effect selection.";
            return false;
        }
        char effectValuesRecord = 0;
        int effectValuesPlayer = -1;
        if (!(input >> effectValuesRecord >> effectValuesPlayer) ||
            effectValuesRecord != 'W' ||
            effectValuesPlayer != update.playerIndex) {
            error = "Python returned malformed persistent-effect control values.";
            return false;
        }
        for (auto& value : update.playerEffectControlValues) {
            if (!(input >> value) || !std::isfinite(value) ||
                value < 0.0 || value > 1.0) {
                error = "Python returned invalid normalized player-effect controls.";
                return false;
            }
        }
        char effectControlsRecord = 0;
        int effectControlsPlayer = -1;
        if (!(input >> effectControlsRecord >> effectControlsPlayer) ||
            effectControlsRecord != 'X' ||
            effectControlsPlayer != update.playerIndex) {
            error = "Python returned malformed persistent-effect controls.";
            return false;
        }
        const auto validEffectControlToken = [](const std::string& token) {
            if (token == "-")
                return true;
            if (token.size() > 256 || token.size() < 5 ||
                (token[0] != 'v' && token[0] != 'l') || token[1] != ':')
                return false;
            const auto middle = token.find(':', 2);
            if (middle == std::string::npos || middle == 2 ||
                middle + 1 >= token.size() ||
                token.find(':', middle + 1) != std::string::npos)
                return false;
            const auto validNumberList = [](const std::string& text, double minimum,
                                            double maximum, bool positive,
                                            std::size_t& count) {
                if (text.empty() || text.front() == ',' || text.back() == ',' ||
                    text.find(",,") != std::string::npos)
                    return false;
                std::istringstream values(text);
                std::string part;
                count = 0;
                while (std::getline(values, part, ',')) {
                    if (part.empty() || count >= 8)
                        return false;
                    try {
                        std::size_t used = 0;
                        const double value = std::stod(part, &used);
                        if (used != part.size() || !std::isfinite(value) ||
                            (positive ? value <= 0.0 || value > maximum
                                      : value < minimum || value > maximum))
                            return false;
                    } catch (...) {
                        return false;
                    }
                    ++count;
                }
                return count > 0;
            };
            std::size_t valueCount = 0;
            std::size_t durationCount = 0;
            return validNumberList(token.substr(2, middle - 2), 0.0, 1.0,
                                  false, valueCount) &&
                   validNumberList(token.substr(middle + 1), 0.0, 4096.0,
                                   true, durationCount) &&
                   (durationCount == 1 || durationCount == valueCount);
        };
        for (auto& token : update.effectControlTokens) {
            if (!(input >> token) || !validEffectControlToken(token)) {
                error = "Python returned malformed persistent effect-control modulation.";
                return false;
            }
            if (token != "-" && update.playerEffectUserIndex < 0) {
                error = "Python returned persistent-effect modulation without an effect selection.";
                return false;
            }
        }
        update.playerEffects.clear();
        if (update.playerEffectUserIndex >= 0)
            update.playerEffects.push_back({
                update.playerEffectUserIndex, update.playerEffectControlValues,
                update.effectControlTokens});
        char chainRecord = 0;
        int chainPlayer = -1;
        std::size_t extraEffectCount = 0;
        if (!(input >> chainRecord >> chainPlayer >> extraEffectCount) ||
            chainRecord != 'J' || chainPlayer != update.playerIndex ||
            extraEffectCount >= kMaxPlayerEffectChain ||
            (extraEffectCount > 0 && update.playerEffectUserIndex < 0)) {
            error = "Python returned an invalid persistent effect-chain header.";
            return false;
        }
        for (std::size_t slot = 0; slot < extraEffectCount; ++slot) {
            PythonPlayerEffect effect;
            if (!(input >> effect.userSynthIndex) ||
                effect.userSynthIndex < 0 ||
                static_cast<std::size_t>(effect.userSynthIndex) >= userSynthCount) {
                error = "Python returned an invalid chained effect selection.";
                return false;
            }
            for (auto& value : effect.controlValues) {
                if (!(input >> value) || !std::isfinite(value) ||
                    value < 0.0 || value > 1.0) {
                    error = "Python returned invalid chained effect controls.";
                    return false;
                }
            }
            for (auto& token : effect.controlTokens) {
                if (!(input >> token) || !validEffectControlToken(token)) {
                    error = "Python returned malformed chained effect modulation.";
                    return false;
                }
            }
            update.playerEffects.push_back(std::move(effect));
        }
        const auto validNoteEffectControlToken =
            [](const std::string& token, double minimum, double maximum) {
                if (token == "-")
                    return true;
                if (token.size() > 256 || token.size() < 5 ||
                    (token[0] != 'v' && token[0] != 'l') || token[1] != ':')
                    return false;
                const auto middle = token.find(':', 2);
                if (middle == std::string::npos || middle == 2 ||
                    middle + 1 >= token.size() ||
                    token.find(':', middle + 1) != std::string::npos)
                    return false;
                const auto parseList = [](const std::string& text,
                                          double low, double high,
                                          bool durations,
                                          std::size_t& count) {
                    if (text.empty() || text.front() == ',' ||
                        text.back() == ',' || text.find(",,") != std::string::npos)
                        return false;
                    std::istringstream values(text);
                    std::string part;
                    count = 0;
                    while (std::getline(values, part, ',')) {
                        if (part.empty() || count >= 8)
                            return false;
                        try {
                            std::size_t used = 0;
                            const double value = std::stod(part, &used);
                            if (used != part.size() || !std::isfinite(value) ||
                                (durations ? value <= 0.0 || value > 4096.0
                                           : value < low || value > high))
                                return false;
                        } catch (...) {
                            return false;
                        }
                        ++count;
                    }
                    return count > 0;
                };
                std::size_t valueCount = 0;
                std::size_t durationCount = 0;
                return parseList(token.substr(2, middle - 2), minimum,
                                 maximum, false, valueCount) &&
                       parseList(token.substr(middle + 1), 0.0, 4096.0,
                                 true, durationCount) &&
                       (durationCount == 1 || durationCount == valueCount);
            };
        char noteEffectRecord = 0;
        int noteEffectPlayer = -1;
        if (!(input >> noteEffectRecord >> noteEffectPlayer) ||
            noteEffectRecord != 'Y' || noteEffectPlayer != update.playerIndex) {
            error = "Python returned malformed note-effect time-var controls.";
            return false;
        }
        constexpr std::array<double, 12> noteEffectMinimum{
            0.0, -1.0, -1.0, 0.0, -1.0, 0.0, 0.0, 0.0, 0.0, 0.0, -1.0, -24.0};
        constexpr std::array<double, 12> noteEffectMaximum{
            10.0, 4.0, 4.0, 1.0, 4.0, 1.0, 32.0, 40.0, 1.0, 32.0, 7.0, 24.0};
        for (std::size_t index = 0;
             index < update.noteEffectControlTokens.size(); ++index) {
            auto& token = update.noteEffectControlTokens[index];
            if (!(input >> token)) {
                error = "Python returned an incomplete note-effect control list.";
                return false;
            }
            if (!validNoteEffectControlToken(
                    token, noteEffectMinimum[index], noteEffectMaximum[index])) {
                error = "Python returned invalid note-effect time-var control " +
                        std::to_string(index) + ": " + token;
                return false;
            }
        }
        if (update.synthIndex == 57) {
            char controlRecord = 0;
            int controlPlayer = -1;
            auto validControlToken = [](const std::string& token) {
                if (token == "-") return true;
                if (token.size() > 256 || token.size() < 5 ||
                    (token[0] != 'v' && token[0] != 'l') || token[1] != ':')
                    return false;
                const auto delimiter = token.find(':', 2);
                return delimiter != std::string::npos && delimiter > 2 &&
                       delimiter + 1 < token.size() &&
                       token.find(':', delimiter + 1) == std::string::npos;
            };
            if (!(input >> controlRecord >> controlPlayer >> update.sampleControlToken >>
                  update.sampleRateControlToken) ||
                controlRecord != 'Q' || controlPlayer != update.playerIndex ||
                !validControlToken(update.sampleControlToken) ||
                !validControlToken(update.sampleRateControlToken)) {
                error = "Python returned malformed sample time-var controls.";
                return false;
            }
        }
        seenPlayers[static_cast<std::size_t>(update.playerIndex)] = true;
        update.stopped = stopped != 0;
        update.mousePan = mousePan != 0;
        update.mouseCutoff = mouseCutoff != 0;
        update.events.reserve(eventCount);
        for (std::size_t i = 0; i < eventCount; ++i) {
            char noteRecord = 0;
            PythonNoteEvent event;
            if (!(input >> noteRecord >> event.beat >> event.durationBeats >>
                  event.midiNote >> event.velocity >> event.attackSeconds >>
                  event.releaseSeconds >> event.delayBeats >> event.vibDepth >>
                  event.slide >> event.slideFrom >> event.slideDelay >>
                  event.bend >> event.bendDelay >> event.chop >> event.spin >>
                  event.cut >> event.coarse >> event.formant >> event.pshift >>
                  event.eventEffectUserSynthIndex) ||
                noteRecord != 'N' ||
                !std::isfinite(event.beat) || !std::isfinite(event.durationBeats) ||
                !std::isfinite(event.delayBeats) || event.delayBeats < 0.0 || event.delayBeats > 15.0 ||
                !std::isfinite(event.vibDepth) || event.vibDepth < 0.0 ||
                event.vibDepth > 10.0 ||
                !std::isfinite(event.slide) || event.slide < -1.0 ||
                event.slide > 4.0 ||
                !std::isfinite(event.slideFrom) || event.slideFrom < -1.0 ||
                event.slideFrom > 4.0 ||
                !std::isfinite(event.slideDelay) || event.slideDelay < 0.0 ||
                event.slideDelay > 1.0 ||
                !std::isfinite(event.bend) || event.bend < -1.0 ||
                event.bend > 4.0 ||
                !std::isfinite(event.bendDelay) || event.bendDelay < 0.0 ||
                event.bendDelay > 1.0 ||
                !std::isfinite(event.chop) || event.chop < 0.0 ||
                event.chop > 32.0 ||
                !std::isfinite(event.spin) || event.spin < 0.0 ||
                event.spin > 40.0 ||
                !std::isfinite(event.cut) || event.cut < 0.0 ||
                event.cut > 1.0 ||
                !std::isfinite(event.coarse) || event.coarse < 0.0 ||
                event.coarse > 32.0 ||
                !std::isfinite(event.formant) || event.formant < -1.0 ||
                event.formant > 7.0 ||
                !std::isfinite(event.pshift) || event.pshift < -24.0 ||
                event.pshift > 24.0 ||
                event.eventEffectUserSynthIndex < -1 ||
                (event.eventEffectUserSynthIndex >= 0 &&
                 static_cast<std::size_t>(event.eventEffectUserSynthIndex) >=
                     userSynthCount) ||
                event.beat < 0.0 || event.beat > update.lengthBeats ||
                event.durationBeats < 0.02 ||
                event.durationBeats > std::min(4096.0, update.lengthBeats * 8.0) + 1e-9 ||
                event.midiNote < 0 || event.midiNote > 127 ||
                event.velocity < 1 || event.velocity > 127 ||
                !std::isfinite(event.attackSeconds) || event.attackSeconds < 0.0 ||
                event.attackSeconds > 3.0 || !std::isfinite(event.releaseSeconds) ||
                event.releaseSeconds < 0.0 || event.releaseSeconds > 3.0) {
                error = "Python returned a malformed note event.";
                return false;
            }
            for (auto& controlValue : event.eventEffectControlValues) {
                if (!(input >> controlValue) || !std::isfinite(controlValue) ||
                    controlValue < 0.0 || controlValue > 1.0) {
                    error = "Python returned invalid per-note effect controls.";
                    return false;
                }
            }
            int effectChainCount = -1;
            if (!(input >> effectChainCount >>
                  event.eventEffectSecondUserSynthIndex) ||
                effectChainCount < 0 ||
                effectChainCount >
                    static_cast<int>(kMaxNoteEventEffectChain)) {
                error = "Python returned an invalid per-note effect-chain length.";
                return false;
            }
            event.eventEffectChainCount =
                static_cast<std::uint8_t>(effectChainCount);
            for (auto& controlValue :
                 event.eventEffectSecondControlValues) {
                if (!(input >> controlValue) || !std::isfinite(controlValue) ||
                    controlValue < 0.0 || controlValue > 1.0) {
                    error = "Python returned invalid second per-note effect controls.";
                    return false;
                }
            }
            const bool firstEffectValid =
                event.eventEffectUserSynthIndex >= 0 &&
                static_cast<std::size_t>(
                    event.eventEffectUserSynthIndex) < userSynthCount;
            const bool secondEffectValid =
                event.eventEffectSecondUserSynthIndex >= 0 &&
                static_cast<std::size_t>(
                    event.eventEffectSecondUserSynthIndex) < userSynthCount;
            if ((effectChainCount == 0 &&
                 (event.eventEffectUserSynthIndex != -1 ||
                  event.eventEffectSecondUserSynthIndex != -1)) ||
                (effectChainCount == 1 &&
                 (!firstEffectValid ||
                  event.eventEffectSecondUserSynthIndex != -1)) ||
                (effectChainCount == 2 &&
                 (!firstEffectValid || !secondEffectValid))) {
                error = "Python returned inconsistent per-note effect-chain indexes.";
                return false;
            }
            if (update.synthIndex == 57) {
                char bufferRecord = 0;
                int gate = 0;
                int loop = 0;
                if (!(input >> bufferRecord >> event.sampleSymbol >> event.sampleIndex >>
                      event.sampleRate >> gate >> event.sampleStart >> event.sampleEnd >>
                      loop) || bufferRecord != 'B' ||
                    event.sampleSymbol < 33 || event.sampleSymbol > 126 ||
                    event.sampleIndex < -1000000 || event.sampleIndex > 1000000 ||
                    !std::isfinite(event.sampleRate) ||
                    std::abs(event.sampleRate) < 0.0625 || std::abs(event.sampleRate) > 8.0 ||
                    (gate != 0 && gate != 1) ||
                    !std::isfinite(event.sampleStart) ||
                    !std::isfinite(event.sampleEnd) ||
                    event.sampleStart < 0.0 || event.sampleEnd > 1.0 ||
                    event.sampleStart >= event.sampleEnd ||
                    (loop != 0 && loop != 1)) {
                    error = "Python returned a malformed sample event.";
                    return false;
                }
                event.sampleGate = gate != 0;
                event.sampleLoop = loop != 0;
                if (event.sampleLoop && !event.sampleGate) {
                    error = "Python returned a looping sample without a bounded gate.";
                    return false;
                }
            }
            update.events.push_back(event);
        }
        std::sort(update.events.begin(), update.events.end(),
                  [](const PythonNoteEvent& a, const PythonNoteEvent& b) {
                      return a.beat < b.beat;
                  });
        std::vector<std::pair<double, int>> boundaries;
        boundaries.reserve(update.events.size() * 4);
        int activeNotes = 0;
        for (const auto& event : update.events) {
            double startBeat = std::fmod(event.beat + event.delayBeats, update.lengthBeats);
            if (startBeat < 0.0) startBeat += update.lengthBeats;
            const double fullCycles = std::floor(event.durationBeats / update.lengthBeats);
            if (fullCycles > 8.0 || activeNotes + static_cast<int>(fullCycles) > 8) {
                std::ostringstream message;
                message << "Player " << (update.playerIndex + 1)
                        << " exceeds 8-note polyphony across overlapping sustains.";
                error = message.str();
                return false;
            }
            activeNotes += static_cast<int>(fullCycles);
            const double remainder =
                event.durationBeats - fullCycles * update.lengthBeats;
            if (remainder <= 1e-9)
                continue;
            const double endBeat = startBeat + remainder;
            if (endBeat <= update.lengthBeats) {
                boundaries.emplace_back(startBeat, 1);
                boundaries.emplace_back(endBeat, -1);
            } else {
                boundaries.emplace_back(0.0, 1);
                boundaries.emplace_back(endBeat - update.lengthBeats, -1);
                boundaries.emplace_back(startBeat, 1);
                boundaries.emplace_back(update.lengthBeats, -1);
            }
        }
        std::sort(boundaries.begin(), boundaries.end(),
                  [](const auto& a, const auto& b) {
                      if (a.first != b.first) return a.first < b.first;
                      return a.second < b.second;
                  });
        for (const auto& boundary : boundaries) {
            activeNotes += boundary.second;
            if (activeNotes > 8) {
                std::ostringstream message;
                message << "Player " << (update.playerIndex + 1)
                        << " exceeds 8-note polyphony near beat " << boundary.first << '.';
                error = message.str();
                return false;
            }
        }
        pattern.players.push_back(std::move(update));
    }
    std::array<bool, 8> seenMutes{};
    for (std::size_t i = 0; i < muteCount; ++i) {
        char record = 0;
        int playerIndex = -1;
        int muted = -1;
        if (!(input >> record >> playerIndex >> muted) || record != 'M' ||
            playerIndex < 0 || playerIndex >= 8 || muted < 0 || muted > 1 ||
            seenMutes[static_cast<std::size_t>(playerIndex)]) {
            error = "Python returned an invalid player mute control (record, player index, or mute state).";
            return false;
        }
        seenMutes[static_cast<std::size_t>(playerIndex)] = true;
        pattern.mutes.push_back(PythonPlayerMute{playerIndex, muted != 0});
    }
    for (std::size_t i = 0; i < diskCount; ++i) {
        PythonDiskCommand command;
        char record = 0;
        int loop = 0;
        std::string pathHex;
        if (!(input >> record >> command.mode >> command.slot >> command.rate >>
              command.amp >> command.pan >> command.seconds >> loop >> pathHex) ||
            record != 'D' || command.mode < 0 || command.mode > 4 ||
            command.slot < 0 || command.slot > 7 || (loop != 0 && loop != 1) ||
            !std::isfinite(command.rate) || command.rate < 0.0625 || command.rate > 8 ||
            !std::isfinite(command.amp) || command.amp < 0 || command.amp > 2 ||
            !std::isfinite(command.pan) || command.pan < -1 || command.pan > 1 ||
            !std::isfinite(command.seconds) ||
            (command.mode == 3 && (command.seconds < .05 || command.seconds > 3600)) ||
            (command.mode != 3 && command.seconds != 0)) {
            error = "Python returned an invalid DiskIO command."; return false;
        }
        command.loop = loop != 0;
        if (command.mode == 1 || command.mode == 2) {
            if (pathHex.empty() || pathHex.size() > 4096 || pathHex.size() % 2) {
                error = "Python returned an invalid disk input path."; return false;
            }
            auto digit = [](char c) {
                return c >= '0' && c <= '9' ? c - '0' :
                       c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
            };
            for (std::size_t pos = 0; pos < pathHex.size(); pos += 2) {
                const auto high = digit(pathHex[pos]), low = digit(pathHex[pos + 1]);
                if (high < 0 || low < 0 || high * 16 + low < 32) {
                    error = "Python returned invalid disk path encoding."; return false;
                }
                command.path.push_back(static_cast<char>(high * 16 + low));
            }
        } else if (pathHex != "-") {
            error = "Python returned a path for a non-reading disk command."; return false;
        }
        pattern.diskCommands.push_back(std::move(command));
    }
    return true;
}
} // namespace

PortablePython& PortablePython::instance() {
    static PortablePython runtime;
    return runtime;
}

bool PortablePython::initialize(const std::filesystem::path& runtimeDirectory,
                                std::string& error) {
    LifecycleTrace trace("Python initialize including lock", this);
#if defined(_WIN32)
    std::lock_guard<std::mutex> lock(gPythonMutex);
    if (initialized_)
        return true;

    const auto dllPath = runtimeDirectory / L"python312.dll";
    gPython.module = LoadLibraryExW(dllPath.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!gPython.module) {
        error = "Could not load bundled Python 3.12 (python312.dll).";
        return false;
    }

    if (!loadFunction(gPython.module, "Py_SetPythonHome", gPython.setPythonHome) ||
        !loadFunction(gPython.module, "Py_InitializeEx", gPython.initializeEx) ||
        !loadFunction(gPython.module, "Py_IsInitialized", gPython.isInitialized) ||
        !loadFunction(gPython.module, "PyEval_SaveThread", gPython.evalSaveThread) ||
        !loadFunction(gPython.module, "PyRun_SimpleStringFlags", gPython.runSimpleStringFlags) ||
        !loadFunction(gPython.module, "PyGILState_Ensure", gPython.gilStateEnsure) ||
        !loadFunction(gPython.module, "PyGILState_Release", gPython.gilStateRelease)) {
        error = "The bundled Python runtime is missing required embedding functions.";
        return false;
    }

    static std::wstring pythonHome;
    pythonHome = runtimeDirectory.wstring();
    gPython.setPythonHome(pythonHome.c_str());
    gPython.initializeEx(0);
    if (!gPython.isInitialized()) {
        error = "Python failed to initialize from the bundled runtime.";
        return false;
    }

    // The interpreter must not retain the GIL on the thread that initialized
    // it; editor-triggered evaluations may come from a different host thread.
    gPython.evalSaveThread();
    initialized_ = true;
    return true;
#else
    (void)runtimeDirectory;
    error = "The portable embedded Python runtime is currently packaged for Windows.";
    return false;
#endif
}

bool PortablePython::evaluate(const std::filesystem::path& runtimeDirectory,
                             const std::string& namespaceName,
                             const std::string& source,
                              const std::vector<std::string>& userSynthNames,
                             PythonPattern& pattern,
                             std::string& error) {
    if (source.size() > 64 * 1024) {
        error = "Code is limited to 64 KB in this prototype.";
        return false;
    }
    if (!initialize(runtimeDirectory, error))
        return false;

#if defined(_WIN32)
    const auto number = gScriptNumber.fetch_add(1, std::memory_order_relaxed);
    const auto base = std::filesystem::temp_directory_path() /
                      (L"dexter-python-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                       std::to_wstring(number));
    const auto sourcePath = base.wstring() + L".py";
    const auto resultPath = base.wstring() + L".out";

    {
        std::ofstream sourceFile(sourcePath, std::ios::binary);
        if (!sourceFile) {
            error = "Could not create a temporary Python source file.";
            return false;
        }
        sourceFile.write(source.data(), static_cast<std::streamsize>(source.size()));
    }

    const auto sourceUtf8 = pathAsUtf8(sourcePath);
    const auto resultUtf8 = pathAsUtf8(resultPath);
    const auto script = makeEvaluationScript(sourceUtf8, resultUtf8, namespaceName,
                                             userSynthNames);
    int result = -1;
    {
        std::lock_guard<std::mutex> lock(gPythonMutex);
        const int gil = gPython.gilStateEnsure();
        result = gPython.runSimpleStringFlags(script.c_str(), nullptr);
        gPython.gilStateRelease(gil);
    }

    bool success = false;
    if (result == 0)
        success = parseResult(resultPath, pattern, userSynthNames.size(), error);
    else
        error = "Python could not evaluate the editor script.";

    std::error_code ignored;
    std::filesystem::remove(sourcePath, ignored);
    std::filesystem::remove(resultPath, ignored);
    return success;
#else
    (void)namespaceName;
    (void)source;
    (void)pattern;
    return false;
#endif
}

bool PortablePython::checkCompatibility(const std::filesystem::path& runtimeDirectory,
                                       const std::string& source,
                                       const std::vector<std::string>& userSynthNames,
                                       std::string& report,
                                       std::string& error) {
    if (source.size() > 64 * 1024) {
        error = "Code is limited to 64 KB in this prototype.";
        return false;
    }
    if (!initialize(runtimeDirectory, error))
        return false;

#if defined(_WIN32)
    const auto number = gScriptNumber.fetch_add(1, std::memory_order_relaxed);
    const auto base = std::filesystem::temp_directory_path() /
                      (L"dexter-check-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                       std::to_wstring(number));
    const auto sourcePath = base.wstring() + L".py";
    const auto reportPath = base.wstring() + L".txt";
    {
        std::ofstream sourceFile(sourcePath, std::ios::binary);
        if (!sourceFile) {
            error = "Could not create a temporary Python source file for compatibility checking.";
            return false;
        }
        sourceFile.write(source.data(), static_cast<std::streamsize>(source.size()));
    }

    const auto script = makeCompatibilityScript(pathAsUtf8(sourcePath),
                                                pathAsUtf8(reportPath),
                                                userSynthNames);
    int result = -1;
    {
        std::lock_guard<std::mutex> lock(gPythonMutex);
        const int gil = gPython.gilStateEnsure();
        result = gPython.runSimpleStringFlags(script.c_str(), nullptr);
        gPython.gilStateRelease(gil);
    }

    bool success = false;
    if (result == 0) {
        std::ifstream reportFile(reportPath, std::ios::binary);
        if (reportFile) {
            std::ostringstream output;
            output << reportFile.rdbuf();
            report = output.str();
            success = !report.empty();
        }
        if (!success)
            error = "The compatibility checker did not produce a report.";
    } else {
        error = "The embedded Python compatibility checker could not run.";
    }

    std::error_code ignored;
    std::filesystem::remove(sourcePath, ignored);
    std::filesystem::remove(reportPath, ignored);
    return success;
#else
    (void)source;
    (void)report;
    error = "The portable embedded Python runtime is currently packaged for Windows.";
    return false;
#endif
}
