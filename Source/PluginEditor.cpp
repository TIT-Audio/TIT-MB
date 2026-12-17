#include "PluginEditor.h"
#include "BinaryData.h"

using namespace titmb;
static bool isEn() { return TitMbProcessor::settingInt ("lang", 1) == 1; }   // idioma: 0 espanol, 1 English (por defecto)
static juce::String tr (const char* es, const char* en) { return juce::String::fromUTF8 (isEn() ? en : es); }
static const char* kSlotParams[] = { "on", "lo", "hi", "type", "thr", "range", "ratio", "knee", "att", "rel", "arel", "gain", "mute", "solo", "byp", "ch", "link", "sc", "schp", "sclp", "free", "freef", "freeq", "look" };
static const juce::Colour kOrange (0xffe8a530);

// Ataque y release se muestran de 0 a 100 %. Por dentro el parametro sigue en milisegundos (los proyectos guardados no cambian):
// ms = min + (max - min) * (porcentaje/100)^(1/curva), la misma curva que tenia el mando en ms.
namespace { constexpr double kAttLo = 0.1, kAttHi = 500.0, kAttSk = 0.163, kRelLo = 1.0, kRelHi = 2500.0, kRelSk = 0.177;
    double msToPct (double ms, double lo, double hi, double sk) { return 100.0 * std::pow (juce::jlimit (0.0, 1.0, (ms - lo) / (hi - lo)), sk); }
    double pctToMs (double p, double lo, double hi, double sk) { return lo + (hi - lo) * std::pow (juce::jlimit (0.0, 1.0, p / 100.0), 1.0 / sk); } }

// ============================================================== Panel de controles de la banda
ControlPanel::ControlPanel (TitMbProcessor& p, TitMbEditor& e) : proc (p), ed (e)
{
    setLookAndFeel (&look);
    auto knob = [this] (juce::Slider& s, const char* param, const char* suffix) {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag); s.setRotaryParameters (1.25f * juce::MathConstants<float>::pi, 2.75f * juce::MathConstants<float>::pi, true);
        setupSlider (s, param, suffix); s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 16); };
    auto lin = [this] (juce::Slider& s, const char* param, const char* suffix) {
        s.setSliderStyle (juce::Slider::LinearHorizontal); setupSlider (s, param, suffix); s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 62, 18); };
    knob (thr, "thr", " dB"); knob (range, "range", " dB"); knob (att, "att", " ms"); knob (rel, "rel", " ms");
    // ataque y release en porcentaje (0-100); el parametro interno sigue en ms
    auto pctText = [] (double v) { return juce::String (v, 1); };
    att.setNormalisableRange (juce::NormalisableRange<double> (0.0, 100.0, 0.1)); rel.setNormalisableRange (juce::NormalisableRange<double> (0.0, 100.0, 0.1));
    att.setTextValueSuffix (" %"); rel.setTextValueSuffix (" %"); att.textFromValueFunction = pctText; rel.textFromValueFunction = pctText;
    att.onValueChange = [this] { if (! updating) setP ("att", (float) pctToMs (att.getValue(), kAttLo, kAttHi, kAttSk)); };
    // el mando va siempre de 0 a 100 %; el suelo anti-distorsion de cada banda lo aplica el DSP por dentro
    rel.onValueChange = [this] { if (! updating) setP ("rel", (float) pctToMs (rel.getValue(), kRelLo, kRelHi, kRelSk)); };
    lin (ratio, "ratio", ":1"); ratio.textFromValueFunction = [] (double v) { return v >= 99.9 ? juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x9e")) : juce::String (v, 2); }; lin (knee, "knee", " dB"); lin (look_, "look", " ms");
    lin (link, "link", " %"); lin (schp, "schp", " Hz"); lin (sclp, "sclp", " Hz"); lin (freef, "freef", " Hz"); lin (freeq, "freeq", "");
    auto lab = [this] (juce::Label& l, const char* t) { l.setText (t, juce::dontSendNotification); l.setJustificationType (juce::Justification::centred); l.setFont (juce::FontOptions (11.f, juce::Font::bold)); l.setColour (juce::Label::textColourId, juce::Colour (0xffc8c8d0)); l.setInterceptsMouseClicks (false, false); addAndMakeVisible (l); };
    lab (lThr, "THRESHOLD"); lab (lRange, "RANGE"); lab (lAtt, "ATTACK"); lab (lRel, "RELEASE"); lab (lGain, "OUTPUT");
    lab (lRatio, "RATIO"); lab (lKnee, "KNEE"); lab (lLook, "LOOKAHEAD"); lab (lLink, "STEREO LINK"); lab (lHp, "SC HP"); lab (lLp, "SC LP"); lab (lFf, "SC FREQ"); lab (lFq, "SC Q");

    setupButton (bCompress, "COMPRESS", [this] { ed.beginEdit(); setP ("type", (float) (0 + ((int) proc.getParam (id ("type")) & 1))); });
    setupButton (bExpand, "EXPAND", [this] { ed.beginEdit(); setP ("type", (float) (2 + ((int) proc.getParam (id ("type")) & 1))); });
    setupButton (bDown, "DOWN", [this] { ed.beginEdit(); setP ("type", (float) (((int) proc.getParam (id ("type")) & 2) + 0)); });
    setupButton (bUp, "UP", [this] { ed.beginEdit(); setP ("type", (float) (((int) proc.getParam (id ("type")) & 2) + 1)); });
    setupButton (bAutoRel, "A", [this] { ed.beginEdit(); setP ("arel", proc.getParam (id ("arel")) > 0.5f ? 0.f : 1.f); });
    setupButton (bBand, "BAND", [this] { ed.beginEdit(); setP ("free", 0.f); });
    setupButton (bFree, "FREE", [this] { ed.beginEdit(); setP ("free", 1.f); });
    setupButton (bInt, "IN", [this] { ed.beginEdit(); setP ("sc", 0.f); });
    setupButton (bExt, "EXT", [this] { ed.beginEdit(); setP ("sc", 1.f); });
    setupButton (bAudition, "AUDITION", [this] { const bool on = (int) proc.getParam ("audition") == slot + 1; proc.setParam ("audition", on ? 0.f : (float) (slot + 1)); refresh(); });
    setupButton (bExpert, "EXPERT", [this] { expertOn = ! expertOn; refresh(); if (onLayoutChange) onLayoutChange(); });
    setupButton (bClose, "X", [this] { if (onClose) onClose(); });
    setupButton (bDelete, "D", [this] { if (onDelete) onDelete(); }); bDelete.setTooltip (tr ("Eliminar banda", "Delete band"));
    setupButton (bPower, "ON", [this] { ed.beginEdit(); setP ("byp", proc.getParam (id ("byp")) > 0.5f ? 0.f : 1.f); });
    setupButton (bSt, "ST", [this] { ed.beginEdit(); setP ("ch", 0.f); });
    setupButton (bL, "L", [this] { ed.beginEdit(); setP ("ch", 1.f); });
    setupButton (bR, "R", [this] { ed.beginEdit(); setP ("ch", 2.f); });
    setupButton (bM, "MID", [this] { ed.beginEdit(); setP ("ch", 3.f); });
    setupButton (bS, "SIDE", [this] { ed.beginEdit(); setP ("ch", 4.f); });
}

void ControlPanel::setupSlider (juce::Slider& s, const char* param, const juce::String& suffix)
{
    if (auto* p = proc.apvts.getParameter (bandId (0, param)))
    { auto r = p->getNormalisableRange(); s.setNormalisableRange (juce::NormalisableRange<double> (r.start, r.end, r.interval, r.skew)); }
    s.setTextValueSuffix (suffix); s.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white); s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colour (0x00000000));
    s.setColour (juce::Slider::thumbColourId, juce::Colours::white);
    s.onDragStart = [this] { ed.beginEdit(); };
    s.onValueChange = [this, &s, param] { if (! updating) setP (param, (float) s.getValue()); };
    addAndMakeVisible (s);
}
void ControlPanel::setupButton (juce::TextButton& b, const juce::String& txt, std::function<void()> cb)
{
    b.setButtonText (txt); b.onClick = std::move (cb); b.setClickingTogglesState (false);
    b.setColour (juce::TextButton::buttonColourId, juce::Colour (0xcc26262c)); b.setColour (juce::TextButton::textColourOffId, juce::Colour (0xffd0d0d8)); b.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
    addAndMakeVisible (b);
}

double ControlPanel::relFloor() const
{   // mismo calculo que el motor: 800 / frecuencia central geometrica de la banda (minimo 20 Hz)
    const double fl = std::max (20.0, (double) proc.getParam (id ("lo"))), fh = std::max (fl, (double) proc.getParam (id ("hi")));
    return 800.0 / std::max (20.0, std::sqrt (fl * fh));
}

void ControlPanel::refresh()
{
    updating = true;
    auto sv = [this] (juce::Slider& s, const char* n) { if (! s.isMouseButtonDown()) s.setValue (proc.getParam (id (n)), juce::dontSendNotification); };
    sv (thr, "thr"); sv (range, "range"); if (! att.isMouseButtonDown()) att.setValue (msToPct (proc.getParam (id ("att")), kAttLo, kAttHi, kAttSk), juce::dontSendNotification); if (! rel.isMouseButtonDown())
    {   // el mando siempre va de 0 a 100 %; el suelo de la banda se aplica dentro del DSP
        rel.setValue (msToPct (proc.getParam (id ("rel")), kRelLo, kRelHi, kRelSk), juce::dontSendNotification);
    } sv (gain, "gain"); sv (ratio, "ratio"); sv (knee, "knee"); sv (look_, "look");
    sv (link, "link"); sv (schp, "schp"); sv (sclp, "sclp"); sv (freef, "freef"); sv (freeq, "freeq");
    const int t = (int) proc.getParam (id ("type")), ch = (int) proc.getParam (id ("ch")); const bool fr = proc.getParam (id ("free")) > 0.5f, ext = proc.getParam (id ("sc")) > 0.5f;
    const auto acc = look.accent;
    auto tg = [&] (juce::TextButton& b, bool on) { b.setToggleState (on, juce::dontSendNotification); b.setColour (juce::TextButton::buttonOnColourId, acc); };
    tg (bCompress, (t >> 1) == 0); tg (bExpand, (t >> 1) == 1); tg (bDown, (t & 1) == 0); tg (bUp, (t & 1) == 1);
    tg (bAutoRel, proc.getParam (id ("arel")) > 0.5f); rel.setAlpha (proc.getParam (id ("arel")) > 0.5f ? 0.4f : 1.f); tg (bBand, ! fr); tg (bFree, fr); tg (bInt, ! ext); tg (bExt, ext); tg (bExpert, expertOn); tg (bAudition, (int) proc.getParam ("audition") == slot + 1); tg (bPower, proc.getParam (id ("byp")) < 0.5f);
    tg (bSt, ch == 0); tg (bL, ch == 1); tg (bR, ch == 2); tg (bM, ch == 3); tg (bS, ch == 4);
    // los mandos que no sirven en el modo elegido desaparecen
    const bool ex = expertOn;
    for (auto* c : std::initializer_list<juce::Component*> { &bSt, &bL, &bR, &bM, &bS }) c->setVisible (ex);
    link.setVisible (ex && ch == 0); lLink.setVisible (ex && ch == 0);
    schp.setVisible (ex && ! fr); sclp.setVisible (ex && ! fr); lHp.setVisible (ex && ! fr); lLp.setVisible (ex && ! fr);
    freef.setVisible (ex && fr); freeq.setVisible (ex && fr); lFf.setVisible (ex && fr); lFq.setVisible (ex && fr);
    updating = false; repaint();
}

void ControlPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.f);
    g.setColour (juce::Colour (0x70121216)); g.fillRoundedRectangle (r, 8.f);
    g.setColour (look.accent.withAlpha (0.6f)); g.drawRoundedRectangle (r, 8.f, 1.2f);
    g.setColour (juce::Colour (0xffc8c8d0)); g.setFont (juce::FontOptions (11.f, juce::Font::bold));
    g.drawText ("MODE", 470, 32, 90, 14, juce::Justification::centredLeft); g.drawText ("SIDE CHAIN", 470, 106, 120, 14, juce::Justification::centredLeft);
}

void ControlPanel::resized()
{
    const int w = getWidth();
    bPower.setBounds (8, 8, 36, 20); bClose.setBounds (w - 28, 8, 20, 20); bDelete.setBounds (w - 54, 8, 22, 20); bExpert.setBounds (w - 126, 8, 66, 20);
    juce::Slider* ks[5] = { &thr, &range, &att, &rel, &gain }; juce::Label* ls[5] = { &lThr, &lRange, &lAtt, &lRel, &lGain };
    for (int i = 0; i < 5; ++i) { const int x = 14 + i * 88; ls[i]->setBounds (x, 30, 84, 14); ks[i]->setBounds (x, 44, 84, 92); }
    bCompress.setBounds (470, 50, 78, 22); bExpand.setBounds (550, 50, 78, 22);
    bDown.setBounds (470, 76, 78, 22); bUp.setBounds (550, 76, 78, 22);
    bAutoRel.setBounds (14 + 3 * 88 + 60, 136, 24, 14);   // pequeno, debajo del knob de release
    bBand.setBounds (470, 122, 78, 22); bFree.setBounds (550, 122, 78, 22);
    bInt.setBounds (470, 148, 78, 22); bExt.setBounds (550, 148, 78, 22); bAudition.setBounds (470, 174, 158, 22);
    lRatio.setBounds (14, 136, 140, 14); ratio.setBounds (14, 150, 220, 22);
    lKnee.setBounds (240, 136, 100, 14); knee.setBounds (240, 150, 220, 22);
    lLook.setBounds (14, 176, 140, 14); look_.setBounds (14, 190, 220, 22);
    // expert (fila de abajo)
    juce::TextButton* cb[5] = { &bSt, &bL, &bR, &bM, &bS };
    for (int i = 0; i < 5; ++i) cb[i]->setBounds (14 + i * 56, 224, 52, 22);
    lLink.setBounds (300, 224, 80, 22); link.setBounds (380, 224, 250, 22);
    lHp.setBounds (14, 254, 60, 22); schp.setBounds (74, 254, 200, 22); lLp.setBounds (290, 254, 60, 22); sclp.setBounds (350, 254, 200, 22);
    lFf.setBounds (14, 254, 60, 22); freef.setBounds (74, 254, 200, 22); lFq.setBounds (290, 254, 60, 22); freeq.setBounds (350, 254, 200, 22);
}

// ============================================================== Editor
TitMbEditor::TitMbEditor (TitMbProcessor& p) : AudioProcessorEditor (p), proc (p), panel (p, *this)
{
    // VERSION DE PRUEBA: interruptores en TITMB.settings (dbgTest = suma de: 1 abrir a 900x540 sin el tamaño guardado, 2 ventana de tamaño fijo,
    // 4 sin imagen de fondo, 8 sin temporizador, 16 sin foco de teclado)
    const int dbg = TitMbProcessor::settingInt ("dbgTest", 0);
    setLookAndFeel (&look); setWantsKeyboardFocus ((dbg & 16) == 0);
    if ((dbg & 2) == 0) { setResizable (true, true); setResizeLimits (900, 540, 2600, 1500); }
    if (dbg & 1) setSize (900, 540);
    else setSize (juce::jlimit (900, 2600, proc.editorWidth), juce::jlimit (540, 1500, proc.editorHeight));
    fftMode = TitMbProcessor::settingInt ("analyzerFft", 1) != 0; analyzerMode = TitMbProcessor::settingInt ("analyzerView", 3);
    reloadColours(); loadBackground();

    auto btn = [this] (juce::TextButton& b, const juce::String& t, std::function<void()> cb) {
        b.setButtonText (t); b.onClick = std::move (cb); b.setColour (juce::TextButton::buttonColourId, juce::Colour (0xaa1c1c22)); b.setColour (juce::TextButton::textColourOffId, juce::Colour (0xffe0e0e8));
        b.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffff2fb0)); b.setColour (juce::TextButton::textColourOnId, juce::Colours::black); addAndMakeVisible (b); };
    btn (bPreset, "Preset", [this] { showPresetMenu(); });
    btn (bAB, "A", [this] { proc.toggleAB(); });
    btn (bCopy, "Copy", [this] { showCopyMenu(); });
    btn (bUndo, "<", [this] { proc.undo(); });
    btn (bRedo, ">", [this] { proc.redo(); });
    btn (bSettings, "Ajustes", [this] { showSettings(); });
    btn (bAnalyzer, "", [this] { analyzerMode = (analyzerMode + 1) % 4; TitMbProcessor::setSettingInt ("analyzerView", analyzerMode); });
    btn (bScView, "", [this] { scView = ! scView; proc.scViewOn.store (scView); TitMbProcessor::setSettingInt ("analyzerSc", scView ? 1 : 0); });
    scView = TitMbProcessor::settingInt ("analyzerSc", 0) == 1; proc.scViewOn.store (scView);
    btn (bLook, "Lookahead", [this] { proc.pushUndo(); proc.setParam ("lookon", proc.getParam ("lookon") > 0.5f ? 0.f : 1.f); });
    btn (bPhase, "", [this] { proc.pushUndo(); const int cur = (int) proc.getParam ("phase"); proc.setParam ("phase", cur == 3 ? 2.f : (cur == 1 ? 3.f : 1.f)); });   // Minima -> Lineal -> Dinamica -> Minima (el 0 antiguo cuenta como minima)
    btn (bOs, "", [this] { proc.pushUndo(); proc.setParam ("os", (float) (((int) proc.getParam ("os") + 1) % 4)); });
    btn (bSlope, "", [this] { proc.pushUndo(); const float v = (float) (std::fmod (std::floor (proc.getParam ("slope") / 24.0 + 0.5) * 24.0, 96.0) + 24.0); proc.setParam ("slope", v); for (int s = 0; s < 6; ++s) { proc.setParam (bandId (s, "slo"), v); proc.setParam (bandId (s, "shi"), v); } });
    btn (bAuto, "Autogain", [this] { proc.pushUndo(); proc.setParam ("autogain", proc.getParam ("autogain") > 0.5f ? 0.f : 1.f); });
    btn (bScale, "", [this] { juce::PopupMenu m; static const double sc[6] = { 3, 6, 12, 18, 24, 36 }; for (int k = 0; k < 6; ++k) m.addItem (k + 1, "+/- " + juce::String ((int) sc[k]) + " dB", true, sc[k] == gScale);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&bScale), [this] (int r) { static const double s2[6] = { 3, 6, 12, 18, 24, 36 }; if (r >= 1 && r <= 6) { gScale = s2[r - 1]; repaint(); } }); });
    auto sl = [this] (juce::Slider& s, juce::Label& l, const char* param, const juce::String& name, const char* suffix) {
        s.setSliderStyle (juce::Slider::LinearHorizontal); s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 18); s.setTextValueSuffix (suffix);
        if (auto* pp = proc.apvts.getParameter (param)) { auto r = pp->getNormalisableRange(); s.setNormalisableRange (juce::NormalisableRange<double> (r.start, r.end, r.interval, r.skew)); }
        s.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white); s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colour (0x00000000));
        s.onDragStart = [this] { proc.pushUndo(); };
        s.onValueChange = [this, &s, param] { proc.setParam (param, (float) s.getValue()); };
        l.setText (name, juce::dontSendNotification); l.setColour (juce::Label::textColourId, juce::Colour (0xffc8c8d0)); l.setFont (juce::FontOptions (12.f));
        addAndMakeVisible (s); addAndMakeVisible (l); };
    sl (sWet, lWet, "drywet", "Dry/Wet", " %"); sl (sOut, lOut, "outgain", tr ("Salida", "Output"), " dB");
    addChildComponent (panel); panel.setVisible (false);
    panel.onClose = [this] { selectBand (-1); };
    panel.onDelete = [this] { if (selected >= 0) deleteBand (selected); };
    panel.onLayoutChange = [this] { layoutPanel(); };
    if ((dbg & 8) == 0) startTimerHz (30);
}

TitMbEditor::~TitMbEditor() { stopTimer(); setLookAndFeel (nullptr); proc.editorWidth = getWidth(); proc.editorHeight = getHeight(); }

void TitMbEditor::loadBackground()
{
    if (TitMbProcessor::settingInt ("dbgTest", 0) & 4) { bg = juce::Image(); return; }
    const int v = TitMbProcessor::settingInt ("background", 1);
    bg = v == 1 ? juce::ImageCache::getFromMemory (BinaryData::bg_v1_jpg, BinaryData::bg_v1_jpgSize)
                : juce::ImageCache::getFromMemory (BinaryData::bg_v2_jpg, BinaryData::bg_v2_jpgSize);
    repaint();
}

void TitMbEditor::reloadColours()
{
    static const juce::uint32 def[6] = { 0xffff3b3b, 0xff3f8cff, 0xff4fd85a, 0xff9b5cf6, 0xffff9a2e, 0xffff4fc3 };   // roja, azul, verde, violeta, naranja, rosa
    for (int i = 0; i < kMaxUserBands; ++i)
    {
        auto s = TitMbProcessor::settingStr ("col" + juce::String (i + 1), ""); slotCol[i] = s.isNotEmpty() ? juce::Colour::fromString (s) : juce::Colour (def[i]);
        auto r = TitMbProcessor::settingStr ("rng" + juce::String (i + 1), ""); auto t = juce::StringArray::fromTokens (r, ",", "");
        ranges[i] = {}; if (t.size() == 3) { ranges[i].lo = t[0].getDoubleValue(); ranges[i].hi = t[1].getDoubleValue(); ranges[i].c = juce::Colour::fromString (t[2]); ranges[i].valid = ranges[i].hi > ranges[i].lo; }
    }
    colMode = TitMbProcessor::settingInt ("colmode", 0);
    if (selected >= 0) panel.setAccent (bandColour (selected));
    repaint();
}

juce::Colour TitMbEditor::bandColour (int s) const
{
    if (colMode == 1) { const double c = std::sqrt (lo (s) * hi (s)); for (auto& r : ranges) if (r.valid && c >= r.lo && c <= r.hi) return r.c; }
    return slotCol[juce::jlimit (0, kMaxUserBands - 1, s)];
}

// ---- geometria
juce::Rectangle<float> TitMbEditor::dispArea() const { return juce::Rectangle<float> (6.f, 44.f, (float) getWidth() - 12.f, (float) getHeight() - 44.f - 66.f); }
float TitMbEditor::freqToX (double f) const { auto d = dispArea(); f = juce::jlimit (20.0, 20000.0, f); return d.getX() + d.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0)); }
double TitMbEditor::xToFreq (float x) const { auto d = dispArea(); const double t = juce::jlimit (0.0, 1.0, (double) ((x - d.getX()) / d.getWidth())); return 20.0 * std::pow (1000.0, t); }
float TitMbEditor::zeroY() const { auto d = dispArea(); return d.getY() + 0.31f * d.getHeight(); }
float TitMbEditor::gainToYRaw (double g) const { auto d = dispArea(); return zeroY() - (float) (g / gScale) * 0.28f * d.getHeight(); }
float TitMbEditor::gainToY (double g) const { auto d = dispArea(); const double gg = juce::jlimit (-gScale, gScale, g); return zeroY() - (float) (gg / gScale) * 0.28f * d.getHeight(); }
float TitMbEditor::dbToY (double db) const { auto d = dispArea(); return d.getY() + d.getHeight() * (0.02f + 0.96f * (float) juce::jlimit (0.0, 1.0, -db / 100.0)); }
std::vector<int> TitMbEditor::activeSlots() const { std::vector<int> v; for (int s = 0; s < kMaxUserBands; ++s) if (on (s)) v.push_back (s); return v; }
int TitMbEditor::slotAt (float x) const
{
    for (int s : activeSlots()) if (x >= freqToX (lo (s)) && x <= freqToX (hi (s))) return s;
    return -1;
}

