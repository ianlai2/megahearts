#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>
// Band-limited step for Orbit's saw and pulse oscillators, generated in code:
// a Kaiser-windowed sinc low-pass, converted to minimum phase, faded out over 64
// samples and integrated. The four design parameters below were chosen by
// fitting this design to audio measurements of the reference synth; no recorded
// data is stored here. See Orbit-QA.md. Positions are in output samples, so the
// step is the same at every sample rate.
namespace orbitstep {
constexpr int oversample = 32, length = 64;

struct Step {
    static constexpr int size = length * oversample;
    std::array<float, size + 3> table {};   // one guard point before 0, one after the end
    float delay = 0;                        // mean delay less the one-sample lead; keeps the saw centred

    Step() {
        constexpr double halfWidth = 34.1875;   // sinc window, samples each side
        constexpr double cutoff    = 1.00358;   // 1 = Nyquist
        constexpr double window    = 6.33623;   // Kaiser beta of the sinc window
        constexpr double fade      = 1.64048;   // Kaiser beta of the final fade
        constexpr int n = 1 << 14;
        constexpr double pi = 3.14159265358979323846;

        std::vector<std::complex<double>> x(n);
        const int half = int(std::ceil(halfWidth * oversample));
        for (int i = -half; i <= half; ++i) {
            const double t = double(i) / oversample, r = t / halfWidth, a = pi * cutoff * t;
            if (std::abs(r) <= 1)
                x[size_t((i + n) % n)] = (i ? std::sin(a) / a : 1.) * bessel(window * std::sqrt(1 - r * r));
        }
        // Minimum phase through the folded cepstrum.
        transform(x, false);
        const double dc = std::abs(x[0]);
        for (auto& v : x) v = std::log(std::max(std::abs(v) / dc, 1e-8));
        transform(x, true);
        for (int i = 1; i < n / 2; ++i) x[size_t(i)] *= 2;
        for (int i = n / 2 + 1; i < n; ++i) x[size_t(i)] = 0;
        transform(x, false);
        for (auto& v : x) v = std::exp(v);
        transform(x, true);

        std::array<double, size + 1> sum {};
        double last = x[0].real();
        for (int i = 1; i <= size; ++i) {
            const double r = double(i) / size;
            const double v = x[size_t(i)].real() * bessel(fade * std::sqrt(1 - r * r)) / bessel(fade);
            sum[size_t(i)] = sum[size_t(i - 1)] + (last + v) / 2;
            last = v;
        }
        double area = 0;
        for (int i = 0; i <= size; ++i) {
            const double v = sum[size_t(i)] / sum[size];
            table[size_t(i + 1)] = float(v);
            area += (1 - v) * (i == 0 || i == size ? .5 : 1.);
        }
        table[size + 2] = 1;
        delay = float(area / oversample - 1);
    }

private:
    static double bessel(double x) {   // modified Bessel function I0
        double sum = 1, term = 1;
        for (int k = 1; k < 40; ++k) { term *= (x / (2 * k)) * (x / (2 * k)); sum += term; }
        return sum;
    }
    static void transform(std::vector<std::complex<double>>& a, bool inverse) {
        const size_t n = a.size();
        for (size_t i = 1, j = 0; i < n; ++i) {
            size_t bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap(a[i], a[j]);
        }
        for (size_t len = 2; len <= n; len <<= 1) {
            const double angle = (inverse ? 2 : -2) * 3.14159265358979323846 / double(len);
            for (size_t k = 0; k < len / 2; ++k) {
                const auto w = std::polar(1., angle * double(k));
                for (size_t i = k; i < n; i += len) {
                    const auto u = a[i], v = a[i + len / 2] * w;
                    a[i] = u + v;
                    a[i + len / 2] = u - v;
                }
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
    const auto& s = step.table;
    const float t = x - float(i), a = s[size_t(i)], b = s[size_t(i+1)], c = s[size_t(i+2)], d = s[size_t(i+3)];
    return b + t*((c - a/3 - b/2 - d/6) + t*((a + c)/2 - b + t*((d - a)/6 + (b - c)/2)));
}
}
