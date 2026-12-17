#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <map>

using namespace titmb;

// ------------------------------------------------------------------ ajustes (fichero de texto "clave = valor")
juce::File TitMbProcessor::settingsFile()
{ return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("TIT Audio").getChildFile ("TITMB.settings"); }

// los ajustes se guardan en memoria: el editor los consulta decenas de veces por fotograma y antes se abria el archivo en cada consulta
namespace
{
    juce::CriticalSection settingsLock;
    std::map<juce::String, juce::String> settingsMap;      // clave en minusculas -> valor
    juce::Time settingsStamp; juce::uint32 settingsChecked = 0; bool settingsLoaded = false;
    void rebuildSettingsMap (const juce::File& f)
    {
        settingsMap.clear();
        if (f.existsAsFile())
            for (auto& l : juce::StringArray::fromLines (f.loadFileAsString()))
                if (l.containsChar ('=')) settingsMap[l.upToFirstOccurrenceOf ("=", false, false).trim().toLowerCase()] = l.fromFirstOccurrenceOf ("=", false, false).trim();
        settingsStamp = f.existsAsFile() ? f.getLastModificationTime() : juce::Time();
    }
}
juce::String TitMbProcessor::settingStr (const juce::String& key, const juce::String& def)
{
    const juce::ScopedLock sl (settingsLock);
    const auto now = juce::Time::getMillisecondCounter();
    if (! settingsLoaded || now - settingsChecked > 500)      // se mira si el archivo cambio, como mucho dos veces por segundo
    {
        settingsChecked = now;
        auto f = settingsFile();
        const auto stamp = f.existsAsFile() ? f.getLastModificationTime() : juce::Time();
        if (! settingsLoaded || stamp != settingsStamp) { rebuildSettingsMap (f); settingsLoaded = true; }
    }
    auto it = settingsMap.find (key.toLowerCase());
    return it != settingsMap.end() ? it->second : def;
}
void TitMbProcessor::setSettingStr (const juce::String& key, const juce::String& v)
{
    const juce::ScopedLock sl (settingsLock);
    auto f = settingsFile(); f.getParentDirectory().createDirectory();
    juce::StringArray out; bool done = false;
    if (f.existsAsFile()) for (auto& l : juce::StringArray::fromLines (f.loadFileAsString()))
    { if (l.upToFirstOccurrenceOf ("=", false, false).trim().equalsIgnoreCase (key)) { out.add (key + " = " + v); done = true; } else if (l.isNotEmpty()) out.add (l); }
    if (! done) out.add (key + " = " + v);
    f.replaceWithText (out.joinIntoString ("\n") + "\n");
    rebuildSettingsMap (f); settingsLoaded = true; settingsChecked = juce::Time::getMillisecondCounter();
}

