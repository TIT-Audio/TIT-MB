#pragma once
#include "PluginProcessor.h"
#include "TitSpectrum.h"

// Aspecto de los mandos
struct MbLook : public juce::LookAndFeel_V4
{
    juce::Colour accent { 0xffff2fb0 };
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override
    {
        auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.f);
        const float r = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f; auto c = b.getCentre();
        g.setColour (juce::Colour (0xcc1c1c22)); g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
        g.setColour (juce::Colour (0xff55555c)); g.drawEllipse (c.x - r, c.y - r, 2 * r, 2 * r, 1.5f);
        const float ang = a0 + pos * (a1 - a0);
        juce::Path arc; arc.addCentredArc (c.x, c.y, r - 3.f, r - 3.f, 0.f, a0, ang, true);
        g.setColour (accent); g.strokePath (arc, juce::PathStrokeType (3.f));
        g.setColour (juce::Colours::white); g.drawLine (c.x + r * 0.30f * std::sin (ang), c.y - r * 0.30f * std::cos (ang), c.x + r * 0.78f * std::sin (ang), c.y - r * 0.78f * std::cos (ang), 2.f);
    }
};

class TitMbEditor;

// Panel inferior con los controles de la banda seleccionada (se desliza desde abajo)
class ControlPanel : public juce::Component
{
public:
    ControlPanel (TitMbProcessor&, TitMbEditor&);
    ~ControlPanel() override { setLookAndFeel (nullptr); }
    void bind (int slot) { this->slot = slot; refresh(); }
    void refresh();                       // lee los parametros y actualiza los controles
    void setAccent (juce::Colour c) { look.accent = c; repaint(); }
    int wantedHeight() const { return expertOn ? 290 : 214; }
    void paint (juce::Graphics&) override;
    void resized() override;
    bool expertOn = false; std::function<void()> onLayoutChange; std::function<void()> onClose, onDelete;
private:
    struct Knob { juce::Slider s; juce::Label title; };
    juce::String id (const char* n) const { return bandId (slot, n); }
    double relFloor() const;   // release minimo real de la banda (suelo anti-distorsion en graves)
    void setupSlider (juce::Slider& s, const char* param, const juce::String& suffix = {});
    void setupButton (juce::TextButton& b, const juce::String& txt, std::function<void()> cb);
    void setP (const char* n, float v) { proc.setParam (id (n), v); }

    TitMbProcessor& proc; TitMbEditor& ed; int slot = 0; MbLook look;
    juce::Slider thr, range, att, rel, gain, ratio, knee, look_, link, schp, sclp, freef, freeq;
    juce::TextButton bCompress, bExpand, bDown, bUp, bBand, bFree, bInt, bExt, bExpert, bAudition, bAutoRel, bClose, bDelete, bPower, bSt, bL, bR, bM, bS;
    juce::Label lThr, lRange, lAtt, lRel, lGain, lRatio, lKnee, lLook, lLink, lHp, lLp, lFf, lFq;
    bool updating = false;
};

class TitMbEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TitMbEditor (TitMbProcessor&);
    ~TitMbEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void applyDrag (const juce::MouseEvent* ep, float x, double forceF);
    void askNumber (juce::Rectangle<int> r, const juce::String& init, std::function<void (double)> done);
    std::unique_ptr<juce::TextEditor> numBox;
    bool keyPressed (const juce::KeyPress&) override;
    juce::Colour bandColour (int slot) const;
    void reloadColours();
    void showSettings();
    void beginEdit() { proc.pushUndo(); }

private:
    void timerCallback() override;
    void loadBackground();
    // geometria
    juce::Rectangle<float> dispArea() const;
    float freqToX (double f) const; double xToFreq (float x) const;
    float zeroY() const; float gainToY (double g) const;
    float dbToY (double db) const;
    std::vector<int> activeSlots() const;
    double lo (int s) const { return proc.getParam (bandId (s, "lo")); }
    double hi (int s) const { return proc.getParam (bandId (s, "hi")); }
    bool on (int s) const { return proc.getParam (bandId (s, "on")) > 0.5f; }
    int slotAt (float x) const;                   // banda cuya franja contiene x (-1 = hueco)
    void createBandAt (double f);
    void deleteBand (int s); void deleteMulti();
    void selectBand (int s);
    void layoutPanel();
    void showPresetMenu(); void showCopyMenu(); void showBandMenu (int s);
    void drawAnalyzer (juce::Graphics&, const juce::Rectangle<float>&);
    juce::String presetName;

    TitMbProcessor& proc; MbLook look;
    juce::Image bg;
    titspec::StereoSpectrum specPre, specPost, specSc; double specSr = 0;
    bool scView = false;   // ver tambien la senal del sidechain externo en el analizador
    ControlPanel panel;
    juce::TextButton bPreset, bAB, bCopy, bUndo, bRedo, bSettings, bAnalyzer, bLook, bSlope, bAuto, bScale, bPhase, bOs, bScView;
    juce::Slider sWet, sOut; juce::Label lWet, lOut;
    int selected = -1; int analyzerMode = 3;   // 0 off, 1 pre, 2 post, 3 pre+post
    bool fftMode = false; double gScale = 12.0;
    float grSmooth[titmb::kMaxUserBands] = {};
    float panelAnim = 0.f;
    // arrastres
    enum Drag { NoDrag, MoveBand, EdgeLo, EdgeHi, SlopeH, RangeDrag, FreeLo, FreeHi, FreeMove } drag = NoDrag; int dragSlot = -1; double dragLo0 = 0, dragHi0 = 0; float dragRange0 = 0; int dragType0 = 0; bool multi[titmb::kMaxUserBands] = {}; bool rubber = false, rubberMoved = false; float rubberX0 = 0.f, rubberX1 = 0.f; void clearMulti() { for (auto& m : multi) m = false; } bool anyMulti() const { for (bool m : multi) if (m) return true; return false; } int dragStartY = 0; bool dragUndone = false; bool dragSlope = false; double slope0 = 24.0; bool slopeTipOn = false; juce::String tipText; float tipX = 0.f; int hoverSlot = -1; bool hoverHi = false; int slopeTipSlot = -1; bool slopeTipHi = false; double slopeTipIdx = 0; void setEdgeSlope (int slot, bool hiEdge, double idx); void applyRangeDrag (const juce::MouseEvent& e); void takeSnap(); bool freeBar (float& xl, float& xh, float& y) const; double freeFc0 = 1000, freeBw0 = 1; float freeX0 = 0.f; void pushChain (int sl, double edge, bool touching, bool downward); bool pairUnlinked (int a, int b) const; void setPairUnlinked (int a, int b, bool u); bool zipperAt (juce::Point<float> pt, int& a, int& b) const; juce::Rectangle<float> zipperRect (int a) const; float gainToYRaw (double g) const; double snapLo[titmb::kMaxUserBands] = {}, snapHi[titmb::kMaxUserBands] = {}; bool snapOn[titmb::kMaxUserBands] = {}; double bandMag (int s, double f) const;
    // colores
    juce::Colour slotCol[titmb::kMaxUserBands]; int colMode = 0;
    struct Range { double lo = 0, hi = 0; juce::Colour c; bool valid = false; } ranges[6];
    friend class ControlPanel;
};
