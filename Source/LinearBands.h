// TIT MB - diseno de las bandas de fase lineal (respuesta al impulso FIR, simetrica).
// La magnitud de cada banda es la de los crossovers Linkwitz-Riley: |LP| = 1/(1+x^(2k)), |HP| = 1-|LP|, de modo que la suma de todas vale 1 exacto.
#pragma once
#include <vector>
#include <complex>
#include <cmath>
#include <algorithm>

namespace titmb {

inline void fftInPlace (std::vector<std::complex<double>>& a, bool inverse)
{
    const int n = (int) a.size();
    for (int i = 1, j = 0; i < n; ++i) { int bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (a[(size_t) i], a[(size_t) j]); }
    for (int len = 2; len <= n; len <<= 1)
    {
        const double ang = 2.0 * 3.14159265358979323846 / len * (inverse ? 1.0 : -1.0); const std::complex<double> wl (std::cos (ang), std::sin (ang));
        for (int i = 0; i < n; i += len) { std::complex<double> w (1.0); for (int j = 0; j < len / 2; ++j) { auto u = a[(size_t) (i + j)], v = a[(size_t) (i + j + len / 2)] * w; a[(size_t) (i + j)] = u + v; a[(size_t) (i + j + len / 2)] = u - v; w *= wl; } }
    }
    if (inverse) for (auto& x : a) x /= (double) n;
}

// nSeg segmentos separados por nSeg-1 crossovers (xo, Hz, crecientes). Devuelve nSeg respuestas de N muestras (retardo N/2).
inline std::vector<std::vector<float>> designLinearBands (double fs, int nSeg, const double* xo, const double* slopeDbOct, int N)
{
    auto kOf = [&] (int j) { return std::max (2.0, std::min (8.0, slopeDbOct[j] / 12.0)); };   // orden Butterworth continuo (24 dB/oct = 2 ... 96 = 8)
    std::vector<std::vector<float>> irs ((size_t) nSeg, std::vector<float> ((size_t) N, 0.f));
    std::vector<std::complex<double>> X ((size_t) N);
    auto lp = [&] (double f, double fc, int j) { return 1.0 / (1.0 + std::pow (f / std::max (fc, 1.0), 2.0 * kOf (j))); };
    for (int s = 0; s < nSeg; ++s)
    {
        for (int b = 0; b <= N / 2; ++b)
        {
            const double f = b * fs / N; double m = 1.0;
            for (int j = 0; j < s; ++j) m *= 1.0 - lp (f, xo[j], j);
            if (s < nSeg - 1) m *= lp (f, xo[s], s);
            X[(size_t) b] = m; if (b > 0 && b < N / 2) X[(size_t) (N - b)] = m;
        }
        fftInPlace (X, true);
        for (int n = 0; n < N; ++n)
        {
            const double w = 0.42 - 0.5 * std::cos (2.0 * 3.14159265358979323846 * n / N) + 0.08 * std::cos (4.0 * 3.14159265358979323846 * n / N);
            irs[(size_t) s][(size_t) n] = (float) (X[(size_t) ((n - N / 2 + N) % N)].real() * w);
        }
    }
    return irs;
}

} // namespace titmb