// ------------------------------------------------------------------ parametros
juce::AudioProcessorValueTreeState::ParameterLayout TitMbProcessor::createLayout()
{
    using P = juce::ParameterID; using NR = juce::NormalisableRange<float>;
    juce::AudioProcessorValueTreeState::ParameterLayout L;
    auto F = [&] (const juce::String& id, const juce::String& nm, float lo, float hi, float def, float skew = 1.f, float step = 0.f)
    { L.add (std::make_unique<juce::AudioParameterFloat> (P (id, 1), nm, NR (lo, hi, step, skew), def)); };
    auto B = [&] (const juce::String& id, const juce::String& nm, bool def) { L.add (std::make_unique<juce::AudioParameterBool> (P (id, 1), nm, def)); };
    auto C = [&] (const juce::String& id, const juce::String& nm, juce::StringArray ch, int def) { L.add (std::make_unique<juce::AudioParameterChoice> (P (id, 1), nm, ch, def)); };

    const float defLo[6] = { 20.f, 150.f, 600.f, 2000.f, 6000.f, 12000.f }, defHi[6] = { 150.f, 600.f, 2000.f, 6000.f, 12000.f, 20000.f };
    for (int s = 0; s < kMaxUserBands; ++s)
    {
        const juce::String n = "Band " + juce::String (s + 1) + " ";
        B (bandId (s, "on"), n + "On", false);
        F (bandId (s, "lo"), n + "Low freq", 20.f, 20000.f, defLo[s], 0.3f);
        F (bandId (s, "hi"), n + "High freq", 20.f, 20000.f, defHi[s], 0.3f);
        C (bandId (s, "type"), n + "Type", { "Compress down", "Compress up", "Expand down", "Expand up" }, 0);
        F (bandId (s, "thr"), n + "Threshold", -90.f, 0.f, -18.f, 1.f, 0.1f);
        F (bandId (s, "range"), n + "Range", 0.f, 30.f, 6.f, 1.f, 0.1f);
        F (bandId (s, "ratio"), n + "Ratio", 1.f, 100.f, 4.f, 0.35f, 0.01f);   // 100 = infinito
        F (bandId (s, "knee"), n + "Knee", 0.f, 72.f, 0.f, 1.f, 0.1f);
        F (bandId (s, "att"), n + "Attack", 0.1f, 500.f, 20.f, 0.163f, 0.01f);   // ms (curva logaritmica aproximada)
        F (bandId (s, "rel"), n + "Release", 1.f, 2500.f, 5.f, 0.177f, 0.1f);   // ms
        B (bandId (s, "arel"), n + "Auto release", false);
        F (bandId (s, "gain"), n + "Output", -30.f, 30.f, 0.f, 1.f, 0.1f);
        B (bandId (s, "mute"), n + "Mute", false);
        B (bandId (s, "solo"), n + "Solo", false);
        B (bandId (s, "byp"), n + "Bypass", false);
        C (bandId (s, "ch"), n + "Channels", { "Stereo", "Left", "Right", "Mid", "Side" }, 0);
        F (bandId (s, "link"), n + "Stereo link", 0.f, 100.f, 100.f, 1.f, 1.f);
        C (bandId (s, "sc"), n + "Sidechain", { "Internal", "External" }, 0);
        F (bandId (s, "schp"), n + "SC high-pass", 0.f, 20000.f, 0.f, 0.3f, 1.f);
        F (bandId (s, "sclp"), n + "SC low-pass", 0.f, 20000.f, 0.f, 0.3f, 1.f);
        B (bandId (s, "free"), n + "Free sidechain", false);
        F (bandId (s, "freef"), n + "Free SC freq", 20.f, 20000.f, 1000.f, 0.3f);
        F (bandId (s, "freeq"), n + "Free SC Q", 0.1f, 10.f, 1.f, 0.5f);
        F (bandId (s, "look"), n + "Lookahead", 0.f, 20.f, 1.f, 1.f, 0.1f);
        F (bandId (s, "slo"), n + "Low edge slope", 24.f, 96.f, 24.f, 1.f, 0.1f);
        F (bandId (s, "shi"), n + "High edge slope", 24.f, 96.f, 24.f, 1.f, 0.1f);
    }
    C ("audition", "Audition", { "Off", "Band 1", "Band 2", "Band 3", "Band 4", "Band 5", "Band 6" }, 0);
    C ("os", "Oversampling", { "Off", "2x", "4x", "8x" }, juce::jlimit (0, 3, TitMbProcessor::settingInt ("defOs", 0)));
    C ("phase", "Phase mode", { "Minimum", "Linear", "Minimum", "Dynamic" }, juce::jlimit (0, 3, TitMbProcessor::settingInt ("defPhase", 3)));   // el valor 0 (antes "dinamica / optimizada") se conserva por compatibilidad con proyectos guardados y suena igual que la minima
    F ("slope", "Crossover slope", 24.f, 96.f, 24.f, 1.f, 0.1f);
    F ("drywet", "Dry/Wet", 0.f, 100.f, 100.f, 1.f, 1.f);
    B ("autogain", "Autogain", settingInt ("autogain", 0) != 0);
    F ("outgain", "Output gain", -24.f, 24.f, 0.f, 1.f, 0.1f);
    B ("lookon", "Lookahead on", settingInt ("defLook", 0) != 0);
    return L;
}

TitMbProcessor::TitMbProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                       .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "TITMB", createLayout())
{
    for (auto& g : grDb) g = 0.f;
    linWorker.startThread();
    // preset de arranque elegido por el usuario (si no hay ninguno, arranca sin bandas)
    const auto sp = settingStr ("startupPreset", "");
    if (sp.isNotEmpty()) loadPreset (sp);
    abState[0] = abState[1] = apvts.copyState();
}

