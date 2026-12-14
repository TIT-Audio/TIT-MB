// Pruebas de la fase dinamica (phaseMode 3): identidad, ganancias iguales, ganancias distintas por banda, estabilidad
#include "../Source/TitMbCore.h"
#include <cstdio>
#include <vector>
using namespace titmb;
static int fails = 0;
static void chk (const char* n, double v, double e, double tol) { const bool ok = std::fabs (v - e) <= tol; printf ("%-66s %9.3f  esperado %9.3f +-%.2f  %s\n", n, v, e, tol, ok ? "OK" : "FALLA"); if (! ok) ++fails; }
static double rmsDb (const std::vector<float>& x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i]; return 10 * std::log10 (s / (double) (b - a) + 1e-20); }
static const double fs = 48000;
static Params mk (int nb, const double* xo, const double* gdb, int mode, int slopeDb = 48)
{
    Params p; p.nBands = nb; p.phaseMode = mode; for (int i = 0; i < nb - 1; ++i) { p.xover[i] = xo[i]; p.xslope[i] = slopeDb; }
    for (int k = 0; k < nb; ++k) { p.band[k].active = true; p.band[k].bypass = false; p.band[k].dyn.thr = 20; p.band[k].dyn.gainDb = gdb[k]; p.band[k].lookaheadMs = 0; }
    return p;
}
static double resp (const Params& p, double f)   // ganancia (dB) de un tono
{ Engine e; e.prepare (fs); const int N = 48000; std::vector<float> L (N), R (N); for (int i = 0; i < N; ++i) L[i] = R[i] = (float) (0.1 * std::sin (2 * kPi * f * i / fs));
  e.process (L.data(), R.data(), nullptr, nullptr, N, p); return rmsDb (L, 24000, N) - rmsDb (std::vector<float> (N, 0.1f * 0.70710678f), 0, N); }
