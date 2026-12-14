// TIT MB - nucleo de DSP (sin JUCE): crossovers Linkwitz-Riley variables y dinamica por banda.
// Solo comportamiento propio; las curvas se afinan midiendo plugins de referencia desde fuera.
#pragma once
#include <vector>
#include <cmath>
#include <algorithm>
#include <cstring>

namespace titmb {

constexpr int kMaxUserBands = 6;   // bandas que ve el usuario
constexpr int kMaxBands = 13;       // segmentos del motor: 6 bandas + huecos entre ellas (los huecos pasan sin procesar)
constexpr double kPi = 3.14159265358979323846;

struct Biquad {
    double b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;
    inline double process (double x) { double y=b0*x+z1; z1=b1*x-a1*y+z2; z2=b2*x-a2*y; return y; }
    void reset() { z1=z2=0; }
    static Biquad lowpass (double fs, double f, double q) { Biquad s; double w=2*kPi*f/fs, c=std::cos(w), a=std::sin(w)/(2*q), n=1+a;
        s.b0=(1-c)/2/n; s.b1=(1-c)/n; s.b2=s.b0; s.a1=-2*c/n; s.a2=(1-a)/n; return s; }
    static Biquad highpass (double fs, double f, double q) { Biquad s; double w=2*kPi*f/fs, c=std::cos(w), a=std::sin(w)/(2*q), n=1+a;
        s.b0=(1+c)/2/n; s.b1=-(1+c)/n; s.b2=s.b0; s.a1=-2*c/n; s.a2=(1-a)/n; return s; }
    static Biquad bandpass (double fs, double f, double q) { Biquad s; double w=2*kPi*f/fs, c=std::cos(w), a=std::sin(w)/(2*q), n=1+a;
        s.b0=a/n; s.b1=0; s.b2=-a/n; s.a1=-2*c/n; s.a2=(1-a)/n; return s; }
};

// Pendiente de los crossovers: LR4 (24), LR8 (48), LR12 (72), LR16 (96 dB/oct)
inline int slopeIndexToK (int slopeIdx) { return 2 + 2 * std::max (0, std::min (3, slopeIdx)); }
// pendiente en dB/oct (24..96, con decimales) -> nivel de los filtros IIR (24/48/72/96); la fase lineal si usa el valor continuo
inline int slopeToIdx (double dbOct) { return std::max (0, std::min (3, (int) std::lround ((dbOct - 24.0) / 24.0))); }   // orden Butterworth k: 2,4,6,8 (el LR resultante es de orden 2k... ver abajo)

// Cascada Butterworth de orden k (k par) : k/2 biquads
inline std::vector<double> butterQs (int k) { std::vector<double> q; for (int i = 0; i < k / 2; ++i) q.push_back (1.0 / (2.0 * std::cos ((2.0 * i + 1.0) * kPi / (2.0 * k)))); return q; }

// al redisenar un filtro se conservan los estados (sin saltos al mover un crossover); si cambia el numero de secciones, las nuevas empiezan en cero
inline void keepState (std::vector<Biquad>& dst, const std::vector<Biquad>& src)
{
    if (dst.size() != src.size()) { dst = src; return; }
    for (size_t i = 0; i < dst.size(); ++i) { const double z1 = dst[i].z1, z2 = dst[i].z2; dst[i] = src[i]; dst[i].z1 = z1; dst[i].z2 = z2; }
}

// Un filtro de cruce Linkwitz-Riley = dos cascadas Butterworth iguales (LP y HP) ; allpass = LP + HP
struct ApSet {      // allpass LR = LP + HP (su propio estado)
    std::vector<Biquad> lp, hp;
    void design (double fs, double f, int slopeIdx) { const auto qs = butterQs (slopeIndexToK (slopeIdx)); std::vector<Biquad> nl, nh;
        for (int rep = 0; rep < 2; ++rep) for (double q : qs) { nl.push_back (Biquad::lowpass (fs, f, q)); nh.push_back (Biquad::highpass (fs, f, q)); }
        keepState (lp, nl); keepState (hp, nh); }
    inline double process (double x) { double a = x, b = x; for (auto& s : lp) a = s.process (a); for (auto& s : hp) b = s.process (b); return a + b; }
    void reset() { for (auto& s : lp) s.reset(); for (auto& s : hp) s.reset(); }
};
struct CrossoverStage {
    std::vector<Biquad> lp, hp;
    void design (double fs, double f, int slopeIdx) {
        const auto qs = butterQs (slopeIndexToK (slopeIdx)); std::vector<Biquad> nl, nh;
        for (int rep = 0; rep < 2; ++rep) for (double q : qs) { nl.push_back (Biquad::lowpass (fs, f, q)); nh.push_back (Biquad::highpass (fs, f, q)); }
        keepState (lp, nl); keepState (hp, nh);
    }
    void reset() { for (auto& b : lp) b.reset(); for (auto& b : hp) b.reset(); }
    inline void split (double x, double& lo, double& hi) { double a = x, b = x; for (auto& s : lp) a = s.process (a); for (auto& s : hp) b = s.process (b); lo = a; hi = b; }
};

// Divisor de hasta 13 segmentos, un canal
struct Splitter {
    int nBands = 1; std::vector<CrossoverStage> st = std::vector<CrossoverStage> (kMaxBands - 1); ApSet ap[kMaxBands][kMaxBands];
    double fs = 48000; double freq[kMaxBands - 1] = { 100, 500, 2000, 6000, 12000 }; int slope[kMaxBands - 1] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };   // nivel IIR de cada crossover (0..3)
    void prepare (double sr) { fs = sr; redesign(); }
    void setup (int bands, const double* f, const double* slopesDbOct) {
        bool ch = (bands != nBands); for (int i = 0; i < bands - 1; ++i) if (std::abs (f[i] - freq[i]) > 1e-9 || slopeToIdx (slopesDbOct[i]) != slope[i]) ch = true;
        nBands = bands; for (int i = 0; i < bands - 1; ++i) { freq[i] = f[i]; slope[i] = slopeToIdx (slopesDbOct[i]); } if (ch) redesign();
    }
    void redesign() { for (int i = 0; i < nBands - 1; ++i) { const double f = std::min (freq[i], 0.45 * fs); st[(size_t) i].design (fs, f, slope[i]); for (int sIdx = 0; sIdx < i; ++sIdx) ap[sIdx][i].design (fs, f, slope[i]); } }
    void reset() { for (auto& s : st) s.reset(); for (auto& r : ap) for (auto& a : r) a.reset(); }
    // out[0..nBands-1]
    inline void process (double x, double* out) {
        double rest = x;
        for (int s = 0; s < nBands - 1; ++s) { double lo, hi; st[(size_t) s].split (rest, lo, hi); for (int t = s + 1; t < nBands - 1; ++t) lo = ap[s][t].process (lo); out[s] = lo; rest = hi; }
        out[nBands - 1] = rest;
    }
};