void TitMbProcessor::handleAsyncUpdate()
{
    const int l = pendingLatency.load();
    if (l != getLatencySamples()) setLatencySamples (l);   // solo si cambia de verdad: un aviso repetido hace que algunos hosts reinicien el plugin en bucle
    if (linWanted.exchange (false) && ! linReady.load()) buildLinConv();
}

void TitMbProcessor::buildLinConv()
{
    for (auto& row : linConv) for (auto& cv : row) { cv = std::make_unique<juce::dsp::Convolution>(); cv->prepare (linSpec); }
    linReady = true;
}

void TitMbProcessor::prepareToPlay (double sr, int bs)
{
    sampleRate = sr; engine.prepare (sr); lastLatency = -1; scTmp.setSize (2, juce::jmax (bs, 512)); curBlock = juce::jmax (bs, 512);
    linBuf.setSize (titmb::kMaxBands * 2, curBlock); linNSeg = -1; lastOs = -1; osExtBuf.setSize (2, curBlock);
    for (int i = 0; i < 3; ++i)
    {
        osMain[i] = std::make_unique<juce::dsp::Oversampling<float>> (2, (size_t) (i + 1), juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
        osExt[i] = std::make_unique<juce::dsp::Oversampling<float>> (2, (size_t) (i + 1), juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
        osBand[i] = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) titmb::kMaxBands * 2, (size_t) (i + 1), juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
        osMain[i]->initProcessing ((size_t) curBlock); osExt[i]->initProcessing ((size_t) curBlock); osBand[i]->initProcessing ((size_t) curBlock);
    }
    linReady = false; linWanted = false; linSpec = juce::dsp::ProcessSpec { sr, (juce::uint32) curBlock, 1 };
    for (auto& row : linConv) for (auto& cv : row) cv.reset();
    if ((int) rp ("phase")->load() == 1) buildLinConv();   // solo si ya esta en fase lineal; si no, se crean al elegirla
}

// ------------------------------------------------------------------ DSP
void TitMbProcessor::ensureLinear (const titmb::Params& p)
{
    // el diseno de las IR (pesado) se hace en un hilo aparte; en el hilo de audio solo se entregan las IR ya listas (sin saltos al arrastrar)
    bool same = (linNSeg == p.nBands);
    for (int i = 0; same && i < p.nBands - 1; ++i) same = std::abs (linXo[i] - p.xover[i]) < 1e-9 && std::abs (linXs[i] - p.xslope[i]) < 1e-9;
    if (! same)
    {
        linNSeg = p.nBands; for (int i = 0; i < p.nBands - 1; ++i) { linXo[i] = p.xover[i]; linXs[i] = p.xslope[i]; }
        { const juce::SpinLock::ScopedLockType sl (linLock); linReq.nSeg = p.nBands; for (int i = 0; i < p.nBands - 1; ++i) { linReq.xo[i] = p.xover[i]; linReq.xs[i] = p.xslope[i]; } linReq.serial++; }
        linWorker.notify();
    }
    // si hay IR nuevas listas, cargarlas (la convolucion de JUCE hace el cambio con un cruce suave)
    std::vector<std::vector<float>> ready; { const juce::SpinLock::ScopedTryLockType tl (linLock); if (tl.isLocked() && linDone.serial != linApplied) { ready.swap (linDone.irs); linApplied = linDone.serial; } }
    for (size_t k = 0; k < ready.size() && k < (size_t) titmb::kMaxBands; ++k)
        for (int c = 0; c < 2; ++c)
        {
            juce::AudioBuffer<float> ir (1, kLinN); std::copy (ready[k].begin(), ready[k].end(), ir.getWritePointer (0));
            linConv[k][c]->loadImpulseResponse (std::move (ir), sampleRate, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
        }
}

void TitMbProcessor::LinWorker::run()
{
    while (! threadShouldExit())
    {
        wait (-1); if (threadShouldExit()) break;
        for (;;)   // diseña siempre la ultima peticion; pausa corta para no saturar mientras se arrastra
        {
            Req r; { const juce::SpinLock::ScopedLockType sl (o.linLock); r = o.linReq; }
            if (r.serial == o.linBuiltSerial) break;
            auto irs = titmb::designLinearBands (o.sampleRate, r.nSeg, r.xo, r.xs, kLinN);
            { const juce::SpinLock::ScopedLockType sl (o.linLock); o.linDone.irs = std::move (irs); o.linDone.serial = r.serial; }
            o.linBuiltSerial = r.serial;
            wait (30); if (threadShouldExit()) return;
        }
    }
}

int TitMbProcessor::buildEngineParams (Params& p, int* segToSlot) const
{
    struct Slot { int s; double lo, hi; };
    Slot act[kMaxUserBands]; int na = 0;
    for (int s = 0; s < kMaxUserBands; ++s)
        if (rp (bandId (s, "on"))->load() > 0.5f)
        { double lo = rp (bandId (s, "lo"))->load(), hi = rp (bandId (s, "hi"))->load(); if (hi < lo) std::swap (lo, hi); act[na++] = { s, lo, hi }; }
    std::sort (act, act + na, [] (const Slot& a, const Slot& b) { return a.lo < b.lo; });

    p.slope = (double) rp ("slope")->load(); p.dryWet = rp ("drywet")->load(); p.autogain = rp ("autogain")->load() > 0.5f; p.outGainDb = rp ("outgain")->load();
    const bool lookOn = rp ("lookon")->load() > 0.5f;
    int ns = 0; double cur = 0.0;     // cur = limite superior del ultimo segmento (0 = desde el principio)
    auto addFiller = [&] (double top) {
        if (ns > 0) p.xover[ns - 1] = cur;
        BandParams& b = p.band[ns]; b = BandParams(); b.active = true; b.bypass = true; segToSlot[ns] = -1; ++ns; cur = top; };
    for (int i = 0; i < na; ++i)
    {
        double lo = act[i].lo, hi = act[i].hi; if (i + 1 < na) hi = std::min (hi, act[i + 1].lo);
        if (lo <= 20.5) lo = 0.0;
        if (lo > cur + 1.0 && ns + 2 <= kMaxBands) addFiller (lo);      // hueco por debajo de la banda
        if (ns >= kMaxBands) break;
        const int s = act[i].s;
        if (ns > 0) p.xover[ns - 1] = lo > cur ? lo : cur;
        BandParams& b = p.band[ns]; b = BandParams(); b.active = true;
        b.mute = rp (bandId (s, "mute"))->load() > 0.5f; b.solo = rp (bandId (s, "solo"))->load() > 0.5f; b.bypass = rp (bandId (s, "byp"))->load() > 0.5f;
        b.dyn.type = (int) rp (bandId (s, "type"))->load(); b.dyn.thr = rp (bandId (s, "thr"))->load(); b.dyn.rangeDb = rp (bandId (s, "range"))->load();
        b.dyn.ratio = rp (bandId (s, "ratio"))->load() >= 99.9f ? 1.0e6 : (double) rp (bandId (s, "ratio"))->load(); b.dyn.knee = rp (bandId (s, "knee"))->load();
        b.dyn.attackMs = rp (bandId (s, "att"))->load(); b.dyn.releaseMs = rp (bandId (s, "rel"))->load(); b.dyn.gainDb = rp (bandId (s, "gain"))->load(); b.dyn.autoRel = rp (bandId (s, "arel"))->load() > 0.5f;
        b.chMode = (int) rp (bandId (s, "ch"))->load(); b.stereoLink = rp (bandId (s, "link"))->load(); b.scSource = (int) rp (bandId (s, "sc"))->load();
        b.scHp = rp (bandId (s, "schp"))->load(); b.scLp = rp (bandId (s, "sclp"))->load();
        b.freeSc = rp (bandId (s, "free"))->load() > 0.5f; b.freeFreq = rp (bandId (s, "freef"))->load(); b.freeQ = rp (bandId (s, "freeq"))->load();
        b.lookaheadMs = lookOn ? rp (bandId (s, "look"))->load() : 0.0;
        if ((int) rp ("audition")->load() == s + 1) p.audSeg = ns;
        segToSlot[ns] = s; ++ns; cur = hi;
    }
    if (na > 0 && cur < 19990.0 && ns + 1 <= kMaxBands) addFiller (20000.0);   // hueco por encima de la ultima banda
    p.nBands = ns;
    for (int i = 0; i + 1 < ns; ++i)      // pendiente de cada crossover: borde alto de la banda de abajo, o borde bajo de la de arriba
    {
        double sl = p.slope;
        if (segToSlot[i] >= 0) sl = (double) rp (bandId (segToSlot[i], "shi"))->load();
        else if (segToSlot[i + 1] >= 0) sl = (double) rp (bandId (segToSlot[i + 1], "slo"))->load();
        p.xslope[i] = juce::jlimit (24.0, 96.0, sl);
    }
    return ns;
}

void TitMbProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    const int n = buffer.getNumSamples();
    // algunos analizadores externos mandan bloques mucho mas grandes que el preparado (o de tamano variable):
    // se trocean para que el sobremuestreo, la fase lineal y los buffers internos siempre trabajen con su tamano previsto
    // (antes un bloque grande desactivaba esos modos y reconfiguraba el motor entero en el hilo de audio)
    if (n > curBlock && curBlock > 0)
    {
        for (int pos = 0; pos < n; pos += curBlock)
        {
            const int len = juce::jmin (curBlock, n - pos);
            juce::AudioBuffer<float> sub (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), pos, len);
            processBlock (sub, midi);
        }
        return;
    }
    if (buffer.getNumChannels() < 2) return;
    float* L = buffer.getWritePointer (0); float* R = buffer.getWritePointer (1);

    // sidechain externo (si el bus esta activo)
    const float* eL = nullptr; const float* eR = nullptr;
    if (getBusCount (true) > 1 && getBus (true, 1) != nullptr && getBus (true, 1)->isEnabled())
    {
        auto sc = getBusBuffer (buffer, true, 1);
        if (sc.getNumChannels() > 0) { eL = sc.getReadPointer (0); eR = sc.getNumChannels() > 1 ? sc.getReadPointer (1) : eL; }
    }

    Params p; int segToSlot[kMaxBands]; const int ns = buildEngineParams (p, segToSlot);
    extScActive.store (eL != nullptr, std::memory_order_relaxed);
    if (eL != nullptr && scViewOn.load (std::memory_order_relaxed))
    { int s1, z1, s2, z2; scFifo.prepareToWrite (n, s1, z1, s2, z2);
      for (int i = 0; i < z1; ++i) { scBuf[(size_t) (s1 + i)] = eL[i]; scBufR[(size_t) (s1 + i)] = eR[i]; }
      for (int i = 0; i < z2; ++i) { scBuf[(size_t) (s2 + i)] = eL[z1 + i]; scBufR[(size_t) (s2 + i)] = eR[z1 + i]; }
      scFifo.finishedWrite (z1 + z2); }

    // analizador: entrada (pre), canales L y R por separado (como TIT METER)
    { int s1, z1, s2, z2; preFifo.prepareToWrite (n, s1, z1, s2, z2);
      for (int i = 0; i < z1; ++i) { preBuf[(size_t) (s1 + i)] = L[i]; preBufR[(size_t) (s1 + i)] = R[i]; }
      for (int i = 0; i < z2; ++i) { preBuf[(size_t) (s2 + i)] = L[z1 + i]; preBufR[(size_t) (s2 + i)] = R[z1 + i]; }
      preFifo.finishedWrite (z1 + z2); }
    float pin = 0.f; for (int i = 0; i < n; ++i) pin = juce::jmax (pin, std::abs (L[i]), std::abs (R[i]));
    peakIn = juce::jmax (pin, peakIn * 0.9f); inPeakDb = juce::Decibels::gainToDecibels (peakIn, -120.f);

    if (ns > 0)
    {
        const int osIdx = juce::jlimit (0, 3, (int) rp ("os")->load()), fct = 1 << osIdx;
        const bool useOs = osIdx > 0 && n <= curBlock;
        if (useOs != (lastOs > 0) || (useOs && osIdx != lastOs) || (!useOs && lastOs != 0)) { lastOs = useOs ? osIdx : 0; engine.prepare (sampleRate * (useOs ? fct : 1)); lastLatency = -1; linNSeg = -1; }
        const int phIdx = (int) rp ("phase")->load(); p.phaseMode = phIdx == 3 ? 3 : (phIdx == 0 ? 2 : 0);
        if (phIdx == 1 && ! linReady.load()) { linWanted = true; triggerAsyncUpdate(); }   // aun sin convoluciones: se crean en el hilo de mensajes y mientras tanto suena en fase minima
        const bool lin = phIdx == 1 && n <= curBlock && linReady.load();   // fase lineal tambien con sobremuestreo: el FIR de cada banda se aplica a la frecuencia base y luego cada banda se sube al mismo sobremuestreo (antes, con sobremuestreo, caia en fase minima y las bandas quedaban desfasadas: picos)
        const float* const* lb = nullptr;
        const float* linPtrUp[titmb::kMaxBands * 2] = {};
        if (lin)
        {
            p.phaseMode = 1; p.linDelay = (kLinN / 2) * (useOs ? fct : 1); ensureLinear (p);
            for (int k = 0; k < p.nBands; ++k)
                for (int c = 0; c < 2; ++c)
                {
                    float* d = linBuf.getWritePointer (2 * k + c); std::copy (c == 0 ? L : R, (c == 0 ? L : R) + n, d);
                    float* ch[1] = { d }; juce::dsp::AudioBlock<float> blk (ch, 1, (size_t) n);
                    juce::dsp::ProcessContextReplacing<float> ctx (blk); linConv[k][c]->process (ctx); linPtr[2 * k + c] = d;
                }
            lb = linPtr;
            if (useOs)
            {
                juce::dsp::AudioBlock<float> bb (linBuf.getArrayOfWritePointers(), (size_t) (2 * p.nBands), (size_t) n);
                auto bu = osBand[osIdx - 1]->processSamplesUp (bb);
                for (int k = 0; k < 2 * p.nBands; ++k) linPtrUp[k] = bu.getChannelPointer ((size_t) k);
                lb = linPtrUp;
            }
        }
        int lat = 0;
        if (useOs)
        {
            float* io[2] = { L, R }; juce::dsp::AudioBlock<float> blk (io, 2, (size_t) n);
            auto up = osMain[osIdx - 1]->processSamplesUp (blk);
            const float* eU[2] = { nullptr, nullptr };
            if (eL != nullptr)
            {
                for (int i = 0; i < n; ++i) { osExtBuf.setSample (0, i, eL[i]); osExtBuf.setSample (1, i, eR[i]); }
                float* eio[2] = { osExtBuf.getWritePointer (0), osExtBuf.getWritePointer (1) }; juce::dsp::AudioBlock<float> eb (eio, 2, (size_t) n);
                auto eup = osExt[osIdx - 1]->processSamplesUp (eb); eU[0] = eup.getChannelPointer (0); eU[1] = eup.getChannelPointer (1);
            }
            lat = (engine.latencySamples (p) + fct - 1) / fct + (int) std::lround (osMain[osIdx - 1]->getLatencyInSamples());
            engine.process (up.getChannelPointer (0), up.getChannelPointer (1), eU[0], eU[1], (int) up.getNumSamples(), p, lin ? lb : nullptr);
            osMain[osIdx - 1]->processSamplesDown (blk);
        }
        else
        {
            lat = engine.latencySamples (p);
            engine.process (L, R, eL, eR, n, p, lb);
        }
        if (lat != lastLatency) { lastLatency = lat; pendingLatency.store (lat); triggerAsyncUpdate(); }
        for (int s = 0; s < kMaxUserBands; ++s) grDb[s] = 0.f;
        for (int k = 0; k < ns; ++k) if (segToSlot[k] >= 0) grDb[segToSlot[k]] = (float) engine.lastGainDb (k);
    }
    else { if (lastLatency != 0) { lastLatency = 0; pendingLatency.store (0); triggerAsyncUpdate(); } for (auto& g : grDb) g = 0.f; }

    { int s1, z1, s2, z2; postFifo.prepareToWrite (n, s1, z1, s2, z2);
      for (int i = 0; i < z1; ++i) { postBuf[(size_t) (s1 + i)] = L[i]; postBufR[(size_t) (s1 + i)] = R[i]; }
      for (int i = 0; i < z2; ++i) { postBuf[(size_t) (s2 + i)] = L[z1 + i]; postBufR[(size_t) (s2 + i)] = R[z1 + i]; }
      postFifo.finishedWrite (z1 + z2); }
    float po = 0.f; for (int i = 0; i < n; ++i) po = juce::jmax (po, std::abs (L[i]), std::abs (R[i]));
    peakOut = juce::jmax (po, peakOut * 0.9f); outPeakDb = juce::Decibels::gainToDecibels (peakOut, -120.f);
}