// ---- crear / borrar / elegir
static void resetSlot (TitMbProcessor& proc, int s)
{
    for (auto* n : kSlotParams) if (auto* p = proc.apvts.getParameter (bandId (s, n))) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
}
void TitMbEditor::createBandAt (double f)
{
    int s = -1; for (int i = 0; i < kMaxUserBands; ++i) if (! on (i)) { s = i; break; }
    if (s < 0) return;
    double prevHi = 20.0, nextLo = 20000.0;
    for (int o : activeSlots()) { if (hi (o) <= f) prevHi = std::max (prevHi, hi (o)); if (lo (o) >= f) nextLo = std::min (nextLo, lo (o)); }
    const double l = std::max (prevHi, f / 2.0), h = std::min (nextLo, f * 2.0);
    if (h / l < 1.19) return;      // hueco demasiado pequeno (menos de 1/4 de octava)
    proc.pushUndo(); resetSlot (proc, s);
    proc.setParam (bandId (s, "lo"), (float) l); proc.setParam (bandId (s, "hi"), (float) h); proc.setParam (bandId (s, "on"), 1.f);
    selectBand (s);
}
void TitMbEditor::deleteMulti() { proc.pushUndo(); for (int o = 0; o < kMaxUserBands; ++o) if (multi[o]) resetSlot (proc, o); clearMulti(); selectBand (-1); }
void TitMbEditor::deleteBand (int s) { proc.pushUndo(); resetSlot (proc, s); if (selected == s) selectBand (-1); }
void TitMbEditor::selectBand (int s)
{
    selected = s;
    if (s >= 0) { panel.bind (s); panel.setAccent (bandColour (s)); layoutPanel(); }
    repaint();
}
void TitMbEditor::layoutPanel()
{
    auto d = dispArea(); const int h = panel.wantedHeight(); const int w = (int) juce::jmin (650.f, d.getWidth() - 12.f);
    int x = (int) d.getX() + 6;
    if (selected >= 0) x = (int) juce::jlimit (d.getX() + 6.f, d.getRight() - (float) w - 6.f, 0.5f * (freqToX (lo (selected)) + freqToX (hi (selected))) - 0.5f * (float) w);
    const int y = (int) (d.getBottom() - (float) h * panelAnim - 4.f);
    panel.setBounds (x, y, w, h);
}

void TitMbEditor::showBandMenu (int s)
{
    juce::PopupMenu m;
    m.addItem (1, tr ("Eliminar banda", "Delete band")); m.addItem (2, tr ("Bypass de la banda", "Bypass band"), true, proc.getParam (bandId (s, "byp")) > 0.5f);
    m.addItem (3, "Solo", true, proc.getParam (bandId (s, "solo")) > 0.5f); m.addItem (4, "Mute", true, proc.getParam (bandId (s, "mute")) > 0.5f);
    m.addItem (5, tr ("Restablecer controles", "Reset controls"));
    m.showMenuAsync ({}, [this, s] (int r) {
        if (r == 1) deleteBand (s);
        else if (r >= 2 && r <= 4) { static const char* n[3] = { "byp", "solo", "mute" }; proc.pushUndo(); proc.setParam (bandId (s, n[r - 2]), proc.getParam (bandId (s, n[r - 2])) > 0.5f ? 0.f : 1.f); }
        else if (r == 5) { proc.pushUndo(); const float l = proc.getParam (bandId (s, "lo")), h = proc.getParam (bandId (s, "hi")); resetSlot (proc, s); proc.setParam (bandId (s, "lo"), l); proc.setParam (bandId (s, "hi"), h); proc.setParam (bandId (s, "on"), 1.f); }
    });
}