// ---------------- Fase dinamica: filtro unico sobre la senal completa ----------------
// En vez de partir la senal en bandas y volver a sumarla, la ganancia de cada banda se aplica a la senal entera con una cadena de escalones
// (high-shelf Butterworth, uno por crossover, con la pendiente del crossover y el salto = ganancia banda siguiente / ganancia banda actual).
// Con todas las ganancias a 1 cada escalon es exactamente la identidad (fase plana, sin retardo y sin restos de crossover); la fase solo se mueve donde cambia la ganancia.
constexpr double kMinBandGain = 1.0e-4;   // -80 dB: suelo para mute/solo (evita un salto infinito entre escalones)
inline void designShelfStep (Biquad* s, int m, double fs, double f, double G)   // m secciones (orden 2m), salto G (lineal) hacia arriba de f
{
    const int N = 2 * m; const double oc = std::tan (kPi * std::min (f, 0.45 * fs) / fs), oz = (G == 1.0 ? oc : oc * std::pow (G, -1.0 / N)), gs = (G == 1.0 ? 1.0 : std::pow (G, 1.0 / m));
    for (int i = 0; i < m; ++i)
    {
        const double c = 2.0 * std::cos ((2.0 * i + 1.0) * kPi / (2.0 * N));
        const double az = c * oz, bz = oz * oz, ac = c * oc, bc = oc * oc;
        const double n0 = 1 + az + bz, n1 = 2 * (bz - 1), n2 = 1 - az + bz, d0 = 1 + ac + bc, d1 = 2 * (bc - 1), d2 = 1 - ac + bc;
        s[i].b0 = gs * n0 / d0; s[i].b1 = gs * n1 / d0; s[i].b2 = gs * n2 / d0; s[i].a1 = d1 / d0; s[i].a2 = d2 / d0;
    }
}
struct ShelfChain {
    static constexpr int kSec = 8;
    Biquad sec[kMaxBands - 1][kSec]; int nsec[kMaxBands - 1] = {}; int nSteps = 0; double g1 = 1.0;
    void reset() { for (auto& r : sec) for (auto& b : r) b.reset(); }
    // g[k] = ganancia lineal de la banda k; xover/xslope como en Params. Los estados se conservan al cambiar los coeficientes
    void design (double fs, int nb, const double* xover, const double* xslope, const double* g)
    {
        nSteps = std::max (0, nb - 1); g1 = std::max (kMinBandGain, g[0]);
        for (int i = 0; i < nSteps; ++i)
        {
            const int m = slopeIndexToK (slopeToIdx (xslope[i])); nsec[i] = std::min (m, kSec);
            const double r = std::max (kMinBandGain, g[i + 1]) / std::max (kMinBandGain, g[i]);
            designShelfStep (sec[i], nsec[i], fs, xover[i], std::fabs (r - 1.0) < 1.0e-9 ? 1.0 : r);
        }
    }
    inline double process (double x) { double y = x * g1; for (int i = 0; i < nSteps; ++i) for (int j = 0; j < nsec[i]; ++j) y = sec[i][j].process (y); return y; }
};

