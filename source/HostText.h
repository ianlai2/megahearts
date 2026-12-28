#pragma once
// Host-facing parameter helpers shared by Rack.h (Divide, Relay) and Orbit.h.
// Each curve and text rule here was measured black-box against the reference
// host parameter lists (2001 normalised points per parameter, see
// Rack-QA.md / Orbit-QA.md). Values are computed from the normalised value
// exactly as measured: float32 normalised input, double arithmetic, printf
// rounding, U+2212 minus sign and U+202F narrow no-break space before units.
#include "Engine.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace hosttext {
using S = juce::String;
inline const S nb() { return S(juce::CharPointer_UTF8("\xe2\x80\xaf")); }   // U+202F
inline const S minus() { return S(juce::CharPointer_UTF8("\xe2\x88\x92")); } // U+2212
inline S fmt(const char* f, double v) { char b[64]; std::snprintf(b, sizeof b, f, v); return S(b).replace("-", minus()); }
inline double roundAway(double x) { return std::copysign(std::floor(std::abs(x) + .5), x); }

// Gain: amplitude = 0.05 * ((1 + 20*sqrt(10))^norm - 1); 0 dB at 0.73137946, +10 dB at 1.
constexpr double gainBase = 64.24555320336759; // 1 + 20*sqrt(10)
inline double gainAmpD(double norm) { return .05 * (std::pow(gainBase, norm) - 1.); }
constexpr float gainUnity = 0.73137946f;
// The references keep the plain amplitude internally; at the default normalised
// value it is exactly 1 (measured: single-band Multipass is bit-identical to the
// input), while the curve itself gives 0.99999994 there.
inline float gainAmp(float norm) {
    return norm == gainUnity ? 1.f : float(gainAmpD(double(norm)));
}
// Audio coefficients with the references' single-precision rounding, read from
// their output with a constant 1.0 at the input (300 gain/pan pairs). Both factors
// are one float step off at their neutral values (1.0000001 and 0.99999994) and
// multiply to exactly 1. What remains is the last-bit rounding of the references'
// own sine and exponential, which shows only when the output is near or above full
// scale (see Rack-QA.md).
inline float gainCoef(float norm) {
    const float product = norm * 4.16271251f; // ln(1 + 20*sqrt(10))
    return std::max(0.f, (float(std::exp(double(product))) - 1.f) * .05f);
}
struct PanCoef { float left, right; };
inline PanCoef panCoef(float norm) {
    constexpr float quarter = .78539816f, root2 = 1.41421356f;
    const float position = 2.f * norm - 1.f;
    const float l = (1.f - position) * quarter, r = (1.f + position) * quarter;
    return {float(std::sin(double(l))) * root2, float(std::sin(double(r))) * root2};
}
inline S dbText(double amp) {
    if (!(amp > 0)) return minus() + "Inf dB";
    return fmt("%+.2f", 20. * std::log10(amp)) + nb() + "dB";
}
inline S gainText(double norm) {
    // The default normalised value is exactly 0 dB in the references ("+0.00 dB").
    return dbText(float(norm) == gainUnity ? 1. : gainAmpD(double(float(norm))));
}
inline S thresholdText(double norm) { return dbText(double(float(norm))); }