int main()
{
    const double xo[3] = { 300, 3000, 9000 };
    // 1) identidad: ganancias 1 -> salida identica bit a bit (sin retardo, sin restos de crossover)
    { double g[4] = { 0, 0, 0, 0 }; Params p = mk (4, xo, g, 3); Engine e; e.prepare (fs); const int N = 20000; std::vector<float> L (N), R (N), L0;
      for (int i = 0; i < N; ++i) { L[i] = (float) (0.4 * std::sin (2 * kPi * 70 * i / fs) + 0.3 * std::sin (2 * kPi * 1500 * i / fs) + 0.1 * std::sin (2 * kPi * 11000 * i / fs)); R[i] = L[i] * 0.5f; } L0 = L;
      e.process (L.data(), R.data(), nullptr, nullptr, N, p); double m = 0; for (int i = 0; i < N; ++i) m = std::max (m, (double) std::fabs (L[i] - L0[i]));
      chk ("identidad con ganancia 1 (error max)", m, 0.0, 1e-6); }
    // 2) ganancias iguales (-6 dB en todas las bandas): respuesta plana -6 dB, sin pico en los cruces
    { double g[4] = { -6, -6, -6, -6 }; Params p = mk (4, xo, g, 3); double worst = 0; for (double f : { 60., 150., 250., 300., 350., 900., 2000., 3000., 3300., 6000., 9000., 12000., 16000. }) worst = std::max (worst, std::fabs (resp (p, f) + 6.0));
      chk ("-6 dB en todas las bandas: error max de planitud (dB)", worst, 0.0, 0.05);
      for (int sl : { 24, 72, 96 }) { Params q = mk (4, xo, g, 3, sl); double w = 0; for (double f : { 100., 300., 3000., 9000. }) w = std::max (w, std::fabs (resp (q, f) + 6.0)); char n[80]; snprintf (n, 80, "igual con pendiente %d dB/oct: error max (dB)", sl); chk (n, w, 0.0, 0.05); } }
    // 3) ganancias distintas: -6 / 0 / +4 / -3
    { double g[4] = { -6, 0, 4, -3 }; Params p = mk (4, xo, g, 3);
      chk ("banda 1 (50 Hz) -6 dB", resp (p, 50), -6.0, 0.15); chk ("banda 2 (1 kHz) 0 dB", resp (p, 1000), 0.0, 0.15);
      chk ("banda 3 (5 kHz) +4 dB", resp (p, 5000), 4.0, 0.15); chk ("banda 4 (14 kHz) -3 dB", resp (p, 14000), -3.0, 0.15);
      Params q = mk (4, xo, g, 0); printf ("  cruce 300 Hz: dinamica %.2f dB | fase minima %.2f dB (referencia)\n", resp (p, 300), resp (q, 300));
      printf ("  cruce 3 kHz: dinamica %.2f dB | fase minima %.2f dB\n", resp (p, 3000), resp (q, 3000));
      printf ("  cruce 9 kHz: dinamica %.2f dB | fase minima %.2f dB\n", resp (p, 9000), resp (q, 9000)); }
    // 4) compresion real con ataque/release: estable, sin NaN, nivel plausible
    { Engine e; e.prepare (fs); double g[3] = { 0, 0, 0 }; const double x2[2] = { 300, 3000 }; Params p = mk (3, x2, g, 3);
      p.band[1].dyn.type = CompDown; p.band[1].dyn.thr = -30; p.band[1].dyn.ratio = 4; p.band[1].dyn.knee = 0; p.band[1].dyn.attackMs = 1; p.band[1].dyn.releaseMs = 50; p.band[1].dyn.rangeDb = 30;
      const int N = 96000; std::vector<float> L (N), R (N); unsigned s = 1; for (int i = 0; i < N; ++i) { s = s * 1664525u + 1013904223u; const double nz = ((s >> 8) & 0xFFFF) / 32768.0 - 1.0; L[i] = R[i] = (float) (0.3 * std::sin (2 * kPi * 1000 * i / fs) * (i % 24000 < 12000 ? 1.0 : 0.1) + 0.05 * nz); }
      const std::vector<float> L0 = L; e.process (L.data(), R.data(), nullptr, nullptr, N, p); bool ok = true; double mx = 0; for (float v : L) { if (! std::isfinite (v)) ok = false; mx = std::max (mx, (double) std::fabs (v)); }
      chk ("compresion con envolvente: sin NaN/Inf", ok ? 1.0 : 0.0, 1.0, 0.0); chk ("compresion: pico de salida < pico de entrada (1 = si)", mx < 0.36 ? 1.0 : 0.0, 1.0, 0.0);
      chk ("compresion: el tramo fuerte baja", rmsDb (L, 6000, 12000) - rmsDb (L0, 6000, 12000), -10.0, 6.0); }
    // 5) mute/solo y M/S no rompen nada
    { double g[3] = { 0, 0, 0 }; const double x2[2] = { 300, 3000 }; Params p = mk (3, x2, g, 3); p.band[1].mute = true; chk ("banda 2 muteada: a 1 kHz cae > 60 dB", resp (p, 1000) < -60.0 ? 1.0 : 0.0, 1.0, 0.0);
      Params q = mk (3, x2, g, 3); q.band[0].solo = true; chk ("solo banda 1: 50 Hz pasa", resp (q, 50), 0.0, 0.3); chk ("solo banda 1: 5 kHz cae > 60 dB", resp (q, 5000) < -60.0 ? 1.0 : 0.0, 1.0, 0.0);
      Params m = mk (3, x2, g, 3); for (int k = 0; k < 3; ++k) { m.band[k].chMode = 3; m.band[k].dyn.gainDb = -6; } chk ("modo Mid con -6 dB (L=R): sale -6 dB", resp (m, 1000), -6.0, 0.15); }
    printf (fails ? "\nHAY FALLOS: %d\n" : "\nTodo OK\n", fails); return fails ? 1 : 0;
}