// ---------------- Dinamica por banda ----------------
enum DynType { CompDown = 0, CompUp = 1, ExpDown = 2, ExpUp = 3 };

struct DynParams {
    int type = CompDown; double thr = -18, ratio = 4, knee = 24, attackMs = 20, releaseMs = 5, rangeDb = 6, gainDb = 0; bool autoRel = false;   // ataque y release en ms (ataque 0,1-500 ms, release 1-2500 ms); autoRel = release que se adapta a la musica
};

// Ganancia estatica en dB (negativa = reduce, positiva = sube) para un nivel de entrada L (dB)
inline double staticGain (const DynParams& p, double L)
{
    const double T = p.thr, K = std::max (0.0, p.knee), R = std::max (1.0, p.ratio), rng = std::max (0.0, p.rangeDb);
    double g = 0;
    auto soft = [&] (double x /* distancia con signo respecto al umbral: >0 = zona de efecto */, double slope) {
        // devuelve efecto (>=0) con rodilla suave centrada en el umbral
        if (K <= 0) return x > 0 ? x * slope : 0.0;
        if (2 * x < -K) return 0.0;
        if (2 * x > K) return x * slope;
        double t = x + K / 2; return slope * t * t / (2 * K);
    };
    // Medido en el multibanda de referencia (ratio 4:1): por encima del umbral la pendiente de ganancia es 1-1/R (comp. abajo y exp. arriba);
    // por debajo es 5/6*(R-1) (comp. arriba y exp. abajo). Rodilla cuadratica centrada, ancho = knee.
    const double sAbove = 1.0 - 1.0 / R, sBelow = (5.0 / 6.0) * (R - 1.0);
    switch (p.type) {
        case CompDown: g = -soft (L - T, sAbove); break;
        case ExpUp:    g = +soft (L - T, sAbove); break;
        case CompUp:   g = +soft (T - L, sBelow); break;
        case ExpDown:  g = -soft (T - L, sBelow); break;
    }
    // El rango no es un tope seco: en el multibanda de referencia (medido con musica real) la reduccion crece de forma suave hacia el rango
    // (rango * (1 - exp(-(|g|/10)^1.25))), asi con rangos pequenos casi no actua y con rangos grandes llega entero
    if (rng <= 0) return 0.0;
    const double a = std::fabs (g), sat = 1.0 - std::exp (-std::pow (a / 10.0, 1.25));
    return (g < 0 ? -1.0 : 1.0) * std::min (a, rng * sat);
}