// ---- menus
void TitMbEditor::showPresetMenu()
{
    juce::PopupMenu m; auto list = proc.listPresets();
    for (int i = 0; i < list.size(); ++i) m.addItem (1 + i, list[i], true, list[i] == presetName);
    m.addSeparator(); m.addItem (900, tr ("Guardar como...", "Save as...")); m.addItem (901, tr ("Nuevo (sin bandas)", "New (no bands)"));
    m.showMenuAsync ({}, [this, list] (int r) {
        if (r >= 1 && r <= list.size()) { proc.pushUndo(); if (proc.loadPreset (list[r - 1])) presetName = list[r - 1]; }
        else if (r == 901) { proc.pushUndo(); for (int s = 0; s < kMaxUserBands; ++s) resetSlot (proc, s); presetName = {}; selectBand (-1); }
        else if (r == 900)
        {
            auto* w = new juce::AlertWindow (tr ("Guardar preset", "Save preset"), tr ("Nombre del preset:", "Preset name:"), juce::MessageBoxIconType::NoIcon);
            w->addTextEditor ("n", presetName); w->addButton (tr ("Guardar", "Save"), 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton (tr ("Cancelar", "Cancel"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
            juce::Component::SafePointer<TitMbEditor> sp (this);
            w->enterModalState (true, juce::ModalCallbackFunction::create ([sp, w] (int res) { if (res == 1 && sp != nullptr) { auto n = w->getTextEditorContents ("n").trim(); if (sp->proc.savePreset (n)) sp->presetName = n; } }), true);
        }
    });
}
void TitMbEditor::showCopyMenu()
{
    juce::PopupMenu m; m.addItem (1, tr ("Copiar ", "Copy ") + (proc.currentAB() == 0 ? tr ("A a B", "A to B") : tr ("B a A", "B to A"))); m.addItem (2, tr ("Copiar al portapapeles (otra instancia)", "Copy to clipboard (other instance)")); m.addItem (3, tr ("Pegar del portapapeles", "Paste from clipboard"));
    m.showMenuAsync ({}, [this] (int r) { if (r == 1) proc.copyToOther(); else if (r == 2) proc.copyToClipboard(); else if (r == 3) proc.pasteFromClipboard(); });
}
void TitMbEditor::showSettings()
{
    juce::PopupMenu m; const int bgv = TitMbProcessor::settingInt ("background", 1);
    { juce::PopupMenu s; s.addItem (1, tr ("v1 (clasico)", "v1 (classic)"), true, bgv == 1); s.addItem (2, "v2 (neon)", true, bgv == 2); m.addSubMenu (tr ("Fondo", "Background"), s); }
    { juce::PopupMenu s; s.addItem (40, tr ("Barritas (RTA)", "Bars (RTA)"), true, ! fftMode); s.addItem (41, tr ("FFT (curva)", "FFT (curve)"), true, fftMode); m.addSubMenu (tr ("Analizador", "Analyzer"), s); }
    {   juce::PopupMenu s; s.addItem (10, tr ("Por orden de creacion", "By creation order"), true, colMode == 0); s.addItem (11, tr ("Por rango de frecuencia", "By frequency range"), true, colMode == 1);
        s.addItem (12, tr ("Elegir colores y rangos...", "Choose colours and ranges...")); s.addItem (13, tr ("Restablecer colores", "Reset colours")); m.addSubMenu (tr ("Colores de las bandas", "Band colours"), s); }
    { juce::PopupMenu s; const int as = TitMbProcessor::settingInt ("autoscale", 0); s.addItem (30, tr ("Fija (por defecto)", "Fixed (default)"), true, as == 0); s.addItem (31, tr ("Crece sola al arrastrar", "Grows by itself when dragging"), true, as == 1); m.addSubMenu (tr ("Escala de dB al subir el rango", "dB scale when raising the range"), s); }
    {   juce::PopupMenu s; const int ag = TitMbProcessor::settingInt ("autogain", 0); s.addItem (20, tr ("Autogain apagado", "Autogain off"), true, ag == 0); s.addItem (21, tr ("Autogain encendido", "Autogain on"), true, ag == 1);
        juce::PopupMenu o; const int curOs = TitMbProcessor::settingInt ("defOs", 0); const juce::String osn[4] = { tr ("Sin sobremuestreo", "No oversampling"), "x2", "x4", "x8" };
        for (int i = 0; i < 4; ++i) o.addItem (50 + i, osn[i] + (i == 0 ? tr ("  (por defecto)", "  (default)") : juce::String()), true, curOs == i);
        s.addSubMenu (tr ("Sobremuestreo", "Oversampling"), o);
        { juce::PopupMenu f; const int curPh = [] { const int v = TitMbProcessor::settingInt ("defPhase", 3); return v == 1 ? 1 : (v == 3 ? 3 : 2); }();   // 0 (la antigua "optimizada") era identica a la minima: se trata como minima
          f.addItem (72, tr ("Minima", "Minimum"), true, curPh == 2); f.addItem (71, tr ("Lineal", "Linear"), true, curPh == 1); f.addItem (75, tr ("Dinamica  (por defecto)", "Dynamic  (default)"), true, curPh == 3);
          s.addSubMenu (tr ("Fase", "Phase"), f); }
        { juce::PopupMenu l; const int curLk = TitMbProcessor::settingInt ("defLook", 0);
          l.addItem (73, tr ("Lookahead apagado", "Lookahead off") + tr ("  (por defecto)", "  (default)"), true, curLk == 0); l.addItem (74, tr ("Lookahead encendido", "Lookahead on"), true, curLk == 1);
          s.addSubMenu (tr ("Lookahead", "Lookahead"), l); }
        juce::PopupMenu p; p.addItem (22, tr ("Usar el preset actual", "Use the current preset") + (presetName.isNotEmpty() ? juce::String (" (") + presetName + ")" : juce::String()), presetName.isNotEmpty());
        p.addItem (23, tr ("Ninguno (arranca sin bandas)", "None (starts with no bands)"), true, TitMbProcessor::settingStr ("startupPreset", "").isEmpty());
        s.addSubMenu (tr ("Preset de arranque", "Startup preset"), p); m.addSubMenu (tr ("Al arrancar (instancias nuevas)", "On startup (new instances)"), s); }
    { juce::PopupMenu s; s.addItem (60, juce::String::fromUTF8 ("Espa\xC3\xB1ol"), true, ! isEn()); s.addItem (61, "English", true, isEn()); m.addSubMenu (tr ("Idioma", "Language"), s); }
    m.showMenuAsync ({}, [this] (int r)
    {
        if (r == 1 || r == 2) { TitMbProcessor::setSettingInt ("background", r); loadBackground(); }
        else if (r == 40 || r == 41) { fftMode = (r == 41); TitMbProcessor::setSettingInt ("analyzerFft", fftMode ? 1 : 0); repaint(); }
        else if (r == 10 || r == 11) { TitMbProcessor::setSettingInt ("colmode", r - 10); reloadColours(); }
        else if (r == 13) { for (int i = 1; i <= 6; ++i) { TitMbProcessor::setSettingStr ("col" + juce::String (i), ""); TitMbProcessor::setSettingStr ("rng" + juce::String (i), ""); } reloadColours(); }
        else if (r == 30 || r == 31) TitMbProcessor::setSettingInt ("autoscale", r - 30);
        else if (r == 20 || r == 21) TitMbProcessor::setSettingInt ("autogain", r - 20);
        else if (r == 60 || r == 61) { TitMbProcessor::setSettingInt ("lang", r - 60); repaint(); }
        else if (r >= 50 && r < 54) TitMbProcessor::setSettingInt ("defOs", r - 50);
        else if (r == 71 || r == 72) TitMbProcessor::setSettingInt ("defPhase", r - 70);
        else if (r == 75) TitMbProcessor::setSettingInt ("defPhase", 3);
        else if (r == 73 || r == 74) TitMbProcessor::setSettingInt ("defLook", r - 73);
        else if (r == 22) TitMbProcessor::setSettingStr ("startupPreset", presetName);
        else if (r == 23) TitMbProcessor::setSettingStr ("startupPreset", "");
        else if (r == 12)
        {
            struct Swatch : public juce::Component, private juce::ChangeListener {
                Swatch (juce::Colour c, std::function<void (juce::Colour)> f) : cb (std::move (f)) { sel.setCurrentColour (c); sel.addChangeListener (this); addAndMakeVisible (sel); setSize (300, 300); }
                ~Swatch() override { sel.removeChangeListener (this); }
                void resized() override { sel.setBounds (getLocalBounds()); }
                void changeListenerCallback (juce::ChangeBroadcaster*) override { cb (sel.getCurrentColour()); }
                juce::ColourSelector sel { juce::ColourSelector::showSliders | juce::ColourSelector::showColourspace }; std::function<void (juce::Colour)> cb; };
            struct Box : public juce::Component {
                Box (TitMbEditor& e) : ed (&e)
                {
                    for (int i = 0; i < kMaxUserBands; ++i)
                    {
                        name[i].setText (tr ("Banda ", "Band ") + juce::String (i + 1) + tr (" (creada ", " (created ") + juce::String (i + 1) + tr ("a)", "th)"), juce::dontSendNotification); addAndMakeVisible (name[i]);
                        sw[i].onClick = [this, i] { pick (i, false); }; addAndMakeVisible (sw[i]);
                        rs[i].onClick = [this, i] { pick (i, true); }; addAndMakeVisible (rs[i]);
                        for (auto* t : { &from[i], &to[i] }) { t->setInputRestrictions (6, "0123456789."); t->onFocusLost = [this, i] { saveRange (i); }; t->onReturnKey = [this, i] { saveRange (i); }; addAndMakeVisible (*t); }
                        hdr.setText (tr ("Color de la banda            Rango: desde (Hz)   hasta (Hz)   color", "Band colour            Range: from (Hz)   to (Hz)   colour"), juce::dontSendNotification); addAndMakeVisible (hdr); load (i);
                    }
                    setSize (560, 40 + 34 * kMaxUserBands);
                }
                void load (int i)
                {
                    sw[i].setColour (juce::TextButton::buttonColourId, ed->slotCol[i]);
                    auto r = TitMbProcessor::settingStr ("rng" + juce::String (i + 1), ""); auto t = juce::StringArray::fromTokens (r, ",", "");
                    from[i].setText (t.size() == 3 ? t[0] : "", false); to[i].setText (t.size() == 3 ? t[1] : "", false); rcol[i] = t.size() == 3 ? juce::Colour::fromString (t[2]) : ed->slotCol[i];
                    rs[i].setColour (juce::TextButton::buttonColourId, rcol[i]);
                }
                void saveRange (int i)
                {
                    const auto a = from[i].getText().trim(), b = to[i].getText().trim();
                    TitMbProcessor::setSettingStr ("rng" + juce::String (i + 1), (a.isNotEmpty() && b.isNotEmpty()) ? a + "," + b + "," + rcol[i].toString() : juce::String());
                    if (ed != nullptr) ed->reloadColours();
                }
                void pick (int i, bool range)
                {
                    auto start = range ? rcol[i] : ed->slotCol[i];
                    auto* sp = new Swatch (start, [this, i, range] (juce::Colour c) {
                        if (range) { rcol[i] = c; rs[i].setColour (juce::TextButton::buttonColourId, c); saveRange (i); }
                        else { TitMbProcessor::setSettingStr ("col" + juce::String (i + 1), c.toString()); sw[i].setColour (juce::TextButton::buttonColourId, c); if (ed != nullptr) ed->reloadColours(); } });
                    juce::CallOutBox::launchAsynchronously (std::unique_ptr<juce::Component> (sp), (range ? rs[i] : sw[i]).getScreenBounds(), nullptr);
                }
                void resized() override
                {
                    hdr.setBounds (10, 6, 540, 24);
                    for (int i = 0; i < kMaxUserBands; ++i) { const int y = 34 + i * 34; name[i].setBounds (10, y, 190, 28); sw[i].setBounds (205, y, 40, 28); from[i].setBounds (270, y, 80, 28); to[i].setBounds (360, y, 80, 28); rs[i].setBounds (450, y, 40, 28); }
                }
                juce::Component::SafePointer<TitMbEditor> ed; juce::Label name[kMaxUserBands], hdr; juce::TextButton sw[kMaxUserBands], rs[kMaxUserBands]; juce::TextEditor from[kMaxUserBands], to[kMaxUserBands]; juce::Colour rcol[kMaxUserBands];
            };
            juce::CallOutBox::launchAsynchronously (std::unique_ptr<juce::Component> (new Box (*this)), bSettings.getScreenBounds(), nullptr);
        }
    });
}

// ---- raton
void TitMbEditor::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus(); drag = NoDrag; dragUndone = false; rubber = false;
    const auto pt = e.position; if (! dispArea().contains (pt)) return;
    if (e.mods.isPopupMenu()) { const int s = slotAt (pt.x); if (s >= 0) { selectBand (s); showBandMenu (s); } return; }
    auto d = dispArea();
    {   // barra del side chain libre: triangulos = longitud, tramo de color = mover; clic en la linea fuera del tramo = el centro salta ahi
        float xl, xh, fy;
        if (freeBar (xl, xh, fy) && std::abs (pt.y - fy) < 11.f && pt.x > d.getX() + 10.f && pt.x < d.getRight() - 30.f)
        {
            dragSlot = selected; takeSnap(); freeX0 = pt.x;
            if (pt.x <= xl - 15.f || pt.x >= xh + 15.f)
            { proc.pushUndo(); dragUndone = true; proc.setParam (bandId (selected, "freef"), (float) juce::jlimit (20.0, 20000.0, xToFreq (pt.x)));
              freeFc0 = proc.getParam (bandId (selected, "freef")); freeBw0 = 1.0 / std::max (0.1, (double) proc.getParam (bandId (selected, "freeq"))); drag = FreeMove; repaint(); return; }
            dragUndone = false; freeFc0 = proc.getParam (bandId (selected, "freef")); freeBw0 = 1.0 / std::max (0.1, (double) proc.getParam (bandId (selected, "freeq")));
            drag = (pt.x < xl + 4.f) ? FreeLo : (pt.x > xh - 4.f) ? FreeHi : FreeMove; return;
        }
    }
    if (e.mods.isShiftDown() || e.mods.isCommandDown())   // varias bandas a la vez: Shift/Ctrl + clic las suma o las quita
    {
        const int s = slotAt (pt.x);
        if (s >= 0) { if (selected >= 0 && ! anyMulti()) multi[selected] = true; multi[s] = ! multi[s]; if (! anyMulti()) multi[s] = true; selected = -1; repaint(); return; }
    }
    if (selected >= 0)     // botones S / M de la banda elegida
    {
        const float x0 = freqToX (lo (selected)) + 4.f;
        juce::Rectangle<float> sR (x0, d.getY() + 6.f, 18.f, 18.f), mR (x0, d.getY() + 28.f, 18.f, 18.f);
        if (sR.contains (pt)) { proc.pushUndo(); proc.setParam (bandId (selected, "solo"), proc.getParam (bandId (selected, "solo")) > 0.5f ? 0.f : 1.f); return; }
        if (mR.contains (pt)) { proc.pushUndo(); proc.setParam (bandId (selected, "mute"), proc.getParam (bandId (selected, "mute")) > 0.5f ? 0.f : 1.f); return; }
    }
    for (int s : activeSlots())   // punto central
    {
        const float cx = freqToX (std::sqrt (lo (s) * hi (s)));
        if (std::hypot (pt.x - cx, pt.y - zeroY()) < 10.f)
        { selectBand (s); takeSnap(); drag = MoveBand; dragSlot = s; dragLo0 = lo (s); dragHi0 = hi (s); dragRange0 = proc.getParam (bandId (s, "range")); dragType0 = (int) proc.getParam (bandId (s, "type")); dragStartY = (int) pt.y; return; }
    }
    { int za = -1, zb = -1; if (zipperAt (pt, za, zb))
    {
        proc.pushUndo();
        if (! pairUnlinked (za, zb))
        {   // al separar se abre un hueco enseguida (8 px a cada lado del cruce), sin tener que arrastrar la banda
            const float x0 = freqToX (hi (za));
            const double fa = std::max (lo (za) * 1.12, xToFreq (x0 - 8.f)), fb = std::min (hi (zb) / 1.12, xToFreq (x0 + 8.f));
            if (fa < fb) { proc.setParam (bandId (za, "hi"), (float) fa); proc.setParam (bandId (zb, "lo"), (float) fb); }
            setPairUnlinked (za, zb, true);
        }
        else setPairUnlinked (za, zb, false);
        repaint(); return;
    } }   // cremallera: separa / une dos bandas pegadas
    for (int s : activeSlots())   // bordes (crossovers) y su pendiente
    {
        const double edges[2] = { lo (s), hi (s) };
        for (int k = 0; k < 2; ++k)
        {
            if (std::abs (pt.x - freqToX (edges[k])) < 6.f)
            {
                selectBand (s);
                takeSnap(); drag = k == 0 ? EdgeLo : EdgeHi; dragSlot = s; dragLo0 = lo (s); dragHi0 = hi (s); dragStartY = (int) pt.y;
                dragSlope = std::abs (pt.y - zeroY()) < 12.f; slope0 = (double) proc.getParam (bandId (s, k == 0 ? "slo" : "shi")); slopeTipOn = dragSlope; repaint(); return;
            }
        }
    }
    {   // curva del rango de una banda: pinchar y arrastrar hacia arriba/abajo cambia el rango
        const int sb = slotAt (pt.x);
        if (sb >= 0)
        {
            const int ty = (int) proc.getParam (bandId (sb, "type")); const double rg = proc.getParam (bandId (sb, "range")) * ((ty == 0 || ty == 2) ? -1.0 : 1.0);
            const double G = std::pow (10.0, rg / 20.0), mg = bandMag (sb, xToFreq (pt.x));
            const float cy = gainToY (20.0 * std::log10 (std::max (1e-4, 1.0 + (G - 1.0) * mg)));
            if (std::abs (pt.y - cy) < 9.f && std::abs (pt.y - zeroY()) > 6.f)
            { selectBand (sb); drag = RangeDrag; dragSlot = sb; dragRange0 = proc.getParam (bandId (sb, "range")); dragType0 = (int) proc.getParam (bandId (sb, "type")); dragStartY = (int) pt.y; dragUndone = false; return; }
        }
    }
    const int s = slotAt (pt.x);
    if (s >= 0) { clearMulti(); selectBand (s); return; }
    clearMulti();
    if (selected >= 0) { selectBand (-1); return; }
    rubber = true; rubberMoved = false; rubberX0 = rubberX1 = pt.x;   // hueco: clic crea banda; arrastrar dibuja un recuadro y selecciona varias
}

double TitMbEditor::bandMag (int s, double f) const
{
    auto lp = [] (double f, double fc, double sl) { const double k = juce::jlimit (24.0, 96.0, sl) / 12.0; return 1.0 / (1.0 + std::pow (f / std::max (fc, 1.0), 2.0 * k)); };
    double m = 1.0;
    if (lo (s) > 20.5)    m *= 1.0 - lp (f, lo (s), (double) proc.getParam (bandId (s, "slo")));
    if (hi (s) < 19990.0) m *= lp (f, hi (s), (double) proc.getParam (bandId (s, "shi")));
    return m;
}

// Cremallera: dos bandas pegadas (borde alto de a = borde bajo de b) se mueven juntas mientras esten "unidas"; la cremallera de arriba las separa (y las vuelve a unir). Se guarda en el estado del plugin.
bool TitMbEditor::pairUnlinked (int a, int b) const { return ("," + proc.apvts.state.getProperty ("unlinked").toString() + ",").contains ("," + juce::String (a) + "-" + juce::String (b) + ","); }
void TitMbEditor::setPairUnlinked (int a, int b, bool u)
{
    juce::StringArray v = juce::StringArray::fromTokens (proc.apvts.state.getProperty ("unlinked").toString(), ",", ""); v.removeEmptyStrings();
    const juce::String key = juce::String (a) + "-" + juce::String (b); v.removeString (key); if (u) v.add (key);
    proc.apvts.state.setProperty ("unlinked", v.joinIntoString (","), nullptr);
}
juce::Rectangle<float> TitMbEditor::zipperRect (int a) const { const auto d = dispArea(); return { freqToX (hi (a)) - 9.f, d.getY() + 4.f, 18.f, 18.f }; }
bool TitMbEditor::zipperAt (juce::Point<float> pt, int& a, int& b) const
{
    for (int x : activeSlots()) for (int y : activeSlots())
        if (x != y && std::abs (hi (x) - lo (y)) < 1.0 && zipperRect (x).expanded (2.f).contains (pt)) { a = x; b = y; return true; }
    return false;
}

// Empuja la cadena de bandas pegadas hacia abajo (downward) o hacia arriba a partir de un borde en 'edge' (siempre con respecto a las posiciones al empezar el arrastre).
void TitMbEditor::pushChain (int sl, double edge, bool touching, bool downward)
{
    double p = edge;
    while (sl >= 0)
    {
        double nlo = snapLo[sl], nhi = snapHi[sl];
        if (downward) { nhi = touching ? p : std::min (snapHi[sl], p); if (! touching && snapHi[sl] <= p) break; nlo = std::min (snapLo[sl], nhi / 1.12); }
        else          { nlo = touching ? p : std::max (snapLo[sl], p); if (! touching && snapLo[sl] >= p) break; nhi = std::max (snapHi[sl], nlo * 1.12); }
        proc.setParam (bandId (sl, "lo"), (float) nlo); proc.setParam (bandId (sl, "hi"), (float) nhi);
        int nb = -1;
        for (int o = 0; o < titmb::kMaxUserBands; ++o) if (snapOn[o] && o != sl)
        {
            if (downward && snapHi[o] <= snapLo[sl] + 1.0 && (nb < 0 || snapHi[o] > snapHi[nb])) nb = o;
            if (! downward && snapLo[o] >= snapHi[sl] - 1.0 && (nb < 0 || snapLo[o] < snapLo[nb])) nb = o;
        }
        if (nb < 0) break;
        touching = (downward ? snapHi[nb] >= snapLo[sl] - 1.0 : snapLo[nb] <= snapHi[sl] + 1.0) && ! (downward ? pairUnlinked (nb, sl) : pairUnlinked (sl, nb));
        p = downward ? nlo : nhi; sl = nb;
    }
}

// numeros de dB: negro y en negrita, con un halo claro para que destaquen sobre cualquier fondo
static void dbText (juce::Graphics& g, const juce::String& s, int x, int y, int w, int h)
{
    g.setFont (juce::FontOptions (12.f, juce::Font::bold));
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    for (int dx = -1; dx <= 1; ++dx) for (int dy = -1; dy <= 1; ++dy) if (dx != 0 || dy != 0) g.drawText (s, x + dx, y + dy, w, h, juce::Justification::centredRight);
    g.setColour (juce::Colours::black); g.drawText (s, x, y, w, h, juce::Justification::centredRight);
}

bool TitMbEditor::freeBar (float& xl, float& xh, float& y) const
{   // barra del side chain libre (abajo del display): extremos = frecuencia baja y alta del filtro
    if (selected < 0 || proc.getParam (bandId (selected, "free")) < 0.5f) return false;
    const double fc = proc.getParam (bandId (selected, "freef")), q = std::max (0.1, (double) proc.getParam (bandId (selected, "freeq"))), h = std::pow (2.0, 0.5 / q);
    xl = freqToX (std::max (20.0, fc / h)); xh = freqToX (std::min (20000.0, fc * h)); { const auto d = dispArea(); const float panelTop = d.getBottom() - (float) panel.wantedHeight() - 4.f; y = panelTop - 28.f; } return true;   // a media altura, sin que lo tape nada
}

void TitMbEditor::takeSnap()
{ for (int o = 0; o < titmb::kMaxUserBands; ++o) { snapOn[o] = proc.getParam (bandId (o, "on")) > 0.5f; snapLo[o] = lo (o); snapHi[o] = hi (o); } }

void TitMbEditor::setEdgeSlope (int slot, bool hiEdge, double idx)
{
    idx = std::round (juce::jlimit (24.0, 96.0, idx) * 10.0) / 10.0; const double f = hiEdge ? hi (slot) : lo (slot);
    proc.setParam (bandId (slot, hiEdge ? "shi" : "slo"), (float) idx);
    for (int o : activeSlots()) if (o != slot) { if (hiEdge && std::abs (lo (o) - f) < 1.0) proc.setParam (bandId (o, "slo"), (float) idx); if (! hiEdge && std::abs (hi (o) - f) < 1.0) proc.setParam (bandId (o, "shi"), (float) idx); }
    slopeTipSlot = slot; slopeTipHi = hiEdge; slopeTipIdx = idx;
}

void TitMbEditor::applyRangeDrag (const juce::MouseEvent& e)
{   // el rango sigue al raton sobre la escala de dB (hacia abajo = mas reduccion en los tipos "down")
            const double sgn0 = (dragType0 == 0 || dragType0 == 2) ? -1.0 : 1.0;
            const double dB = (dragStartY - e.position.y) / (0.28 * dispArea().getHeight()) * gScale;
            const double sg = juce::jlimit (-60.0, 60.0, sgn0 * dragRange0 + dB);   // rango con signo: negativo = reduce, positivo = expande/sube (al cruzar el cero cambia el tipo)
            const bool neg = sg < 0.0, wasNeg = sgn0 < 0.0; const int nt = (neg == wasNeg) ? dragType0 : (dragType0 ^ 3);
            if ((int) proc.getParam (bandId (dragSlot, "type")) != nt) proc.setParam (bandId (dragSlot, "type"), (float) nt);
            const float r = (float) std::abs (sg); proc.setParam (bandId (dragSlot, "range"), r);
            if (TitMbProcessor::settingInt ("autoscale", 0) == 1) { static const double sc[6] = { 3, 6, 12, 18, 24, 36 }; for (double v : sc) if (v >= r) { if (v > gScale) gScale = v; break; } }
            tipText = tr ("Banda ", "Band ") + juce::String (dragSlot + 1) + tr (" Rango ", " Range ") + (sg > 0 ? "+" : "") + juce::String ((float) sg, 2) + " dB"; tipX = freqToX (std::sqrt (lo (dragSlot) * hi (dragSlot)));
}

void TitMbEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (rubber)
    {
        rubberX1 = e.position.x; if (std::abs (rubberX1 - rubberX0) > 5.f) rubberMoved = true;
        if (rubberMoved) { const float a = std::min (rubberX0, rubberX1), b = std::max (rubberX0, rubberX1); clearMulti(); for (int o : activeSlots()) if (freqToX (hi (o)) >= a && freqToX (lo (o)) <= b) multi[o] = true; repaint(); }
        return;
    }
    if (drag == NoDrag || dragSlot < 0) return;
    if (! dragUndone) { proc.pushUndo(); dragUndone = true; }
    if (drag == RangeDrag) { applyRangeDrag (e); layoutPanel(); repaint(); return; }
    if (dragSlope && (drag == EdgeLo || drag == EdgeHi)) { setEdgeSlope (dragSlot, drag == EdgeHi, slope0 + (dragStartY - e.position.y) * 0.4); repaint(); return; }   // al editar la pendiente no se mueve ninguna banda
    if (drag == FreeLo || drag == FreeHi || drag == FreeMove)
    {
        const double h0 = std::pow (2.0, 0.5 * freeBw0); double fc = freeFc0, bw = freeBw0; const double fx = xToFreq (e.position.x);
        if (drag == FreeMove) fc = juce::jlimit (20.0, 20000.0, freeFc0 * std::pow (2.0, (e.position.x - freeX0) / (double) dispArea().getWidth() * std::log2 (1000.0)));
        else if (drag == FreeLo) { const double hi0 = freeFc0 * h0, lo = juce::jlimit (20.0, hi0 / 1.07, fx); fc = std::sqrt (lo * hi0); bw = std::log2 (hi0 / lo); }
        else { const double lo0 = freeFc0 / h0, hi = juce::jlimit (lo0 * 1.07, 20000.0, fx); fc = std::sqrt (lo0 * hi); bw = std::log2 (hi / lo0); }
        bw = juce::jlimit (0.1, 10.0, bw); proc.setParam (bandId (dragSlot, "freef"), (float) fc); proc.setParam (bandId (dragSlot, "freeq"), (float) (1.0 / bw));
        const double h = std::pow (2.0, 0.5 * bw); const bool lowEnd = drag == FreeLo;
        tipText = tr ("Banda ", "Band ") + juce::String (dragSlot + 1) + tr (" Side Chain ", " Side Chain ") + (drag == FreeMove ? tr ("Frecuencia ", "Frequency ") + juce::String (fc, 1) : (lowEnd ? tr ("Frecuencia baja ", "Low Frequency ") + juce::String (fc / h, 1) : tr ("Frecuencia alta ", "High Frequency ") + juce::String (fc * h, 1))) + " Hz";
        tipX = freqToX (lowEnd ? fc / h : fc * h); layoutPanel(); repaint(); return;
    }
    applyDrag (&e, e.position.x, -1.0);
}

void TitMbEditor::applyDrag (const juce::MouseEvent* ep, float x, double forceF)
{   // ep = nullptr cuando la frecuencia viene de teclado (forceF)
    const auto d = dispArea();
    const auto key = [&] (const char* n) { return bandId (dragSlot, n); };
    auto setLoHi = [&] (int sl, double nlo, double nhi) { proc.setParam (bandId (sl, "lo"), (float) nlo); proc.setParam (bandId (sl, "hi"), (float) nhi); };
    // vecinos inmediatos (por la posicion al empezar el arrastre): el de abajo y el de arriba
    int below = -1, above = -1;
    for (int o = 0; o < titmb::kMaxUserBands; ++o) if (snapOn[o] && o != dragSlot)
    { if (snapHi[o] <= dragLo0 + 1.0 && (below < 0 || snapHi[o] > snapHi[below])) below = o; if (snapLo[o] >= dragHi0 - 1.0 && (above < 0 || snapLo[o] < snapLo[above])) above = o; }
    const bool tchBelow = below >= 0 && snapHi[below] >= dragLo0 - 1.0 && ! pairUnlinked (below, dragSlot), tchAbove = above >= 0 && snapLo[above] <= dragHi0 + 1.0 && ! pairUnlinked (dragSlot, above);
    // cuantas bandas hay encadenadas (pegadas) por debajo y por encima: fijan hasta donde se puede empujar
    int nDown = 0, nUp = 0;
    { int sl = below; bool t = tchBelow; while (sl >= 0 && t) { ++nDown; int nb = -1; for (int o = 0; o < titmb::kMaxUserBands; ++o) if (snapOn[o] && o != sl && snapHi[o] <= snapLo[sl] + 1.0 && (nb < 0 || snapHi[o] > snapHi[nb])) nb = o; t = nb >= 0 && snapHi[nb] >= snapLo[sl] - 1.0; sl = nb; } }
    { int sl = above; bool t = tchAbove; while (sl >= 0 && t) { ++nUp; int nb = -1; for (int o = 0; o < titmb::kMaxUserBands; ++o) if (snapOn[o] && o != sl && snapLo[o] >= snapHi[sl] - 1.0 && (nb < 0 || snapLo[o] < snapLo[nb])) nb = o; t = nb >= 0 && snapLo[nb] <= snapHi[sl] + 1.0; sl = nb; } }
    const double minE = 20.0 * std::pow (1.12, nDown), maxE = 20000.0 / std::pow (1.12, nUp);
    if (drag == MoveBand)
    {   // mover la banda entera: empuja a todas las vecinas pegadas y se acorta contra 20 Hz / 20 kHz
        if (! ep) return; const juce::MouseEvent& e = *ep;
        const double oct = (e.position.x - e.getMouseDownPosition().x) / (double) d.getWidth() * std::log2 (1000.0);
        double f = std::pow (2.0, oct);
        {   // iman: al acercarse a una vecina no unida la banda se pega a su borde; si se sigue moviendo el raton se despega y sigue (empujando a la vecina)
            if (below >= 0 && ! tchBelow) { const double lim = snapHi[below]; const float dx = freqToX (dragLo0 * f) - freqToX (lim); if (dx >= 0.f ? dx < 8.f : dx > -10.f) f = lim / dragLo0; }
            if (above >= 0 && ! tchAbove) { const double lim = snapLo[above]; const float dx = freqToX (lim) - freqToX (dragHi0 * f); if (dx >= 0.f ? dx < 8.f : dx > -10.f) f = lim / dragHi0; }
        }
        double nlo = std::max (dragLo0 * f, minE), nhi = std::min (dragHi0 * f, maxE);
        if (nhi < nlo * 1.12) { if (f < 1.0) nhi = nlo * 1.12; else nlo = nhi / 1.12; }
        setLoHi (dragSlot, nlo, nhi);
        pushChain (below, nlo, tchBelow, true); pushChain (above, nhi, tchAbove, false);
        applyRangeDrag (e);
        layoutPanel();
    }
    else if (drag == EdgeLo)
    {
        double f = forceF > 0 ? forceF : xToFreq (x); if (forceF <= 0 && std::abs (freqToX (20.0) - x) < 6.f) f = 20.0;
        f = std::max (minE, std::min (dragHi0 / 1.12, f));
        if (below >= 0 && ! tchBelow) { const double lim = snapHi[below]; const float dx = freqToX (f) - freqToX (lim); if (dx >= 0.f ? dx < 8.f : dx > -10.f) f = lim; }   // iman: se pega al borde de la vecina; si se sigue moviendo se despega
        proc.setParam (key ("lo"), (float) f);
        pushChain (below, f, tchBelow, true);
        tipText = tr ("Banda ", "Band ") + juce::String (dragSlot + 1) + tr (" Cruce bajo ", " Low Crossover ") + juce::String (f, 2) + " Hz"; tipX = freqToX (f);
        layoutPanel();
    }
    else if (drag == EdgeHi)
    {
        double f = forceF > 0 ? forceF : xToFreq (x); if (forceF <= 0 && std::abs (freqToX (20000.0) - x) < 6.f) f = 20000.0;
        f = std::min (maxE, std::max (dragLo0 * 1.12, f));
        if (above >= 0 && ! tchAbove) { const double lim = snapLo[above]; const float dx = freqToX (lim) - freqToX (f); if (dx >= 0.f ? dx < 8.f : dx > -10.f) f = lim; }   // iman: se pega al borde de la vecina; si se sigue moviendo se despega
        proc.setParam (key ("hi"), (float) f);
        pushChain (above, f, tchAbove, false);
        tipText = tr ("Banda ", "Band ") + juce::String (dragSlot + 1) + tr (" Cruce alto ", " High Crossover ") + juce::String (f, 2) + " Hz"; tipX = freqToX (f);
        layoutPanel();
    }
}
void TitMbEditor::askNumber (juce::Rectangle<int> r, const juce::String& init, std::function<void (double)> done)
{
    numBox = std::make_unique<juce::TextEditor>(); auto* t = numBox.get(); addAndMakeVisible (t); t->setBounds (r);
    t->setMultiLine (false); t->setJustification (juce::Justification::centred); t->setFont (juce::FontOptions (13.f, juce::Font::bold));
    t->setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff101014)); t->setColour (juce::TextEditor::textColourId, juce::Colours::white); t->setColour (juce::TextEditor::outlineColourId, kOrange); t->setColour (juce::TextEditor::focusedOutlineColourId, kOrange);
    t->setInputRestrictions (12, "0123456789.,-"); t->setText (init, false); t->selectAll();
    auto fin = [this, done] (bool ok) { if (! numBox) return; const auto txt = numBox->getText().replaceCharacter (',', '.'); juce::MessageManager::callAsync ([this, txt, ok, done] { numBox.reset(); if (ok && txt.containsAnyOf ("0123456789")) done (txt.getDoubleValue()); repaint(); }); };
    t->onReturnKey = [fin] { fin (true); }; t->onEscapeKey = [fin] { fin (false); }; t->onFocusLost = [fin] { fin (true); };
    t->grabKeyboardFocus();
}

