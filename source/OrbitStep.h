#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>
// Band-limited waveform helpers for Orbit.
//
// The saw and pulse use a minimum-phase band-limited step, generated here when
// the library loads: a sinc at the Nyquist frequency, 32 zero crossings each side,
// Hann window, 256 points per sample, made minimum phase through a cepstrum padded
// to twice its length with the spectrum floored at 1e-5, integrated (trapezoid
// rule), and read with linear interpolation. There are no fitted numbers. The settings were found by
// comparing designs with audio measurements of the reference synth. No recorded
// data is stored here. See Orbit-QA.md. Positions are in output samples, so the
// step is the same at every sample rate.
namespace orbitstep {
constexpr int oversample = 256, length = 64;

struct Step {
    static constexpr int size = length * oversample;
    std::array<float, size + 1> table {};   // one guard point at the end
    float delay = 0;                        // mean delay less the one-sample lead; keeps the saw centred

    Step() {
        constexpr int n = size * 2;             // the cepstrum is padded to twice the length
        constexpr double floor = 1.0e-5;        // spectrum floor, -100 dB
        constexpr double pi = 3.14159265358979323846;

        std::vector<std::complex<double>> x(n), roots(n / 2);
        for (int i = 0; i < n / 2; ++i) roots[size_t(i)] = std::polar(1., -2 * pi * i / n);
        for (int i = 0; i < size; ++i) {
            const double t = pi * (double(i) / oversample - length / 2);
            const double hann = .5 - .5 * std::cos(2 * pi * i / (size + 1));
            x[size_t(i)] = (i == size / 2 ? 1. : std::sin(t) / t) * hann / oversample;
        }
        transform(x, roots, false);
        for (auto& v : x) v = std::log(std::max(std::abs(v), floor));
        transform(x, roots, true);
        for (int i = 1; i < n / 2; ++i) x[size_t(i)] *= 2;
        for (int i = n / 2; i < n; ++i) x[size_t(i)] = 0;
        transform(x, roots, false);
        for (auto& v : x) v = std::exp(v);
        transform(x, roots, true);

        // Integrate with the trapezoid rule and scale the final value to 1.
        double total = 0, sum = 0, area = 0;
        for (int i = 0; i < size; ++i) total += x[size_t(i)].real();
        for (int i = 0; i < size; ++i) {
            const double v = x[size_t(i)].real(), height = (sum + v / 2) / total;
            table[size_t(i)] = float(height);
            sum += v;
            area += 1 - height;
        }
        table[size] = 1;
        delay = float(area / oversample - 1);
    }

private:
    static void transform(std::vector<std::complex<double>>& a, const std::vector<std::complex<double>>& roots, bool inverse) {
        const size_t n = a.size();
        for (size_t i = 1, j = 0; i < n; ++i) {
            size_t bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap(a[i], a[j]);
        }
        for (size_t len = 2; len <= n; len <<= 1) {
            for (size_t i = 0; i < n; i += len)
                for (size_t k = 0; k < len / 2; ++k) {
                    auto w = roots[k * (n / len)];
                    if (inverse) w = std::conj(w);
                    const auto q = a[i + k + len / 2];
                    const std::complex<double> v(q.real() * w.real() - q.imag() * w.imag(), q.real() * w.imag() + q.imag() * w.real());
                    const auto u = a[i + k];
                    a[i + k] = u + v;
                    a[i + k + len / 2] = u - v;
                }
        }
        if (inverse) for (auto& v : a) v /= double(n);
    }
};
// Built when the library loads, so the audio thread only reads it.
inline const Step step;
inline const float& delay = step.delay;

// Step height after u samples (0 before the edge, 1 after `length`).
inline float at(float u) {
    if (!(u > 0)) return 0;
    if (u >= float(length)) return 1;
    const float x = u * float(oversample);
    const int i = int(x);
    const float a = step.table[size_t(i)], b = step.table[size_t(i + 1)];
    return a + (x - float(i)) * (b - a);
}

// Band-limited triangle at `phase` (in cycles), `dt` cycles per sample: the exact
// average of the ideal triangle over one sample, then a 15-tap half-band filter
// at twice the sample rate (a Hann-windowed sinc, not normalised, so its gain is
// 1.000237; the fitted taps gave 1.000238). It has no delay and keeps no state. The wave is
// -1 at phase 0 and +1 at `peak` (0..1). No fitted numbers.
inline float triangle(double phase, double dt, double peak = .5) {
    // h(k) = sinc(k/2)/2 * (1 + cos(pi*k/9))/2 at the odd k = 1, 3, 5 and 7; h(0) = 1/2.
    constexpr double h0 = .5, h1 = .30871166867695, h3 = -.07957747154595, h5 = .02630359545146, h7 = -.00531931190592;
    // Integral of the ideal wave over the current cycle (0 at both ends).
    const auto integral = [peak](double p) {
        p -= std::floor(p);
        if (p < peak) return p * (p / peak - 1);
        p -= peak;
        return p * (1 - p / (1 - peak));
    };
    const auto span = [&](double x) { return integral(phase + x * dt) - integral(phase - x * dt); };
    return float((h0 * span(.5) + (h1 - h3) * span(1) + (h3 - h5) * span(2)
                  + (h5 - h7) * span(3) + h7 * span(4)) / dt);
}
}