// Ataque y release: un polo cada uno, con el tiempo en ms elegido en el mando.
inline double attackTauMs (double ms) { return std::max (0.1, std::min (500.0, ms)); }     // el mando ya esta en ms: 0,1 ms (casi instantaneo) ... 500 ms
inline double releaseTau1Ms (double ms) { return std::max (1.0, std::min (2500.0, ms)); }   // 1 ms ... 2500 ms
inline double releaseTau2Ms (double ms) { (void) ms; return 0.0; }                          // una sola etapa

struct EnvFollower {   // suaviza el efecto (ganancia en dB) hacia el objetivo
    double g1 = 0, g2 = 0, sus = 0;
    inline double process (double target, double aCoef, double rCoef1, double rCoef2) {
        const double c = (std::fabs (target) > std::fabs (g1)) ? aCoef : rCoef1; g1 = target + c * (g1 - target);
        if (std::fabs (g1) >= std::fabs (g2)) g2 = g1; else g2 = g1 + rCoef2 * (g2 - g1);
        return g2; }
    // release automatico: rapido tras golpes cortos y lento si la accion se mantiene (sus = cuanto lleva actuando, 0..1)
    inline double processAuto (double target, double aCoef, double f1, double s1, double f2, double s2, double kSus) {
        sus += ((std::fabs (g2) > 0.5 ? 1.0 : 0.0) - sus) * kSus;
        return process (target, aCoef, f1 + (s1 - f1) * sus, f2 + (s2 - f2) * sus); }
    void reset() { g1 = g2 = sus = 0; }
};

inline double msToCoef (double ms, double fs) { return ms <= 0.0001 ? 0.0 : std::exp (-1.0 / (0.001 * ms * fs)); }
inline double lin2db (double x) { return 20.0 * std::log10 (std::max (x, 1e-12)); }
inline double db2lin (double d) { return std::pow (10.0, d / 20.0); }


// ---------------- Motor completo ----------------
struct BandParams {
    bool active = true, mute = false, solo = false, bypass = false;
    DynParams dyn;
    int chMode = 0;            // 0 estereo, 1 izquierdo, 2 derecho, 3 mid, 4 side
    double stereoLink = 100;   // 0..100 %
    int scSource = 0;          // 0 interno, 1 externo
    double scHp = 0, scLp = 0; // filtro paso banda del detector dentro de la banda (0 = sin filtro)
    bool freeSc = false; double freeFreq = 1000, freeQ = 1.0;   // sidechain libre: el detector escucha otra frecuencia
    double lookaheadMs = 1;    // 0..20
};

struct Params {
    int nBands = 1; double xover[kMaxBands - 1] = { 100, 500, 2000, 6000, 12000 }; double xslope[kMaxBands - 1] = { 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24 }; double slope = 24;   // xslope = pendiente de cada crossover en dB/oct (24..96, con decimales)
    BandParams band[kMaxBands];
    double dryWet = 100; bool autogain = false; double outGainDb = 0;
    int phaseMode = 0;       // 0 fase minima (IIR), 1 fase lineal (las bandas llegan ya filtradas por FIR), 2 = igual que 0 (compatibilidad), 3 = fase dinamica (filtro unico sobre la senal completa, sin latencia extra)
    int audSeg = -1;         // audicion: segmento cuya senal de deteccion (con sus filtros de sidechain) se escucha en lugar de la salida
    int linDelay = 0;        // retardo (muestras) de las bandas lineales
};

struct DelayLine {
    std::vector<double> b; int pos = 0, size = 1;
    void resize (int n) { size = std::max (1, n); b.assign ((size_t) size, 0.0); pos = 0; }
    inline void push (double x) { b[(size_t) pos] = x; pos = (pos + 1) % size; }
    inline double tap (int d) const { int i = pos - 1 - d; while (i < 0) i += size; return b[(size_t) i]; }   // d=0 -> ultima muestra
};

