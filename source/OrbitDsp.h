#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <utility>
// Voice building blocks for Orbit: filter, envelope, unison layout and glide.
//
// All laws here were found by comparing designs with the reference synth's audio
// output. No recorded data is stored. Results and open points: Orbit-QA.md.
// Nothing here allocates or locks. set() and layout() use a few trigonometric
// calls, so call them when a control changes, not for every sample.
namespace orbitdsp {
constexpr double pi = 3.14159265358979323846, root2 = 1.41421356237309504880;

// Filter of 12 to 72 dB/oct (slope 1 to 6). Low, high and band pass and the shelves
// are Butterworth designs of order 2 * slope whose sharpest pair is scaled by Q.
// Peak and notch are Butterworth designs of order `slope` turned into band filters.
// Sections are trapezoidal state-variable filters.
struct Filter {
    enum Type { lowPass, highPass, bandPass, notch, peak, lowShelf, highShelf };
    static constexpr int maxSections = 6;

    // cutoff in Hz (20 to 20480), q 0.1 to 12, gain as a linear factor (0.25 to 4, for peak and shelves).
    void set(Type type, int slope, double cutoff, double q, double gain, double sampleRate) {
        slope = std::clamp(slope, 1, maxSections);
        q = std::clamp(q, .1, 12.);
        warp = std::tan(pi * std::min(std::clamp(cutoff, 20., 20480.), .499 * sampleRate) / sampleRate);
        const double amount = std::sqrt(std::clamp(gain, .25118864, 3.9810717));
        count = 0;
        if (type == peak || type == notch) band(type, slope, q, amount);
        else cascade(type, slope, q, amount);
    }
    void reset() { for (auto& channel : state) for (auto& s : channel) s = {}; }
    float tick(float input, int channel) {
        double x = input;
        for (int i = 0; i < count; ++i) x = run(sections[size_t(i)], state[size_t(channel)][size_t(i)], x);
        return float(x);
    }
    // Copies the design but not the signal history, for sharing one design between voices.
    void copyDesign(const Filter& other) { sections = other.sections; count = other.count; warp = other.warp; }

private:
    struct Section { double a1, a2, a3, high, mid, low; };
    struct State { double s1 = 0, s2 = 0; };
    std::array<Section, maxSections> sections {};
    std::array<std::array<State, maxSections>, 2> state {};
    int count = 0;
    double warp = 0;

    static double run(const Section& c, State& z, double x) {
        const double v3 = x - z.s2, v1 = c.a1 * z.s1 + c.a2 * v3, v2 = z.s2 + c.a2 * z.s1 + c.a3 * v3;
        z.s1 = 2 * v1 - z.s1;
        z.s2 = 2 * v2 - z.s2;
        return c.high * x + c.mid * v1 + c.low * v2;
    }
    // (n2 s^2 + n1 s + n0) / (s^2 + d1 s + d0)
    void add(double n2, double n1, double n0, double d1, double d0) {
        const double w = std::sqrt(d0), g = warp * w, k = d1 / w, a1 = 1 / (1 + g * (g + k));
        sections[size_t(count++)] = { a1, g * a1, g * g * a1, n2, n1 / w - n2 * k, n0 / d0 - n2 };
    }
    void cascade(Type type, int slope, double q, double amount) {
        const double r = std::pow(amount, .5 / slope), rr = r * r;
        for (int i = 0; i < slope; ++i) {
            double Q = .5 / std::sin(pi * (2 * i + 1) / (4. * slope));
            if (i == 0) Q *= root2 * q;
            switch (type) {
                case highPass:  add(1, 0, 0, 1 / Q, 1); break;
                case bandPass:  add(0, 1, 0, 1 / Q, 1); break;
                case lowShelf:  add(1, r / Q, rr, 1 / (r * Q), 1 / rr); break;
                case highShelf: add(rr * rr, r * rr / Q, rr, r / Q, rr); break;
                default:        add(0, 0, 1, 1 / Q, 1);
            }
        }
    }
    // The two band sections (each s^2 + first s + second) of a low-pass pair with radius r and quality Q.
    static std::array<std::pair<double, double>, 2> split(double r, double Q, double width) {
        const std::complex<double> p(-r * width / (2 * Q), r * width * std::sqrt(std::max(0., 1 - 1 / (4 * Q * Q))));
        const auto d = std::sqrt(p * p - 4.);
        auto a = (p + d) / 2., b = (p - d) / 2.;
        if (std::abs(a) > std::abs(b)) std::swap(a, b);
        return { { { -2 * a.real(), std::norm(a) }, { -2 * b.real(), std::norm(b) } } };
    }
    void band(Type type, int n, double q, double amount) {
        const double width = n == 1 ? 1 / q : 2 / std::log(2.) * std::asinh(1 / (2 * root2 * q));
        const double up = std::pow(amount, 1. / n), down = 1 / up;
        for (int j = n / 2 - 1; j >= 0; --j) {
            const double Q = .5 / std::cos(pi * (n % 2 ? double(j + 1) / n : (2 * j + 1) / (2. * n)));
            const auto poles = split(type == peak ? down : 1, Q, width), zeros = split(type == peak ? up : 1, Q, width);
            for (size_t m = 0; m < 2; ++m)
                if (type == peak) add(1, zeros[m].first, zeros[m].second, poles[m].first, poles[m].second);
                else add(1, 0, 1, poles[m].first, poles[m].second);
        }
        if (n % 2) {
            if (type == peak) add(1, up * width, 1, down * width, 1);
            else add(1, 0, 1, width, 1);
        }
    }
};

// Delay, attack, hold, decay, sustain, release with curves from -1 to 1 (0 is linear).
// After a note-off the level follows whichever falls faster: the decay towards the
// sustain level, or the release from it. Single precision on purpose: the reference
// rounds the same way.
struct Envelope {
    struct Settings {   // times in seconds
        float delay = 0, attack = .01f, hold = 0, decay = .1f, sustain = 1, release = .1f;
        float attackCurve = 0, decayFalloff = 0, releaseFalloff = 0;
    };
    float level = 0;
    bool active = true;