// ------------------------------------------------------------------ estado y presets
juce::AudioProcessorEditor* TitMbProcessor::createEditor() { return new TitMbEditor (*this); }

void TitMbProcessor::getStateInformation (juce::MemoryBlock& d)
{
    auto st = apvts.copyState(); std::unique_ptr<juce::XmlElement> x (st.createXml());
    if (x == nullptr) return; x->setAttribute ("w", editorWidth); x->setAttribute ("h", editorHeight); copyXmlToBinary (*x, d);
}
void TitMbProcessor::setStateInformation (const void* d, int s)
{
    if (auto x = getXmlFromBinary (d, s))
    {
        editorWidth = x->getIntAttribute ("w", 1100); editorHeight = x->getIntAttribute ("h", 680);
        if (x->hasTagName (apvts.state.getType().toString())) apvts.replaceState (juce::ValueTree::fromXml (*x));
    }
}
void TitMbProcessor::loadStateTree (const juce::ValueTree& t) { if (t.isValid()) apvts.replaceState (t.createCopy()); }

juce::File TitMbProcessor::presetDir()
{ auto d = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("TIT Audio").getChildFile ("TITMB presets"); d.createDirectory(); return d; }
juce::StringArray TitMbProcessor::listPresets() const
{
    juce::StringArray r; for (auto& f : presetDir().findChildFiles (juce::File::findFiles, false, "*.xml")) r.add (f.getFileNameWithoutExtension());
    r.sort (true); return r;
}
bool TitMbProcessor::savePreset (const juce::String& name)
{
    auto nm = juce::File::createLegalFileName (name.trim()); if (nm.isEmpty()) return false;
    auto st = apvts.copyState(); std::unique_ptr<juce::XmlElement> x (st.createXml()); if (x == nullptr) return false;
    return presetDir().getChildFile (nm + ".xml").replaceWithText (x->toString());
}
bool TitMbProcessor::loadPreset (const juce::String& name)
{
    auto f = presetDir().getChildFile (juce::File::createLegalFileName (name) + ".xml"); if (! f.existsAsFile()) return false;
    if (auto x = juce::XmlDocument::parse (f)) { if (x->hasTagName (apvts.state.getType().toString())) { loadStateTree (juce::ValueTree::fromXml (*x)); return true; } }
    return false;
}