struct BandState {
    EnvFollower env[2]; double pw[2] = { 0, 0 };
    Biquad hp[2], lp[2], fr[2]; double lastHp = -1, lastLp = -1, lastFf = -1, lastFq = -1;
    DelayLine dl[2];
};

// frecuencia central de la banda i (para el suelo anti-distorsion del release en graves)
inline double bandFc (const Params& p, int i) { const double fl = i == 0 ? 20.0 : std::max (20.0, p.xover[i - 1]), fh = i == p.nBands - 1 ? 20000.0 : std::max (fl, p.xover[i]); return std::max (20.0, std::sqrt (fl * fh)); }

class Engine {
public:
    static constexpr double kMaxLookMs = 20.0; static constexpr int kMaxLinDelay = 16384;
    void prepare (double sr) {
        fs = sr; maxDelay = (int) std::ceil (kMaxLookMs * 0.001 * fs) + 2;
        for (int c = 0; c < 2; ++c) { sp[c].prepare (fs); spExt[c].prepare (fs); }
        for (auto& b : bs) { b = BandState(); for (int c = 0; c < 2; ++c) b.dl[c].resize (maxDelay + 1); }
        for (int c = 0; c < 2; ++c) dryDl[c].resize (maxDelay + 1 + kMaxLinDelay);
        agIn = agOut = 1e-9; agGain = 1.0; reset();
    }
    void reset() { dynCnt = 0; chA[0].reset(); chA[1].reset(); chM.reset(); chS.reset(); for (int c = 0; c < 2; ++c) { sp[c].reset(); spExt[c].reset(); } for (auto& b : bs) { for (int c = 0; c < 2; ++c) { b.env[c].reset(); b.pw[c] = 0; b.hp[c].reset(); b.lp[c].reset(); b.fr[c].reset(); } } }
    int latencySamples (const Params& p) const { double m = 0; for (int i = 0; i < p.nBands; ++i) m = std::max (m, p.band[i].lookaheadMs); return (int) std::lround (std::min (m, kMaxLookMs) * 0.001 * fs) + (p.phaseMode == 1 ? p.linDelay : 0); }