    void start() { *this = {}; }
    float tick(const Settings& s, float sampleRate, bool held) {
        const float dt = 1 / sampleRate, range = 1 - s.sustain;
        if (!held) {
            // The release curve runs from max(sustain, 0.01) down to 0 (the 0.01 floor was measured with a sustain of 0.0064).
            const float base = std::max(s.sustain, .01f);
            float next = fall(level / base, s.releaseFalloff, dt / s.release) * base;
            if (level > s.sustain && range > 0) next = std::min(next, decayed(s, range, dt));
            level = std::max(next, 0.f);
            if (level <= 0) active = false;
            return level;
        }
        if (stage == 0) {
            if (waited < int(s.delay * sampleRate)) { ++waited; return level = 0; }
            stage = 1;
            waited = 0;
        }
        if (stage == 1) {
            position += dt / s.attack;
            if (!(position < 1)) { position = 1; stage = 2; }
            level = s.attackCurve == 0 ? position : std::pow(position, std::exp(-s.attackCurve));
        }
        else if (stage == 2 && waited < int(s.hold * sampleRate)) ++waited;
        else {
            stage = 3;
            if (range > 0) level = level > s.sustain ? decayed(s, range, dt) : s.sustain;
        }
        return level;
    }

private:
    int stage = 0, waited = 0;
    float position = 0;

    float decayed(const Settings& s, float range, float dt) const {
        return std::max(s.sustain, fall((level - s.sustain) / range, .99f * s.decayFalloff, dt / s.decay) * range + s.sustain);
    }
    // One sample down a curve that runs from 1 to 0. `step` is the share of the stage per sample.
    static float fall(float x, float curve, float step) {
        if (!(x > 0)) return 0;
        if (curve == 0) return x - step;
        if (curve < 0) {
            const float inverse = std::exp(-curve), linear = std::pow(x, inverse) - step;
            return linear > 0 ? std::pow(linear, 1 / inverse) : 0.f;
        }
        const float k = .99f * curve;
        return x * (1 - 3 * k * step) - (1 - k) * step;
    }
};

// Unison voices: pitch ratio, left and right gain, and start phase. Everything is
// deterministic, as on the reference.
struct Unison {
    static constexpr int maxVoices = 8;
    enum Mode { balanced, even, harmonic, octaves };   // the reference's state calls the last two "linear" and "exponential"
    struct Voice { double ratio = 1, phase = 0; float left = 1, right = 1; };

    // detune in cents (0 to 200), spread and blend 0 to 1, param -1 to 1.
    static void layout(std::array<Voice, maxVoices>& out, int voices, Mode mode,
                       double detune, double spread, double blend, double param) {
        const int n = std::clamp(voices, 1, maxVoices);
        if (n == 1) { out[0] = {}; return; }
        constexpr double offsets[maxVoices] = { .117650, -.035823, -.136694, .046698, .195045, .162268, -.038584, .008815 };
        const bool stacked = mode == harmonic || mode == octaves;
        for (int i = 0; i < n; ++i) {
            auto& v = out[size_t(i)];
            const bool centre = stacked ? i == 0 : 2 * i == n - 1;
            const double x = 2. * i / (n - 1) - 1;
            double cents = centre ? 0 : detune / 2 * (stacked ? x : std::copysign(std::pow(std::abs(x), std::pow(5., param)), x));
            if (mode == balanced && !centre) cents += detune / (n - 1) * offsets[i];
            v.ratio = std::exp2(cents / 1200);
            if (mode == harmonic) v.ratio *= 1 + i * (1 + param);
            if (mode == octaves) v.ratio *= std::exp2(i * (1 + param));
            const double turns = mode == balanced ? .61803398874989485 * (i * (i + 1) / 2) : mode == even ? double(i) / n : 0;
            v.phase = turns - std::floor(turns);

            // Full blend: every voice at equal power, panned alternately left and right.
            // Zero blend: only the voice or the two voices nearest the centre.
            const int side = i - (n % 2 && 2 * i > n && !stacked ? 1 : 0);
            const bool leftFirst = side % 2 == 0, panned = !centre || (stacked && n == 2);
            const double angle = !panned ? pi / 4 : pi / 4 * (1 - spread), wide = std::sqrt(2. / n);
            const double near = wide * std::cos(angle), far = wide * std::sin(angle);
            const bool inner = stacked ? i == 0 : std::abs(2 * i - (n - 1)) <= 1;
            const double middle = !inner ? 0 : centre ? 1 : 1 / root2;
            v.left = float(middle + blend * ((leftFirst ? near : far) - middle));
            v.right = float(middle + blend * ((leftFirst ? far : near) - middle));
        }
    }
};

// Pitch glide: linear in semitones over a fixed time, whatever the interval.
struct Glide {
    float from = 0, to = 0;
    int elapsed = 0, length = 0;
    void jump(float note) { from = to = note; elapsed = length = 0; }
    void start(float current, float note, float seconds, float sampleRate) {
        from = current; to = note; elapsed = 0; length = std::max(0, int(std::lround(seconds * sampleRate)));
    }
    float pitch() const { return elapsed >= length ? to : from + (to - from) * float(elapsed) / float(length); }
    void advance(int samples) { elapsed = std::min(length, elapsed + samples); }
};
}