// Pan: equal power, sqrt(2) at the hard side, exactly 1 at the centre.
inline S panText(double norm) {
    const float r = float(norm);
    if (r == .5f) return "<C>";
    const float v = (r - .5f) * 200.f;
    return fmt("%.0f", std::abs(double(v))) + nb() + "%" + nb() + (v < 0 ? "L" : "R");
}
// Percent with one decimal below 10 and none above; rounded to 0.1 first.
inline S percentValue(double v) {
    const double q = roundAway(v * 10.) / 10.;
    return fmt(std::abs(q) < 10. ? "%.1f" : "%.0f", q) + nb() + "%";
}
inline S percentText(double norm) { return percentValue(double(float(norm)) * 100.); }
inline S bipolarText(double norm) { return percentValue((double(float(norm)) - .5) * 200.); }
// The references hold the depth as a float (3 = 300 %) before formatting it.
inline S depth300Text(double norm) { return percentValue(double(float(norm) * 3.f) * 100.); }
inline S macroText(double norm) { return fmt("%.0f", double(float(norm) * 100.f)) + nb() + "%"; }
inline S phaseText(double norm) { return fmt("%.0f", double((float(norm) - .5f) * 360.f)) + S(juce::CharPointer_UTF8("\xc2\xb0")); }
inline S pitchText(double norm) { return fmt("%+.2f", double((float(norm) - .5f) * 120.f)); }
// Three significant digits, at most two decimals. The references round to three
// significant digits, hold that as a float32, then print it (so 0.155 prints as
// 0.16 but 0.105 as 0.10): 0 mismatches over 2001 points for Hz, ms and s.
inline double sig3f(double v) {
    char b[32]; std::snprintf(b, sizeof b, "%.3g", v);
    return double(float(std::strtod(b, nullptr)));
}
inline S sig3(double v) {
    const double shown = v > 0 ? sig3f(v) : v;
    // Decimals follow the value before rounding ("10.00 kHz" just below 10 kHz),
    // except for a float rounding error: 99.99999 shows as 100, not 100.0.
    const int dec = v <= 0 ? 2 : juce::jlimit(0, 2, 2 - int(std::floor(std::log10(v * 1.000001))));
    return fmt(dec == 2 ? "%.2f" : dec == 1 ? "%.1f" : "%.0f", shown);
}
inline S hzText(double hz) { return hz >= 1000. ? sig3(hz / 1000.) + nb() + "kHz" : sig3(hz) + nb() + "Hz"; }
inline S msText(double ms) { return ms >= 1000. ? sig3(ms / 1000.) + nb() + "s" : sig3(ms) + nb() + "ms"; }

// Curves from normalised value.
inline double splitHz(double norm) { return 60. * std::pow(200., norm); }
inline double lfoHz(double norm) { return .1 * std::pow(500., norm); }
inline double envMs(double norm) { return 10000. * norm * norm * norm * norm; }
inline double glideMs(double norm) { return 50. * (std::pow(101., norm) - 1.); }