void TitMbEditor::mouseDoubleClick (const juce::MouseEvent& e)
{   // doble clic en un crossover: escribir los Hz
    const auto pt = e.position;
    for (int s : activeSlots()) for (int k = 0; k < 2; ++k)
    {
        const double ed = k == 0 ? lo (s) : hi (s);
        if (std::abs (pt.x - freqToX (ed)) < 6.f && std::abs (pt.y - zeroY()) >= 12.f)
        {
            drag = NoDrag; const int sl = s; const bool hiE = k == 1;
            askNumber ({ (int) freqToX (ed) - 40, (int) pt.y - 11, 80, 22 }, juce::String (ed, 2), [this, sl, hiE] (double f)
            {   proc.pushUndo(); takeSnap(); dragSlot = sl; dragLo0 = lo (sl); dragHi0 = hi (sl); drag = hiE ? EdgeHi : EdgeLo; dragSlope = false;
                applyDrag (nullptr, 0.f, juce::jlimit (20.0, 20000.0, f)); drag = NoDrag; dragSlot = -1; layoutPanel(); repaint(); });
            return;
        }
    }
    {   // doble clic en la curva del rango de una banda: escribir los dB (por ejemplo +3 o -2.5)
        const int sb = slotAt (pt.x);
        if (sb >= 0)
        {
            const int ty = (int) proc.getParam (bandId (sb, "type")); const double rg = proc.getParam (bandId (sb, "range")) * ((ty == 0 || ty == 2) ? -1.0 : 1.0);
            const double G = std::pow (10.0, rg / 20.0), mg = bandMag (sb, xToFreq (pt.x));
            const float cy = gainToY (20.0 * std::log10 (std::max (1e-4, 1.0 + (G - 1.0) * mg)));
            if (std::abs (pt.y - cy) < 9.f && std::abs (pt.y - zeroY()) > 6.f)
            {
                drag = NoDrag; selectBand (sb);
                askNumber ({ (int) pt.x - 40, (int) pt.y - 30, 80, 22 }, (rg > 0 ? "+" : "") + juce::String (rg, 2), [this, sb] (double v)
                {   proc.pushUndo(); const int t0 = (int) proc.getParam (bandId (sb, "type")); const bool wasNeg = (t0 == 0 || t0 == 2);
                    const double sg = juce::jlimit (-30.0, 30.0, v); const bool neg = sg < 0.0; const int nt = (neg == wasNeg) ? t0 : (t0 ^ 3);
                    if (nt != t0) proc.setParam (bandId (sb, "type"), (float) nt);
                    proc.setParam (bandId (sb, "range"), (float) std::abs (sg)); layoutPanel(); repaint(); });
            }
        }
    }
}