void TitMbProcessor::pushUndo() { undoStack.push_back (apvts.copyState()); if (undoStack.size() > 100) undoStack.erase (undoStack.begin()); redoStack.clear(); }
void TitMbProcessor::undo() { if (undoStack.empty()) return; redoStack.push_back (apvts.copyState()); auto t = undoStack.back(); undoStack.pop_back(); loadStateTree (t); }
void TitMbProcessor::redo() { if (redoStack.empty()) return; undoStack.push_back (apvts.copyState()); auto t = redoStack.back(); redoStack.pop_back(); loadStateTree (t); }

void TitMbProcessor::toggleAB()
{
    abState[abIndex] = apvts.copyState(); abIndex = 1 - abIndex; pushUndo(); loadStateTree (abState[abIndex]);
}
void TitMbProcessor::copyToOther() { abState[1 - abIndex] = apvts.copyState(); }
void TitMbProcessor::copyToClipboard()
{
    auto st = apvts.copyState(); std::unique_ptr<juce::XmlElement> x (st.createXml());
    if (x != nullptr) juce::SystemClipboard::copyTextToClipboard ("TITMB:" + x->toString (juce::XmlElement::TextFormat().singleLine()));
}
bool TitMbProcessor::pasteFromClipboard()
{
    auto t = juce::SystemClipboard::getTextFromClipboard(); if (! t.startsWith ("TITMB:")) return false;
    if (auto x = juce::XmlDocument::parse (t.fromFirstOccurrenceOf ("TITMB:", false, false)))
        if (x->hasTagName (apvts.state.getType().toString())) { pushUndo(); loadStateTree (juce::ValueTree::fromXml (*x)); return true; }
    return false;
}
void TitMbProcessor::setParam (const juce::String& id, float v)
{
    if (auto* p = apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture(); }
}
float TitMbProcessor::getParam (const juce::String& id) const { auto* v = apvts.getRawParameterValue (id); return v ? v->load() : 0.f; }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TitMbProcessor(); }