    // procesa in-place; eL/eR (sidechain externo) pueden ser nullptr
    // linBands (solo fase lineal): para cada segmento k, linBands[2*k] y linBands[2*k+1] = banda ya filtrada (L y R), n muestras
    void process (float* L, float* R, const float* eL, const float* eR, int n, const Params& p, const float* const* linBands = nullptr)
    {
        const int nb = std::max (1, std::min (kMaxBands, p.nBands)); const int Ltot = latencySamples (p); const int Lmax = Ltot - (p.phaseMode == 1 ? p.linDelay : 0);
        for (int c = 0; c < 2; ++c) { sp[c].setup (nb, p.xover, p.xslope); spExt[c].setup (nb, p.xover, p.xslope); }
        bool anySolo = false, needExt = false;
        for (int i = 0; i < nb; ++i) { anySolo |= p.band[i].solo; needExt |= (p.band[i].scSource == 1 && eL != nullptr); }
        double cA[kMaxBands], cR[kMaxBands], cR2[kMaxBands], aF1[kMaxBands], aS1[kMaxBands], aF2[kMaxBands], aS2[kMaxBands]; const double kSusA = 1.0 - std::exp (-1.0 / (0.4 * fs));
        for (int i = 0; i < nb; ++i) {
            cA[i] = msToCoef (attackTauMs (p.band[i].dyn.attackMs), fs); cR[i] = msToCoef (std::max (releaseTau1Ms (p.band[i].dyn.releaseMs), 800.0 / bandFc (p, i)), fs); cR2[i] = msToCoef (releaseTau2Ms (p.band[i].dyn.releaseMs), fs);
            aF1[i] = msToCoef (80.0, fs); aS1[i] = msToCoef (900.0, fs); aF2[i] = msToCoef (15.0, fs); aS2[i] = msToCoef (180.0, fs);
            BandState& st = bs[(size_t) i]; const BandParams& bp = p.band[i];
            if (bp.scHp != st.lastHp) { st.lastHp = bp.scHp; for (int c = 0; c < 2; ++c) { st.hp[c] = bp.scHp > 0 ? Biquad::highpass (fs, std::min (bp.scHp, 0.45 * fs), 0.7071) : Biquad(); } }
            if (bp.scLp != st.lastLp) { st.lastLp = bp.scLp; for (int c = 0; c < 2; ++c) { st.lp[c] = bp.scLp > 0 ? Biquad::lowpass (fs, std::min (bp.scLp, 0.45 * fs), 0.7071) : Biquad(); } }
            if (bp.freeFreq != st.lastFf || bp.freeQ != st.lastFq) { st.lastFf = bp.freeFreq; st.lastFq = bp.freeQ; for (int c = 0; c < 2; ++c) st.fr[c] = Biquad::bandpass (fs, std::min (bp.freeFreq, 0.45 * fs), std::max (0.1, bp.freeQ)); }
        }
        const double wet = std::max (0.0, std::min (100.0, p.dryWet)) * 0.01, outG = db2lin (p.outGainDb);
        double pwAk[kMaxBands];     // detector de potencia: ventana ~2 ms, mas larga en bandas graves (varios ciclos) para no modular la onda
        for (int i = 0; i < nb; ++i) { const double fl = i == 0 ? 20.0 : std::max (20.0, p.xover[i - 1]), fh = i == nb - 1 ? 20000.0 : std::max (fl, p.xover[i]); const double fc = std::sqrt (fl * fh); pwAk[i] = std::exp (-1.0 / (0.3 * std::max (0.002, std::min (0.05, 1.2 / fc)) * fs)); }
        const double dynAtk = 1.0 - std::exp (-1.0 / (0.005 * fs)), dynRel = 1.0 - std::exp (-1.0 / (0.15 * fs));
        const double agC = std::exp (-1.0 / (1.5 * fs));
        for (int i = 0; i < n; ++i)
        {
            double audL = 0, audR = 0;
            const double xl = L[i], xr = R[i], el = (needExt && eL) ? eL[i] : 0.0, er = (needExt && eR) ? eR[i] : (needExt && eL ? el : 0.0);
            double bl[kMaxBands], br[kMaxBands], ebl[kMaxBands] = {}, ebr[kMaxBands] = {};
            if (p.phaseMode == 1 && linBands != nullptr) { for (int k = 0; k < nb; ++k) { bl[k] = linBands[2 * k][i]; br[k] = linBands[2 * k + 1][i]; } }
            else { sp[0].process (xl, bl); sp[1].process (xr, br); }
            if (needExt) { spExt[0].process (el, ebl); spExt[1].process (er, ebr); }
            double sumL = 0, sumR = 0, sumAuL = 0, sumAuR = 0, actMax = 0;
            const bool dyn = p.phaseMode == 3; double gA[2][kMaxBands], gM[kMaxBands], gS[kMaxBands]; bool needMS = false;
            if (dyn) for (int k = 0; k < nb; ++k) { gA[0][k] = gA[1][k] = gM[k] = gS[k] = 1.0; }
            const bool dynBlend = false;   // la mezcla entrada/suma de fase minima causaba cancelaciones de fase: la fase dinamica usa siempre la suma de bandas (todo-paso, magnitud plana) sin latencia
            for (int k = 0; k < nb; ++k)
            {
                const BandParams& bp = p.band[k]; BandState& st = bs[(size_t) k];
                const double a[2] = { bl[k], br[k] };
                for (int c = 0; c < 2; ++c) st.dl[c].push (a[c]);
                const int la = std::min (Lmax, (int) std::lround (std::min (bp.lookaheadMs, kMaxLookMs) * 0.001 * fs));
                double au[2], det[2];
                for (int c = 0; c < 2; ++c) { au[c] = st.dl[c].tap (Lmax); det[c] = st.dl[c].tap (Lmax - la); }
                if (bp.scSource == 1 && needExt) { det[0] = ebl[k]; det[1] = ebr[k]; }
                double out[2] = { au[0], au[1] };
                if (bp.active && !bp.bypass)
                {
                    double dsig[2] = { det[0], det[1] }, asig[2] = { au[0], au[1] };
                    if (bp.chMode >= 3) { dsig[0] = 0.5 * (det[0] + det[1]); dsig[1] = 0.5 * (det[0] - det[1]); asig[0] = 0.5 * (au[0] + au[1]); asig[1] = 0.5 * (au[0] - au[1]); }
                    if (bp.freeSc) { const double mono = 0.5 * (xl + xr); dsig[0] = st.fr[0].process (mono); dsig[1] = st.fr[1].process (mono); }
                    else { for (int c = 0; c < 2; ++c) { double d = dsig[c]; if (bp.scHp > 0) d = st.hp[c].process (d); if (bp.scLp > 0) d = st.lp[c].process (d); dsig[c] = d; } }
                    if (k == p.audSeg) { audL = dsig[0]; audR = dsig[1]; }
                    double lv[2];
                    for (int c = 0; c < 2; ++c) { st.pw[c] = pwAk[k] * st.pw[c] + (1 - pwAk[k]) * dsig[c] * dsig[c]; lv[c] = 10.0 * std::log10 (2.0 * st.pw[c] + 1e-18); }   // nivel = pico equivalente de un seno (RMS + 3 dB), como el original medido
                    // el nivel del par es la potencia media de los dos canales (L/R) o del canal elegido (M/S, un solo canal)
                    double ef[2];
                    if (bp.chMode == 1) ef[0] = ef[1] = lv[0];
                    else if (bp.chMode == 2) ef[0] = ef[1] = lv[1];
                    else if (bp.chMode == 3) ef[0] = ef[1] = lv[0];
                    else if (bp.chMode == 4) ef[0] = ef[1] = lv[1];
                    else { // enlace estereo: mezcla lineal de amplitudes (medido en el original: L -10 / R -40, enlace 50 % -> R baja ~10,6 dB)
                           const double link = std::max (0.0, std::min (100.0, bp.stereoLink)) * 0.01;
                           const double a0 = std::sqrt (st.pw[0]), a1 = std::sqrt (st.pw[1]), mx = std::max (a0, a1);
                           const double e0 = link * mx + (1 - link) * a0, e1 = link * mx + (1 - link) * a1;
                           ef[0] = 10.0 * std::log10 (2.0 * e0 * e0 + 1e-18); ef[1] = 10.0 * std::log10 (2.0 * e1 * e1 + 1e-18); }
                    double gl[2];
                    for (int c = 0; c < 2; ++c) { const double target = staticGain (bp.dyn, ef[c]); gl[c] = db2lin ((bp.dyn.autoRel ? st.env[c].processAuto (target, cA[k], aF1[k], aS1[k], aF2[k], aS2[k], kSusA) : st.env[c].process (target, cA[k], cR[k], cR2[k])) + bp.dyn.gainDb); }
                    if (dyn)   // fase dinamica: solo se anota la ganancia de la banda; se aplica despues, a la senal entera
                    {
                        if (bp.chMode == 0) { gA[0][k] = gl[0]; gA[1][k] = gl[1]; }
                        else if (bp.chMode == 1) gA[0][k] = gl[0];
                        else if (bp.chMode == 2) gA[1][k] = gl[1];
                        else if (bp.chMode == 3) { gM[k] = gl[0]; needMS = true; }
                        else { gS[k] = gl[1]; needMS = true; }
                    }
                    else if (bp.chMode == 0) { out[0] = au[0] * gl[0]; out[1] = au[1] * gl[1]; }
                    else if (bp.chMode == 1) { out[0] = au[0] * gl[0]; }
                    else if (bp.chMode == 2) { out[1] = au[1] * gl[1]; }
                    else { double m = asig[0], sd = asig[1]; if (bp.chMode == 3) m *= gl[0]; else sd *= gl[1]; out[0] = m + sd; out[1] = m - sd; }
                }
                else if (bp.active) { const double g = db2lin (bp.dyn.gainDb); out[0] *= g; out[1] *= g; if (dyn) gA[0][k] = gA[1][k] = g; }
                const bool off = !bp.active || bp.mute || (anySolo && !bp.solo);
                if (off) { out[0] = out[1] = 0; if (dyn) { gA[0][k] = gA[1][k] = gM[k] = gS[k] = kMinBandGain; needMS = true; } }
                sumAuL += au[0]; sumAuR += au[1];   // bandas sin procesar: la entrada con la misma fase que la salida del divisor (para el Dry/Wet)
                if (dynBlend)
                {
                    if (off) actMax = 1.0;
                    else for (int c = 0; c < 2; ++c) if (std::fabs (au[c]) > 1e-6) actMax = std::max (actMax, std::min (1.0, std::fabs (lin2db (std::fabs (out[c] / au[c]))) / 0.25));
                }
                sumL += out[0]; sumR += out[1];
            }
            dryDl[0].push (xl); dryDl[1].push (xr);
            if (dynBlend)   // fase dinamica: con las bandas en reposo sale la entrada exacta (fase plana); al actuar pasa a fase minima con un paso suave
            {
                dynM += (actMax - dynM) * (actMax > dynM ? dynAtk : dynRel);
                sumL += (1.0 - dynM) * (dryDl[0].tap (Ltot) - sumAuL); sumR += (1.0 - dynM) * (dryDl[1].tap (Ltot) - sumAuR);
            }
            const double dl = dryDl[0].tap (Ltot), dr = dryDl[1].tap (Ltot);
            if (dyn)   // la senal (retrasada solo por el lookahead) pasa por un unico filtro con la ganancia de cada banda
            {
                if ((dynCnt++ & 7) == 0) { chA[0].design (fs, nb, p.xover, p.xslope, gA[0]); chA[1].design (fs, nb, p.xover, p.xslope, gA[1]); if (needMS) { chM.design (fs, nb, p.xover, p.xslope, gM); chS.design (fs, nb, p.xover, p.xslope, gS); } }
                double yl = chA[0].process (dl), yr = chA[1].process (dr);
                if (needMS) { const double m = chM.process (0.5 * (yl + yr)), sd = chS.process (0.5 * (yl - yr)); yl = m + sd; yr = m - sd; }
                sumL = yl; sumR = yr;
            }
            // Dry/Wet: la parte seca es la suma de las bandas sin procesar (misma fase que la humeda); mezclar con la entrada exacta cancelaba y coloreaba al mover el mando. En fase lineal ya coincide con la entrada retrasada
            const bool linPath = (p.phaseMode == 1 && linBands != nullptr) || dyn;
            const double dryL = linPath ? dl : sumAuL, dryR = linPath ? dr : sumAuR;
            double ol = sumL * wet + dryL * (1 - wet), orr = sumR * wet + dryR * (1 - wet);
            if (p.audSeg >= 0 && p.audSeg < nb) { ol = audL; orr = audR; }
            if (p.autogain) { agIn = agC * agIn + (1 - agC) * (dl * dl + dr * dr); agOut = agC * agOut + (1 - agC) * (ol * ol + orr * orr);
                const double want = std::sqrt (agIn / std::max (agOut, 1e-18)); agGain += 0.0005 * (std::min (want, 8.0) - agGain); ol *= agGain; orr *= agGain; }
            L[i] = (float) (ol * outG); R[i] = (float) (orr * outG);
        }
    }
    // reduccion/ganancia actual (dB) de la banda, canal izquierdo, para dibujar
    double lastGainDb (int k) const { return bs[(size_t) k].env[0].g2; }
private:
    double fs = 48000; int maxDelay = 1; Splitter sp[2], spExt[2]; BandState bs[kMaxBands]; DelayLine dryDl[2];
    double agIn = 1e-9, agOut = 1e-9, agGain = 1.0, dynM = 0.0;
    ShelfChain chA[2], chM, chS; int dynCnt = 0;
};

} // namespace titmb