void TitMbEditor::mouseUp (const juce::MouseEvent& e) { if (dragSlope && (drag == EdgeLo || drag == EdgeHi) && e.getDistanceFromDragStart() < 3)
    {   // clic (sin arrastrar) en el icono de pendiente: escribir los dB/oct
        const int sl = dragSlot; const bool hiE = drag == EdgeHi; const double ed = hiE ? hi (sl) : lo (sl); drag = NoDrag; dragSlope = false; slopeTipOn = false; tipText = {};
        askNumber ({ (int) freqToX (ed) - 40, (int) zeroY() - 40, 80, 22 }, juce::String ((double) proc.getParam (bandId (sl, hiE ? "shi" : "slo")), 1), [this, sl, hiE] (double v) { proc.pushUndo(); setEdgeSlope (sl, hiE, v); repaint(); });
        repaint(); return; }
  if ((drag == EdgeLo || drag == EdgeHi || drag == MoveBand) && dragSlot >= 0 && e.getDistanceFromDragStart() >= 3)
  {   // si al soltar el borde ha quedado pegado al de una vecina (iman), vuelven a estar unidas
      for (int o : activeSlots()) if (o != dragSlot)
      {   if (std::abs (hi (o) - lo (dragSlot)) < 1.0 && pairUnlinked (o, dragSlot)) setPairUnlinked (o, dragSlot, false);
          if (std::abs (hi (dragSlot) - lo (o)) < 1.0 && pairUnlinked (dragSlot, o)) setPairUnlinked (dragSlot, o, false); }
  }
  if (rubber) { rubber = false; if (! rubberMoved) createBandAt (xToFreq (rubberX0)); repaint(); return; } tipText = {}; drag = NoDrag; dragSlope = false; slopeTipOn = false; hoverSlot = -1; repaint(); }
void TitMbEditor::mouseMove (const juce::MouseEvent& e)
{
    auto cur = juce::MouseCursor::NormalCursor; const auto pt = e.position;
    { int hs = -1; bool hh = false; for (int s : activeSlots()) for (int k = 0; k < 2; ++k) { const double ed = k == 0 ? lo (s) : hi (s); if (std::abs (pt.x - freqToX (ed)) < 8.f) { hs = s; hh = k == 1; } }
      const bool tip = hs >= 0 && std::abs (pt.y - zeroY()) < 12.f;
      if (hs != hoverSlot || hh != hoverHi || tip != slopeTipOn) { hoverSlot = hs; hoverHi = hh; if (drag == NoDrag) { slopeTipOn = tip; if (tip) { slopeTipSlot = hs; slopeTipHi = hh; slopeTipIdx = (double) proc.getParam (bandId (hs, hh ? "shi" : "slo")); } } repaint(); } }
    for (int s : activeSlots())
    {
        if (std::hypot (pt.x - freqToX (std::sqrt (lo (s) * hi (s))), pt.y - zeroY()) < 10.f) { cur = juce::MouseCursor::DraggingHandCursor; break; }
        for (double ed : { lo (s), hi (s) }) if (std::abs (pt.x - freqToX (ed)) < 6.f) cur = juce::MouseCursor::LeftRightResizeCursor;
    }
    setMouseCursor (cur);
}
bool TitMbEditor::keyPressed (const juce::KeyPress& k)
{
    if ((k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) && anyMulti()) { deleteMulti(); return true; }
    if ((k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) && selected >= 0) { deleteBand (selected); return true; }
    if (k == juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0)) { clearMulti(); for (int o : activeSlots()) multi[o] = true; selected = -1; repaint(); return true; }
    if (k == juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0)) { proc.undo(); return true; }
    if (k == juce::KeyPress ('y', juce::ModifierKeys::commandModifier, 0)) { proc.redo(); return true; }
    return false;
}