inline juce::StringArray noteNames(bool withHz) {
    static const char* n[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    juce::StringArray out;
    for (int m = 24; m <= 108; ++m) {
        S s = S(n[m % 12]) + S(m / 12 - 1);
        if (withHz) {
            const double hz = 440. * std::pow(2., (m - 69) / 12.);
            s += " (" + (hz < 1000. ? S(hz < 100. ? fmt("%.2f", hz) : fmt("%.1f", hz)) : fmt("%.0f", hz)) + nb() + "Hz)";
        }
        out.add(s);
    }
    return out;
}

// Text to normalised value, measured on the references (typed values and the
// "Enter value" field): units optional, U+2212 accepted, "50%" on a gain means
// amplitude, pan takes "30 L"/"25 R"/"C", times take ms or s, choices match by
// name (case-insensitive, or by the start of the name).
inline S plainText(const S& t) { return t.replace(minus(), "-").replace(nb(), " ").trim(); }
inline double number(const S& t) { return plainText(t).retainCharacters("0123456789.-+eE").getDoubleValue(); }
inline double clamp01(double v) { return juce::jlimit(0., 1., v); }
inline double dbOrInf(const S& t, double& amp) {
    if (t.containsIgnoreCase("inf")) return amp = 0.;
    return amp = t.contains("%") ? number(t) / 100. : std::pow(10., number(t) / 20.);
}
inline double parseGain(const S& t) { double a; dbOrInf(t, a); return clamp01(std::log1p(a / .05) / std::log(gainBase)); }
inline double parseThreshold(const S& t) { double a; dbOrInf(t, a); return clamp01(a); }
inline double parsePan(const S& t) {
    const S u = plainText(t).toUpperCase();
    const double v = number(u);
    if (!u.containsAnyOf("0123456789")) return .5;
    return clamp01(.5 + (u.contains("L") ? -std::abs(v) : u.contains("R") ? std::abs(v) : v) / 200.);
}
inline std::function<double(const S&)> parseScaled(double perUnit, double offset = 0.) {
    return [=](const S& t) { return clamp01(offset + number(t) / perUnit); };
}
inline double parseHzValue(const S& t) { return number(t) * (plainText(t).containsIgnoreCase("k") ? 1000. : 1.); }
inline double parseLfoHz(const S& t) { return clamp01(std::log(std::max(.1, parseHzValue(t)) / .1) / std::log(500.)); }
inline double parseMsValue(const S& t) {
    const S u = plainText(t).toLowerCase();
    return number(u) * (u.contains("s") && !u.contains("ms") ? 1000. : 1.);
}
inline double parseEnvMs(const S& t) { return clamp01(std::pow(std::max(0., parseMsValue(t)) / 10000., .25)); }
inline double parseGlideMs(const S& t) { return clamp01(std::log1p(std::max(0., parseMsValue(t)) / 50.) / std::log(101.)); }

// Registers a host parameter whose plain value IS the normalised value (0..1).
// `text` maps the normalised value to the host string; the editor uses the same.
inline int raw(Engine& e, const S& group, const S& label, const S& hostName, float initial,
               std::function<S(double)> text, const S& unit = {}, std::function<double(const S&)> parse = {}) {
    // The references expose no VST3 units string (the unit is part of the text),
    // so `unit` is not passed to the host.
    juce::ignoreUnused(unit);
    const int k = e.add(group, label, 0.f, 1.f, initial, 0.f);
    auto& c = e.at(k);
    c.hostName = hostName;
    c.toText = [text](float v, int) { return text(double(v)); };
    c.normText = [text](double v, int) { return text(v); };
    auto p = parse ? parse : parseScaled(100.);
    c.fromText = [p](const S& t) { return float(p(t)); };
    return k;
}
inline int flag(Engine& e, const S& group, const S& label, const S& hostName, const S& off, const S& on, bool initial = false) {
    const int k = e.add(group, label, 0.f, 1.f, initial ? 1.f : 0.f, 1.f);
    auto& c = e.at(k);
    c.hostName = hostName; c.boolean = true; c.options = {off, on};
    return k;
}
// Choice in the normalised domain, rounding as the references do.
inline int index(float norm, int n) {
    // Float32 product, then round half up: 0.1f*5 = 0.5 -> 1, 0.7f*5 = 3.5 -> 4.
    return juce::jlimit(0, n - 1, int(std::floor(norm * float(n - 1) + .5f)));
}
inline int pick(Engine& e, const S& group, const S& label, const S& hostName, juce::StringArray items, int initial = 0) {
    const int n = items.size();
    auto text = [items, n](double v) { return items[index(float(v), n)]; };
    auto parse = [items, n](const S& t) {
        const S u = plainText(t);
        int i = items.indexOf(u, true);
        for (int j = 0; i < 0 && j < n; ++j) if (items[j].startsWithIgnoreCase(u) && u.isNotEmpty()) i = j;
        return n > 1 ? std::max(0, i) / double(n - 1) : 0.;
    };
    const int k = raw(e, group, label, hostName, n > 1 ? float(initial) / float(n - 1) : 0.f, text, {}, parse);
    e.at(k).options.clear();
    e.at(k).hostSteps = n; // the references report the choice count as steps
    return k;
}
inline int integer(Engine& e, const S& group, const S& label, const S& hostName, int lo, int hi, int initial) {
    const int k = e.add(group, label, float(lo), float(hi), float(initial), 1.f);
    auto& c = e.at(k);
    c.hostName = hostName;
    c.toText = [](float v, int) { return S(juce::roundToInt(v)); };
    c.hostSteps = hi - lo + 1;
    // Single-precision ties, as in index(): 315 of 315 values around them match.
    c.normText = [lo, hi](double t, int) { return S(lo + index(float(t), hi - lo + 1)); };
    return k;
}
// Hidden (non-host) control with a stable readable state ID "x.<group>.<label>".
inline int hidden(Engine& e, int k) {
    auto& c = e.at(k);
    c.hidden = true;
    if (c.id.isEmpty()) c.id = ("x." + c.group + "." + c.label).replace(" ", "_");
    return k;
}

// Modulation sources every reference rack/synth exposes on the host.
struct Lfo { int rate, numerator, denominator, sync, depth, shape, phase, threshold, retrigger; };
struct Env { int attack, decay, sustain, release, depth, threshold, linear, legato, mode; };
inline Lfo addLfo(Engine& e, int n) {
    const S g = "LFO " + S(n), h = "LFO " + S(n) + " > ";
    Lfo l;
    l.rate = raw(e, g, "Rate", h + "Rate", 0.37051171f, [](double v) { return hzText(lfoHz(double(float(v)))); }, "Hz", parseLfoHz);
    l.numerator = integer(e, g, "Rate Numerator", h + "Rate Numerator", 1, 64, 4);
    l.denominator = pick(e, g, "Rate Denominator", h + "Rate Denominator", {"4","4t","8","8t","16","16t","32"}, 4);
    l.sync = pick(e, g, "Sync Mode", h + "Sync Mode", {"free","sync"}, 0);
    l.depth = raw(e, g, "Depth", h + "Depth", 1.f, percentText, "%");
    l.shape = pick(e, g, "Shape", h + "Shape", {"Sine","Triangle","Square","Saw","Smooth noise","Stepped noise"}, 0);
    l.phase = raw(e, g, "Phase", h + "Phase", .5f, phaseText, {}, parseScaled(360., .5));
    l.threshold = raw(e, g, "Threshold", h + "Threshold", .1f, thresholdText, {}, parseThreshold);
    l.retrigger = pick(e, g, "Retrigger", h + "Retrigger", {"Off","On","S & H"}, 0);
    return l;
}
inline Env addEnv(Engine& e, int n) {
    const S g = "ENV " + S(n), h = "ENV " + S(n) + " > ";
    auto time = [](double v) { return msText(envMs(double(float(v)))); };
    Env m;
    m.attack = raw(e, g, "Attack", h + "Attack", 0.31622776f, time, {}, parseEnvMs);
    m.decay = raw(e, g, "Decay", h + "Decay", 0.31622776f, time, {}, parseEnvMs);
    m.sustain = raw(e, g, "Sustain", h + "Sustain", 1.f, percentText, "%");
    m.release = raw(e, g, "Release", h + "Release", 0.31622776f, time, {}, parseEnvMs);
    m.depth = raw(e, g, "Depth", h + "Depth", 1.f / 3.f, depth300Text, "%", parseScaled(300.));
    m.threshold = raw(e, g, "Threshold", h + "Threshold", .1f, thresholdText, {}, parseThreshold);
    m.linear = pick(e, g, "Linear", h + "Linear", {"Exp","Lin"}, 1);
    m.legato = flag(e, g, "Legato", h + "Legato", "Off", "On", true);
    m.mode = pick(e, g, "Mode", h + "Mode", {"Peak","RMS","ADSR"}, 0);
    return m;
}
inline int addUnused(Engine& e, int from, int to) {
    int first = -1;
    for (int i = from; i <= to; ++i) {
        int k = raw(e, "MIDI", "Unused " + S(i), "MIDI > Unused " + S(i), 0.f, percentText, "%");
        if (first < 0) first = k;
    }
    return first;
}
inline int addSlots(Engine& e, int from, int to) {
    int first = -1;
    for (int i = from; i <= to; ++i) {
        int k = raw(e, "Automation " + S(1 + (i - 1) / 8), "Slot " + S(i), "Automation slot " + S(i) + " > Value", 0.f, percentText, "%");
        if (first < 0) first = k;
    }
    return first;
}
} // namespace hosttext