// ---- temporizador: lee el analizador y refresca la interfaz
void TitMbEditor::timerCallback()
{
    const double sr = proc.sampleRate.load();
    if (sr != specSr) { specSr = sr; specPre.prepare (sr); specPost.prepare (sr); specSc.prepare (sr); }
    auto pull = [this] (juce::AbstractFifo& f, std::vector<float>& bl, std::vector<float>& br, titspec::StereoSpectrum& sp) {
        // si el host manda audio mas rapido que en tiempo real (p. ej. PluginDoctor), no procesar el atraso: solo lo ultimo (~3 ticks); si no, el temporizador bloquea la interfaz
        const int maxKeep = juce::jmax (1024, (int) (specSr / 10.0)); const int skip = juce::jmax (0, f.getNumReady() - maxKeep); if (skip > 0) f.finishedRead (skip);
        int s1, z1, s2, z2; f.prepareToRead (f.getNumReady(), s1, z1, s2, z2);
        for (int i = 0; i < z1; ++i) sp.push (bl[(size_t) (s1 + i)], br[(size_t) (s1 + i)]); for (int i = 0; i < z2; ++i) sp.push (bl[(size_t) (s2 + i)], br[(size_t) (s2 + i)]); f.finishedRead (z1 + z2); };
    const int dbgT = TitMbProcessor::settingInt ("dbgTest", 0);   // PRUEBA: 32 sin analizador, 64 sin textos/botones, 128 sin redibujar
    if ((dbgT & 32) == 0) {
    pull (proc.preFifo, proc.preBuf, proc.preBufR, specPre); pull (proc.postFifo, proc.postBuf, proc.postBufR, specPost);
    if (scView) { pull (proc.scFifo, proc.scBuf, proc.scBufR, specSc); specSc.update (17.f / 30.f); }
    else { int s1, z1, s2, z2; proc.scFifo.prepareToRead (proc.scFifo.getNumReady(), s1, z1, s2, z2); proc.scFifo.finishedRead (z1 + z2); }
    // misma caida que TIT METER con Release 1000 ms (17 dB/s)
    if (analyzerMode == 1 || analyzerMode == 3) specPre.update (17.f / 30.f);
    if (analyzerMode == 2 || analyzerMode == 3) specPost.update (17.f / 30.f);
    }
    for (int s = 0; s < kMaxUserBands; ++s) grSmooth[s] += 0.35f * (proc.grDb[s].load() - grSmooth[s]);
    if (selected >= 0 && ! on (selected)) selectBand (-1);
    for (int o = 0; o < kMaxUserBands; ++o) if (multi[o] && ! on (o)) multi[o] = false;
    const float target = selected >= 0 ? 1.f : 0.f; const float old = panelAnim; panelAnim += (target - panelAnim) * 0.35f; if (std::abs (target - panelAnim) < 0.01f) panelAnim = target;
    if (panelAnim != old) layoutPanel();
    panel.setVisible (panelAnim > 0.01f); if (panel.isVisible() && selected >= 0) panel.refresh();
    if ((dbgT & 64) == 0) {
    bSettings.setButtonText (tr ("Ajustes", "Settings")); lOut.setText (tr ("Salida", "Output"), juce::dontSendNotification);
    bAB.setButtonText (proc.currentAB() == 0 ? "A" : "B"); bUndo.setEnabled (proc.canUndo()); bRedo.setEnabled (proc.canRedo());
    bPreset.setButtonText (presetName.isNotEmpty() ? presetName : "Preset"); { juce::Font f (juce::FontOptions (13.f)); bPreset.setSize (juce::jlimit (50, 150, juce::GlyphArrangement::getStringWidthInt (f, bPreset.getButtonText()) + 18), 26); }
    bScView.setButtonText (scView ? tr ("SC externo: Si", "Ext SC: On") : tr ("SC externo: No", "Ext SC: Off")); bScView.setTooltip (tr ("Muestra en el analizador la senal del sidechain externo (azul) junto a la entrada, para ver las colisiones", "Shows the external sidechain signal (blue) in the analyzer next to the input, to see collisions"));
    static const char* an[4] = { "Off", "Pre", "Post", "Pre+Post" }; bAnalyzer.setButtonText (tr ("Analizador: ", "Analyzer: ") + an[analyzerMode]);
    { const juce::String os[4] = { tr ("Sobremuestreo: no", "Oversampling: off"), tr ("Sobremuestreo x2", "Oversampling x2"), tr ("Sobremuestreo x4", "Oversampling x4"), tr ("Sobremuestreo x8", "Oversampling x8") }; bOs.setButtonText (os[juce::jlimit (0, 3, (int) proc.getParam ("os"))]); }
    { const int ph = (int) proc.getParam ("phase"); bPhase.setButtonText (ph == 1 ? tr ("Fase: lineal", "Phase: linear") : (ph == 3 ? tr ("Fase: dinamica", "Phase: dynamic") : tr ("Fase: minima", "Phase: minimum"))); }
    bSlope.setButtonText (tr ("Pendiente ", "Slope ") + juce::String ((double) proc.getParam ("slope"), 1) + " dB/oct");
    bScale.setButtonText (juce::String ((int) gScale) + " dB");
    }
    bLook.setToggleState (proc.getParam ("lookon") > 0.5f, juce::dontSendNotification); bAuto.setToggleState (proc.getParam ("autogain") > 0.5f, juce::dontSendNotification);
    if (! sWet.isMouseButtonDown()) sWet.setValue (proc.getParam ("drywet"), juce::dontSendNotification);
    if (! sOut.isMouseButtonDown()) sOut.setValue (proc.getParam ("outgain"), juce::dontSendNotification);
    if ((dbgT & 128) == 0) repaint (dispArea().toNearestInt());
}

void TitMbEditor::resized()
{
    const int w = getWidth(), h = getHeight();
    bAB.setBounds (10, 8, 36, 26); bCopy.setBounds (50, 8, 58, 26); bUndo.setBounds (114, 8, 30, 26); bRedo.setBounds (148, 8, 30, 26);
    { juce::Font f (juce::FontOptions (13.f)); const int pw = juce::jlimit (50, 150, juce::GlyphArrangement::getStringWidthInt (f, bPreset.getButtonText()) + 18); bPreset.setBounds (182, 8, pw, 26); } bSettings.setBounds (w - 90, 8, 80, 26);
    const int fy1 = h - 62, fy2 = h - 32;   // dos filas: botones arriba, Dry/Wet y Salida abajo (nada se solapa)
    int x = 10; auto put = [&] (juce::Component& b, int wd) { b.setBounds (x, fy1, wd, 26); x += wd + 6; };
    put (bAnalyzer, 160); put (bLook, 100); put (bSlope, 170); put (bAuto, 90); put (bPhase, 150); put (bOs, 170); put (bScView, 110);
    bScale.setBounds (bSettings.getX() - 68, bSettings.getY(), 62, bSettings.getHeight());   // en la barra de arriba, a la izquierda de ajustes: ya no tapa el boton S de las bandas agudas
    lWet.setBounds (10, fy2, 70, 26); sWet.setBounds (84, fy2, 220, 26); lOut.setBounds (330, fy2, 60, 26); sOut.setBounds (394, fy2, 200, 26);
    layoutPanel();
}

// ---- dibujo
void TitMbEditor::drawAnalyzer (juce::Graphics& g, const juce::Rectangle<float>& d)
{
    auto draw = [&] (titspec::StereoSpectrum& sp, juce::Colour c, bool fill) {
        const int nb = sp.numBars(); if (nb < 2) return;
        if (! fftMode)
        {
            std::vector<float> dsm = sp.smooth(); titspec::toneSkirt (dsm);   // solo dibujo: tono puro aislado con la caida de la referencia
            for (int b = 0; b < nb; ++b)
            {
                const float x0 = std::round (freqToX (sp.edges()[(size_t) b])), x1 = std::round (freqToX (sp.edges()[(size_t) b + 1])); if (x1 <= x0 + 1.f) continue;
                const float y = std::round (dbToY (dsm[(size_t) b])); g.setColour (c.withAlpha (fill ? 0.35f : 0.55f));
                if (fill) g.fillRect (x0, y, x1 - x0 - 1.f, d.getBottom() - y); else g.fillRect (x0, y, x1 - x0 - 1.f, 1.f);
            }
        }
        else
        {
            juce::Path p; bool first = true;
            for (int b = 0; b < nb; ++b) { const float x = freqToX (std::sqrt (sp.edges()[(size_t) b] * sp.edges()[(size_t) b + 1])), y = dbToY (sp.smooth()[(size_t) b]); if (first) { p.startNewSubPath (x, y); first = false; } else p.lineTo (x, y); }
            if (fill) { juce::Path f (p); f.lineTo (freqToX (20000.0), d.getBottom()); f.lineTo (freqToX (20.0), d.getBottom()); f.closeSubPath(); g.setColour (c.withAlpha (0.28f)); g.fillPath (f); }
            g.setColour (c.withAlpha (fill ? 0.8f : 0.6f)); g.strokePath (p, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved));
        }
    };
    if (analyzerMode == 1 || analyzerMode == 3) draw (specPre, juce::Colour (0xffb0b0c0), analyzerMode == 1);
    if (analyzerMode == 2 || analyzerMode == 3) draw (specPost, juce::Colour (0xffff4fc3), true);
    if (scView && proc.extScActive.load()) draw (specSc, juce::Colour (0xff4fc3ff), false);   // sidechain externo (azul)
}

void TitMbEditor::paint (juce::Graphics& g)
{
    const int W = getWidth(), H = getHeight();
    if (bg.isValid()) { const float s = juce::jmax ((float) W / (float) bg.getWidth(), (float) H / (float) bg.getHeight()); const int w = (int) (bg.getWidth() * s), h = (int) (bg.getHeight() * s);
        g.drawImage (bg, (W - w) / 2, (H - h) / 2, w, h, 0, 0, bg.getWidth(), bg.getHeight()); }
    else g.fillAll (juce::Colour (0xff101014));
    g.setColour (juce::Colour (0x1c000000)); g.fillAll();
    const auto d = dispArea(); g.setColour (juce::Colour (0x38000000)); g.fillRect (d);

    // rejilla
    g.setFont (juce::FontOptions (11.f));
    for (double f : { 20., 30., 40., 50., 60., 70., 80., 90., 100., 200., 300., 400., 500., 600., 700., 800., 900., 1000., 2000., 3000., 4000., 5000., 6000., 7000., 8000., 9000., 10000., 20000. })
    { const float x = freqToX (f); g.setColour (juce::Colour (f == 100. || f == 1000. || f == 10000. ? 0x30ffffff : 0x14ffffff)); g.drawVerticalLine ((int) x, d.getY(), d.getBottom()); }
    for (double f : { 50., 100., 200., 500., 1000., 2000., 5000., 10000., 20000. })
    { const juce::String t = f >= 1000 ? juce::String (f / 1000.0, 0) + "k" : juce::String ((int) f); const int cx = (int) freqToX (f);
      g.setColour (juce::Colour (0xb0000000)); g.fillRoundedRectangle ((float) cx - 16.f, d.getBottom() - 19.f, 32.f, 16.f, 4.f);
      g.setColour (juce::Colours::white); g.setFont (juce::FontOptions (12.f, juce::Font::bold)); g.drawText (t, cx - 20, (int) d.getBottom() - 19, 40, 16, juce::Justification::centred); }
    for (int i = -3; i <= 3; ++i)   // 3 pasos por lado: con +/-3 dB las lineas caen en 1, 2 y 3 dB exactos (y en cualquier otra escala tambien salen enteros)
    { const double v = i * gScale / 3.0; const float y = gainToY (v); g.setColour (juce::Colour (0x18ffffff)); g.drawHorizontalLine ((int) y, d.getX(), d.getRight());
      dbText (g, (v > 0 ? "+" : "") + juce::String ((int) std::lround (v)), (int) d.getRight() - 90, (int) y - 7, 32, 14); }
    for (int db = 0; db >= -100; db -= 10) dbText (g, juce::String (db), (int) d.getX() + 2, (int) dbToY (db) - 7, 30, 14);

    drawAnalyzer (g, d);

    // bandas
    const float zy = zeroY();
    for (int s : activeSlots())
    {
        const auto col = bandColour (s); const bool sel = (s == selected) || multi[s];
        const bool dim = proc.getParam (bandId (s, "mute")) > 0.5f || proc.getParam (bandId (s, "byp")) > 0.5f;
        const float x0 = freqToX (lo (s)), x1 = freqToX (hi (s)); if (x1 <= x0) continue; const float a = dim ? 0.5f : 1.f;
        g.setGradientFill (juce::ColourGradient (col.withAlpha ((sel ? 0.32f : 0.22f) * a), 0.f, d.getY(), col.withAlpha (0.05f * a), 0.f, d.getBottom(), false)); g.fillRect (x0, d.getY(), x1 - x0, d.getHeight());
        g.setColour (col.withAlpha ((sel ? 0.8f : 0.5f) * a)); if (lo (s) > 20.5) g.drawVerticalLine ((int) x0, d.getY(), d.getBottom()); if (hi (s) < 19990.0) g.drawVerticalLine ((int) x1, d.getY(), d.getBottom());
        // curvas de la banda: el rango posible (suave, siempre visible) y la reduccion / subida en tiempo real (meseta con los flancos del crossover)
        {
            auto curve = [&] (double gdb, float fillA, float lineA, float thick)
            {
                const double G = std::pow (10.0, gdb / 20.0); juce::Path line, fill; bool any = false; float xb = 0.f; const int N = 220;
                for (int i = 0; i <= N; ++i)
                {
                    const float x = d.getX() + d.getWidth() * (float) i / N; const double mg = bandMag (s, xToFreq (x));
                    const float y = gainToYRaw (20.0 * std::log10 (std::max (1e-4, 1.0 + (G - 1.0) * mg)));
                    if (! any) { line.startNewSubPath (x, y); fill.startNewSubPath (x, zy); fill.lineTo (x, y); any = true; } else { line.lineTo (x, y); fill.lineTo (x, y); }
                    xb = x;
                }
                fill.lineTo (xb, zy); fill.closeSubPath();
                g.saveState(); g.reduceClipRegion (d.toNearestInt()); g.setColour (col.withAlpha (fillA * a)); g.fillPath (fill); g.setColour (col.withAlpha (lineA * a)); g.strokePath (line, juce::PathStrokeType (thick)); g.restoreState();
            };
            const int ty = (int) proc.getParam (bandId (s, "type")); const double rg = proc.getParam (bandId (s, "range")) * ((ty == 0 || ty == 2) ? -1.0 : 1.0);
            curve (rg, sel ? 0.20f : 0.13f, sel ? 0.75f : 0.5f, 1.2f);
            curve (grSmooth[s], 0.38f, 0.95f, 1.6f);
        }
    }
    { float xl, xh, fy; if (freeBar (xl, xh, fy))
      {   // linea gris a lo ancho, tramo de color entre dos triangulos
        const auto col = bandColour (selected);
        g.setColour (juce::Colour (0xaa707078)); g.drawLine (d.getX() + 18.f, fy, d.getRight() - 40.f, fy, 1.5f);
        g.setColour (col); g.drawLine (xl, fy, xh, fy, 3.f);
        juce::Path l, r; l.addTriangle (xl - 12.f, fy + 8.f, xl + 3.f, fy + 8.f, xl + 3.f, fy - 8.f); r.addTriangle (xh + 12.f, fy + 8.f, xh - 3.f, fy + 8.f, xh - 3.f, fy - 8.f);
        g.setColour (juce::Colour (0xffb8b8c0)); g.fillPath (l); g.fillPath (r); g.setColour (col.brighter (0.3f)); g.strokePath (l, juce::PathStrokeType (1.2f)); g.strokePath (r, juce::PathStrokeType (1.2f)); } }
    if (rubber && rubberMoved) { const float a = std::min (rubberX0, rubberX1), b = std::max (rubberX0, rubberX1); g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillRect (a, d.getY(), b - a, d.getHeight()); g.setColour (juce::Colours::white.withAlpha (0.45f)); g.drawRect (a, d.getY(), b - a, d.getHeight(), 1.f); }
    g.setColour (kOrange); g.drawHorizontalLine ((int) zy, d.getX(), d.getRight());
    {   // curva amarilla: respuesta total (suma de las campanas de cada banda)
        juce::Path tot; const int N = 160; bool any = false;
        for (int i = 0; i <= N; ++i)
        {
            const float x = d.getX() + d.getWidth() * (float) i / N; const double f = xToFreq (x); float y = zy;
            double amp = 1.0; for (int s : activeSlots()) amp += (std::pow (10.0, grSmooth[s] / 20.0) - 1.0) * bandMag (s, f);
            y = gainToY (20.0 * std::log10 (std::max (1e-4, amp)));
            if (! any) { tot.startNewSubPath (x, y); any = true; } else tot.lineTo (x, y);
        }
        g.setColour (juce::Colour (0xffffb830)); g.strokePath (tot, juce::PathStrokeType (2.f));
    }
    for (int s : activeSlots())
    {
        const auto col = bandColour (s); const float cx = freqToX (std::sqrt (lo (s) * hi (s)));
        g.setColour (col); g.fillEllipse (cx - 6.f, zy - 6.f, 12.f, 12.f); g.setColour (s == selected ? juce::Colours::white : col.brighter (0.6f)); g.drawEllipse (cx - 6.f, zy - 6.f, 12.f, 12.f, s == selected ? 2.f : 1.f);
        for (int k = 0; k < 2; ++k)
        {
            const double e = k == 0 ? lo (s) : hi (s);
            if (! ((hoverSlot == s && hoverHi == (k == 1)) || (slopeTipOn && slopeTipSlot == s && slopeTipHi == (k == 1)))) continue;
            const float ex = freqToX (e); g.setColour (juce::Colour (0xe0202024)); g.fillRoundedRectangle (ex - 8.f, zy - 8.f, 16.f, 16.f, 4.f); g.setColour (kOrange); g.drawRoundedRectangle (ex - 8.f, zy - 8.f, 16.f, 16.f, 4.f, 1.3f);
            juce::Path ch; ch.startNewSubPath (ex - 4.f, zy + 2.5f); ch.lineTo (ex, zy - 3.f); ch.lineTo (ex + 4.f, zy + 2.5f); g.strokePath (ch, juce::PathStrokeType (1.5f));
        }
    }
    for (int a : activeSlots()) for (int b : activeSlots())
    {   // cremallera de las bandas pegadas (arriba): unidas = dientes cerrados (naranja); separadas = abiertos (gris); un clic las separa / une
        if (a == b || std::abs (hi (a) - lo (b)) >= 1.0) continue;
        const auto r = zipperRect (a); const bool un = pairUnlinked (a, b);
        g.setColour (juce::Colour (0xe0202024)); g.fillRoundedRectangle (r, 4.f);
        g.setColour (un ? juce::Colour (0xff8a8a94) : kOrange); g.drawRoundedRectangle (r, 4.f, 1.f);
        const float cx = r.getCentreX(), gap = un ? 2.8f : 0.f;
        for (int t = 0; t < 4; ++t)
        {   const float y = r.getY() + 3.5f + (float) t * 3.6f;
            g.drawLine (cx - 3.2f - gap, y, cx - gap, y, 1.2f); g.drawLine (cx + gap, y + 1.8f, cx + 3.2f + gap, y + 1.8f, 1.2f); }
    }
    if (tipText.isNotEmpty())
    {
        juce::Rectangle<float> r (tipX + 12.f, zy + 14.f, 190.f, 22.f); if (r.getRight() > d.getRight()) r.setX (tipX - 202.f);
        g.setColour (juce::Colour (0xf0101014)); g.fillRoundedRectangle (r, 4.f); g.setColour (kOrange); g.drawRoundedRectangle (r, 4.f, 1.f); g.setColour (juce::Colours::white); g.drawText (tipText, r.toNearestInt(), juce::Justification::centred);
    }
    if (slopeTipOn && slopeTipSlot >= 0)
    {
        const juce::String slS (slopeTipIdx, 1); const double ed = slopeTipHi ? hi (slopeTipSlot) : lo (slopeTipSlot);
        int nb = -1; for (int o : activeSlots()) if (o != slopeTipSlot && std::abs ((slopeTipHi ? lo (o) : hi (o)) - ed) < 1.0) nb = o;
        const juce::String t = nb >= 0 ? tr ("Banda ", "Band ") + juce::String (std::min (slopeTipSlot, nb) + 1) + "/" + juce::String (std::max (slopeTipSlot, nb) + 1) + tr (" Pendiente ", " Slope ") + slS + " dB/oct"
                                       : tr ("Banda ", "Band ") + juce::String (slopeTipSlot + 1) + (slopeTipHi ? tr (" alta", " High") : tr (" baja", " Low")) + tr (" Pendiente ", " Slope ") + slS + " dB/oct";
        const float ex = freqToX (ed); juce::Rectangle<float> r (ex + 12.f, zy - 40.f, 190.f, 22.f); if (r.getRight() > d.getRight()) r.setX (ex - 202.f);
        g.setColour (juce::Colour (0xf0101014)); g.fillRoundedRectangle (r, 4.f); g.setColour (kOrange); g.drawRoundedRectangle (r, 4.f, 1.f); g.setColour (juce::Colours::white); g.drawText (t, r.toNearestInt(), juce::Justification::centred);
    }
    if (selected >= 0)    // botones S y M
    {
        const float x0 = freqToX (lo (selected)) + 4.f; const bool so = proc.getParam (bandId (selected, "solo")) > 0.5f, mu = proc.getParam (bandId (selected, "mute")) > 0.5f;
        juce::Rectangle<float> sR (x0, d.getY() + 6.f, 18.f, 18.f), mR (x0, d.getY() + 28.f, 18.f, 18.f);
        g.setColour (so ? juce::Colour (0xffffd24a) : juce::Colour (0xaa202028)); g.fillRoundedRectangle (sR, 3.f); g.setColour (so ? juce::Colours::black : juce::Colours::white); g.drawText ("S", sR.toNearestInt(), juce::Justification::centred);
        g.setColour (mu ? juce::Colour (0xffff5a5a) : juce::Colour (0xaa202028)); g.fillRoundedRectangle (mR, 3.f); g.setColour (mu ? juce::Colours::black : juce::Colours::white); g.drawText ("M", mR.toNearestInt(), juce::Justification::centred);
    }
}
