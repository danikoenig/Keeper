#include "PluginEditor.h"

using namespace juce;
using namespace KeeperIds;

namespace
{
    const Rectangle<int> headerR { 14, 14, 1212, 44 }, tapeR { 14, 78, 1212, 270 }, padsR { 14, 368, 560, 418 }, soundR { 590, 368, 636, 418 };
}

Colour padColour (int p) { return Colour::fromHSV (std::fmod (0.07f + (float) jlimit (0, 15, p) / 16.0f, 1.0f), 0.62f, 0.97f, 1.0f); }

//==============================================================================
ParamKnob::ParamKnob (KeeperEditor& e, const String& l) : ed (e), label (l)
{
    slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (Slider::NoTextBox, true, 0, 0);
    slider.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    slider.setMouseDragSensitivity (180);
    slider.getProperties().set ("ring", true);
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);
}
void ParamKnob::bind (const String& id)
{
    att.reset();
    param = ed.P (id);
    att = std::make_unique<SliderParameterAttachment> (*param, slider);
    slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    repaint();
}
void ParamKnob::resized() { slider.setBounds ((getWidth() - 46) / 2, 0, 46, 46); }
void ParamKnob::paint (Graphics& g)
{
    g.setFont (ed.lnf.F (10.0f));
    g.setColour (ed.T().textDim);
    g.drawText (label, 0, 48, getWidth(), 12, Justification::centred, false);
    if (param == nullptr) return;
    g.setColour (ed.T().text);
    g.setFont (ed.lnf.F (10.0f, false));
    g.drawText (param->getCurrentValueAsText(), 0, 60, getWidth(), 12, Justification::centred, false);
}

Toggle2::Toggle2 (const String& off, const String& on) : a (on), b (off)
{
    a.onClick = [this] { if (att) att->setValueAsCompleteGesture (1.0f); };
    b.onClick = [this] { if (att) att->setValueAsCompleteGesture (0.0f); };
    addAndMakeVisible (a); addAndMakeVisible (b);
}
void Toggle2::bind (RangedAudioParameter* p)
{
    att = std::make_unique<ParameterAttachment> (*p, [this] (float v)
    {
        a.getProperties().set ("on", v > 0.5f); b.getProperties().set ("on", v <= 0.5f);
        a.repaint(); b.repaint();
    });
    att->sendInitialUpdate();
}
void Toggle2::resized() { const int w = (getWidth() - 3) / 2; a.setBounds (0, 0, w, getHeight()); b.setBounds (w + 3, 0, w, getHeight()); }

void MenuButton::paintButton (Graphics& g, bool over, bool)
{
    auto* l = dynamic_cast<KeeperLook*> (&getLookAndFeel());
    if (l == nullptr) return;
    const auto& T = l->theme();
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (over ? T.btnHover : T.btn);
    g.fillRoundedRectangle (r, jmin (3.0f, T.radius));
    g.setColour (over ? T.acc : T.cardBorder.brighter (0.3f));
    g.drawRoundedRectangle (r, jmin (3.0f, T.radius), 1.0f);
    g.setColour (T.btnText);
    for (int i = -1; i <= 1; ++i) g.fillRect (r.getCentreX() - 7.0f, r.getCentreY() - 1.0f + (float) i * 5.0f, 14.0f, 2.0f);
}

//==============================================================================
double TapeView::perPx() const { return viewSec * jmax (1.0, ed.proc.tape.rate()) / jmax (1, getWidth()); }
double TapeView::left() const
{
    // Am Anfang steht das Band links, erst wenn das Fenster voll ist, laeuft es
    const double r = jmax (1.0, ed.proc.tape.rate()), len = viewSec * r;
    return jmax ((double) ed.proc.tape.begin(), (double) ed.proc.tape.head() - len * 0.98 - back * r);
}

const TapeSlice* TapeView::at (float x) const
{
    const auto p = posOf (x);
    const TapeSlice* hit = nullptr;
    for (auto& s : ed.proc.slices)
        if (p >= s.start && p < s.end && (hit == nullptr || s.manual)) hit = &s;   // eigene Markierungen liegen oben
    return hit;
}

void TapeView::paint (Graphics& g)
{
    const auto& T = ed.T();
    auto r = getLocalBounds().toFloat();
    g.setColour (T.inset);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (T.bgTop.brighter (0.06f));
    g.fillRect (r.withHeight (strip));
    auto& tp = ed.proc.tape;
    const float mid = strip + (r.getHeight() - strip) * 0.5f, half = (r.getHeight() - strip) * 0.46f;

    const bool empty = tp.head() <= tp.begin();
    if (empty)
    {
        g.setColour (T.text);
        g.setFont (ed.lnf.F (15.0f));
        const bool in = ed.proc.hasInput.load();
        g.drawText (in ? "PLAY SOMETHING. EVERY SOUND SHOWS UP HERE." : "CHOOSE A SIDECHAIN INPUT FOR KEEPER IN YOUR DAW",
                    r.withTrimmedTop (strip).withTrimmedBottom (24), Justification::centred, false);
        g.setColour (T.textDim);
        g.setFont (ed.lnf.F (11.0f, false));
        const PluginHostType host;
        const String how = host.isBitwigStudio() ? "Bitwig: click the sidechain icon on the KEEPER device and choose your synth track. Or drop an audio file here."
                         : host.isAbletonLive()  ? "Ableton: open the sidechain section of the KEEPER device and choose your synth track. Or drop an audio file here."
                                                 : "No sound arriving? Choose the sidechain input of KEEPER in your DAW, or drop an audio file here.";
        g.drawText (how,
                    r.withTrimmedTop (strip + 28), Justification::centred, false);
        return;
    }
    // Flaechen der Vorschlaege
    for (auto& s : ed.proc.slices)
    {
        const float x0 = xOf ((double) s.start), x1 = xOf ((double) s.end);
        if (x1 < 0 || x0 > r.getWidth()) continue;
        const bool wait = s.start == ed.proc.waiting;
        const Colour c = s.pad >= 0 ? padColour (s.pad) : (wait ? T.acc : (s.manual ? T.blue : T.textDim));
        g.setColour (c.withAlpha (s.pad >= 0 ? 0.20f : (wait ? 0.18f : (s.start == pressed ? 0.22f : 0.08f))));
        g.fillRect (x0, strip, jmax (1.0f, x1 - x0 - 1.0f), r.getHeight() - strip);
        g.setColour (c.withAlpha (0.9f));
        g.fillRect (x0, s.manual ? 0.0f : strip, 1.5f, r.getHeight());
        if (s.pad >= 0 || wait)
        {
            auto tag = Rectangle<float> (x0, strip, wait ? 40.0f : 22.0f, 16.0f);
            g.fillRect (tag);
            g.setColour (Colours::black);
            g.setFont (ed.lnf.F (11.0f));
            g.drawText (wait ? String ("KEEP") : String (s.pad + 1), tag, Justification::centred, false);
        }
    }
    // Wellenform
    const double l = left(), pp = perPx();
    size_t k = 0;
    const auto& sl = ed.proc.slices;
    for (int x = 0; x < getWidth(); ++x)
    {
        const int64 b0 = (int64) ((l + x * pp) / Tape::blockSize), b1 = jmax (b0 + 1, (int64) ((l + (x + 1) * pp) / Tape::blockSize));
        float pk = 0.0f;
        for (int64 b = b0; b < b1; ++b) pk = jmax (pk, tp.peak (b));
        if (pk <= 0.0f) continue;
        const int64 pos = (int64) (l + x * pp);
        while (k + 1 < sl.size() && sl[k + 1].start <= pos) ++k;
        Colour c = T.wave.withAlpha (0.55f);
        if (k < sl.size() && pos >= sl[k].start && pos < sl[k].end && sl[k].pad >= 0) c = padColour (sl[k].pad);
        g.setColour (c);
        const float h = jmax (0.6f, std::pow (jmin (1.0f, pk), 0.7f) * half);
        g.fillRect ((float) x, mid - h, 1.0f, h * 2.0f);
    }
    if (markA >= 0)
    {
        const float x0 = xOf ((double) jmin (markA, markB)), x1 = xOf ((double) jmax (markA, markB));
        g.setColour (T.blue.withAlpha (0.3f));
        g.fillRect (x0, 0.0f, x1 - x0, r.getHeight());
    }
    g.setColour (T.textDim);
    g.setFont (ed.lnf.F (9.5f));
    g.drawText ("DRAG HERE TO MARK YOUR OWN SLICE", r.withHeight (strip).reduced (8, 0), Justification::centredLeft, false);
    if (back > 0.01) g.drawText ("DOUBLE-CLICK HERE: BACK TO NOW", r.withHeight (strip).reduced (8, 0), Justification::centredRight, false);
    if (back <= 0.01 && ! tp.paused())
    {
        g.setColour (T.acc);
        g.fillRect (xOf ((double) tp.head()), 0.0f, 1.5f, r.getHeight());
    }
}

void TapeView::mouseDown (const MouseEvent& e)
{
    dragging = false;
    if (e.position.y < strip && ! e.mods.isPopupMenu()) { markA = markB = posOf (e.position.x); return; }
    auto* s = at (e.position.x);
    if (s == nullptr) return;
    if (e.mods.isPopupMenu())
    {
        const int64 st = s->start; const bool man = s->manual;
        PopupMenu m; m.setLookAndFeel (&ed.lnf);
        m.addItem (1, "Keep on the next free pad");
        m.addItem (2, "Keep on pad " + String (ed.proc.uiPad + 1) + " (replace)");
        if (man) m.addItem (3, "Remove this mark");
        if (ed.proc.gridOn() && ! man) m.addItem (4, "Bar starts here");
        m.showMenuAsync (PopupMenu::Options(), [safe = Component::SafePointer<TapeView> (this), st] (int r)
        {
            if (safe == nullptr) return;
            auto& p = safe->ed.proc;
            if (r == 1) p.keepSlice (st);
            if (r == 2) p.keepSlice (st, p.uiPad);
            if (r == 3) p.removeManual (st);
            if (r == 4) p.setBarStart (st);
        });
        return;
    }
    pressed = s->start;
    ed.proc.previewOn (pressed);
    previewing = true;
}

void TapeView::mouseDrag (const MouseEvent& e)
{
    if (markA >= 0) { markB = posOf (jlimit (0.0f, (float) getWidth(), e.position.x)); repaint(); return; }
    if (pressed < 0 || dragging || e.getDistanceFromDragStart() < 8) return;
    dragging = true;
    if (previewing) { ed.proc.previewOff(); previewing = false; }
    Image im (Image::ARGB, 90, 30, true);
    {
        Graphics g (im);
        g.setColour (ed.T().acc.withAlpha (0.85f)); g.fillRoundedRectangle (0, 0, 90, 30, 4);
        g.setColour (Colours::black); g.setFont (ed.lnf.F (12.0f)); g.drawText ("SLICE", 0, 0, 90, 30, Justification::centred);
    }
    ed.startDragging ("slice:" + String (pressed), this, ScaledImage (im), true);
}

void TapeView::mouseUp (const MouseEvent&)
{
    if (markA >= 0)
    {
        if (std::abs (markB - markA) > (int64) (perPx() * 4.0)) ed.proc.addManual (markA, markB);
        markA = markB = -1;
    }
    if (previewing) ed.proc.previewOff();
    previewing = false; pressed = -1;
    repaint();
}

void TapeView::mouseDoubleClick (const MouseEvent& e)
{
    if (e.position.y < strip) { back = 0.0; return; }
    if (auto* s = at (e.position.x))
    {
        const int64 st = s->start;
        if (s->pad >= 0) { ed.selectPad (s->pad); return; }   // liegt schon auf einem Pad
        ed.proc.keepSlice (st);
    }
}

void TapeView::zoom (double f, double)
{
    viewSec = jlimit (2.0, jmax (Tape::seconds, ed.proc.tape.length()), viewSec / jmax (0.1, f));
}
void TapeView::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    const double total = (double) (ed.proc.tape.head() - ed.proc.tape.begin()) / jmax (1.0, ed.proc.tape.rate());
    if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
        back += (double) (std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY) * viewSec * 0.5;
    else zoom (std::exp ((double) w.deltaY * 1.2), 0.5);
    back = jlimit (0.0, jmax (0.0, total - viewSec * 0.98), back);
    repaint();
}

//==============================================================================
// Pad 1 (C1) unten links, aufwaerts wie im Drum Rack von Ableton und Bitwig
Rectangle<float> PadGrid::padRect (int p) const
{
    const float gap = 8.0f, w = ((float) getWidth() - 3 * gap) / 4.0f, h = ((float) getHeight() - 3 * gap) / 4.0f;
    return { (float) (p % 4) * (w + gap), (float) (3 - p / 4) * (h + gap), w, h };
}
int PadGrid::padAt (Point<int> q) const { for (int i = 0; i < 16; ++i) if (padRect (i).contains (q.toFloat())) return i; return -1; }

void PadGrid::paint (Graphics& g)
{
    const auto& T = ed.T();
    const int first = ed.proc.keyRange.note();
    for (int i = 0; i < 16; ++i)
    {
        const auto r = padRect (i);
        const auto s = ed.proc.getPad (i);
        const Colour c = padColour (i);
        g.setColour (s != nullptr ? T.inset.interpolatedWith (c, 0.22f + 0.5f * glow[(size_t) i]) : T.inset);
        g.fillRoundedRectangle (r, 5.0f);
        if (s != nullptr)
        {
            // kleine Wellenform
            const auto w = r.reduced (8.0f, 22.0f);
            const int n = s->audio.getNumSamples(), px = jmax (1, (int) w.getWidth());
            g.setColour (c.withAlpha (0.8f));
            for (int x = 0; x < px; x += 2)
            {
                const int a = (int) ((int64) n * x / px), len = jmax (1, jmin (n - a, n * 2 / px, 1500));
                const float h = std::pow (jmin (1.0f, s->audio.getMagnitude (0, a, len)), 0.7f) * w.getHeight() * 0.5f;
                g.fillRect (w.getX() + (float) x, w.getCentreY() - h, 1.4f, jmax (1.0f, h * 2));
            }
        }
        g.setColour (i == hover ? T.text : (i == ed.proc.uiPad ? c : T.cardBorder));
        g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, i == ed.proc.uiPad || i == hover ? 2.0f : 1.0f);
        g.setFont (ed.lnf.F (12.0f));
        g.setColour (s != nullptr ? T.text : T.textDim);
        g.drawText (String (i + 1), r.reduced (9.0f, 5.0f), Justification::topLeft, false);
        if (s != nullptr && ! ed.proc.isLocked (i))
        {
            g.setFont (ed.lnf.F (9.5f));
            g.drawText ("RANDOM", r.reduced (9.0f, 6.0f), Justification::centredTop, false);
        }
        if (const int ch = roundToInt (ed.proc.val (KeeperIds::pad (i, "choke"))); ch > 0)
        {
            g.setFont (ed.lnf.F (10.0f));
            g.setColour (T.acc);
            g.drawText ("CHOKE " + String (ch), r.reduced (9.0f, 5.0f), Justification::bottomRight, false);
        }
        g.setFont (ed.lnf.F (10.0f));
        g.setColour (T.textDim);
        g.drawText (MidiMessage::getMidiNoteName (first + i, true, true, 3), r.reduced (9.0f, 5.0f), Justification::topRight, false);
        if (const int gmAt = first + i - KeyRange::standard; s == nullptr && isPositiveAndBelow (gmAt, 16))
        {
            // was Standard-MIDI-Drums (GM) auf dieser Note spielen
            static const char* const gm[16] { "KICK", "RIM", "SNARE", "CLAP", "SNARE 2", "LOW TOM", "HAT", "LOW TOM 2",
                                              "PEDAL HAT", "MID TOM", "OPEN HAT", "MID TOM 2", "HIGH TOM", "CRASH", "HIGH TOM 2", "RIDE" };
            g.setColour (T.textDim.withAlpha (0.6f));
            g.drawText (gm[gmAt], r.reduced (9.0f, 5.0f), Justification::bottomLeft, false);
        }
        if (s != nullptr && ed.proc.val (KeeperIds::pad (i, "own")) > 0.5f)
        {
            g.setColour (T.text);
            g.drawText ("OWN ENV", r.reduced (9.0f, 5.0f), Justification::bottomLeft, false);
        }
    }
}

void PadGrid::release() { if (held >= 0) { ed.proc.padUp (held); held = -1; } }

void PadGrid::mouseDown (const MouseEvent& e)
{
    release();
    pressPad = padAt (e.getPosition());
    dragged = false;
    if (pressPad < 0) return;
    ed.selectPad (pressPad);
    if (e.mods.isPopupMenu())
    {
        PopupMenu m; m.setLookAndFeel (&ed.lnf);
        m.addItem (1, "Clear pad " + String (pressPad + 1), ed.proc.getPad (pressPad) != nullptr);
        m.addItem (2, "Kept: RANDOM leaves this pad alone", ed.proc.getPad (pressPad) != nullptr, ed.proc.isLocked (pressPad));
        m.addSeparator();
        m.addItem (3, "Keep all pads");
        m.addItem (4, "Release all pads for RANDOM");
        PopupMenu c; c.setLookAndFeel (&ed.lnf);
        const int ch = roundToInt (ed.proc.val (KeeperIds::pad (pressPad, "choke")));
        for (int i = 0; i <= 4; ++i) c.addItem (10 + i, i == 0 ? String ("Off") : "Group " + String (i), true, i == ch);
        m.addSubMenu ("Choke", c);
        m.showMenuAsync (PopupMenu::Options(), [safe = Component::SafePointer<PadGrid> (this), p = pressPad] (int r)
        {
            if (safe == nullptr) return;
            auto& pr = safe->ed.proc;
            if (r == 1) pr.clearPad (p);
            if (r == 2) pr.setLocked (p, ! pr.isLocked (p));
            if (r == 3 || r == 4) for (int i = 0; i < numPads; ++i) pr.setLocked (i, r == 3);
            if (r >= 10) pr.set (KeeperIds::pad (p, "choke"), (float) (r - 10));
        });
        pressPad = -1;
        return;
    }
    ed.proc.padDown (pressPad, 1.0f);
    held = pressPad;
}

void PadGrid::mouseDrag (const MouseEvent& e)
{
    if (pressPad < 0 || dragged || e.getDistanceFromDragStart() < 10 || padRect (pressPad).contains (e.position)) return;
    dragged = true;
    release();
    if (ed.proc.getPad (pressPad) == nullptr) return;
    Image im (Image::ARGB, 80, 40, true);
    {
        Graphics g (im);
        g.setColour (padColour (pressPad).withAlpha (0.85f)); g.fillRoundedRectangle (0, 0, 80, 40, 5);
        g.setColour (Colours::black); g.setFont (ed.lnf.F (13.0f)); g.drawText ("PAD " + String (pressPad + 1), 0, 0, 80, 40, Justification::centred);
    }
    ed.startDragging ("pad:" + String (pressPad), this, ScaledImage (im), true);
}

void PadGrid::itemDropped (const SourceDetails& d)
{
    const int p = padAt (d.localPosition);
    hover = -1;
    const String s = d.description.toString();
    if (p >= 0)
    {
        if (s.startsWith ("slice:")) ed.proc.keepSlice (s.fromFirstOccurrenceOf (":", false, false).getLargeIntValue(), p);
        if (s.startsWith ("pad:")) { ed.proc.swapPads (s.fromFirstOccurrenceOf (":", false, false).getIntValue(), p); ed.selectPad (p); }
    }
    repaint();
}

//==============================================================================
int SoundView::grab (float x) const
{
    const float w = (float) getWidth();
    const float a = ed.proc.val (pad (ed.proc.uiPad, "start")) * w, b = ed.proc.val (pad (ed.proc.uiPad, "end")) * w;
    return std::abs (x - a) <= std::abs (x - b) ? 0 : 1;
}
void SoundView::mouseMove (const MouseEvent&) { setMouseCursor (ed.proc.getPad (ed.proc.uiPad) ? MouseCursor::LeftRightResizeCursor : MouseCursor::NormalCursor); }
void SoundView::mouseDown (const MouseEvent& e)
{
    if (ed.proc.getPad (ed.proc.uiPad) == nullptr) return;
    drag = grab (e.position.x);
    dragId = pad (ed.proc.uiPad, drag == 0 ? "start" : "end");
    ed.P (dragId)->beginChangeGesture();
    mouseDrag (e);
}
void SoundView::mouseDrag (const MouseEvent& e)
{
    if (drag < 0) return;
    const float v = jlimit (0.0f, 1.0f, e.position.x / (float) getWidth());
    const float a = ed.proc.val (pad (ed.proc.uiPad, "start")), b = ed.proc.val (pad (ed.proc.uiPad, "end"));
    ed.P (dragId)->setValueNotifyingHost (drag == 0 ? jmin (v, b - 0.01f) : jmax (v, a + 0.01f));
    repaint();
}
void SoundView::mouseUp (const MouseEvent&) { if (drag >= 0) ed.P (dragId)->endChangeGesture(); drag = -1; }

void SoundView::paint (Graphics& g)
{
    const auto& T = ed.T();
    auto r = getLocalBounds().toFloat();
    g.setColour (T.inset);
    g.fillRoundedRectangle (r, 3.0f);
    const int p = ed.proc.uiPad;
    auto s = ed.proc.getPad (p);
    if (s == nullptr)
    {
        g.setColour (T.textDim);
        g.setFont (ed.lnf.F (12.0f));
        g.drawText ("PAD " + String (p + 1) + " IS EMPTY", r, Justification::centred, false);
        return;
    }
    const Colour c = padColour (p);
    const float a = ed.proc.val (pad (p, "start")), b = ed.proc.val (pad (p, "end")), W = r.getWidth(), mid = r.getCentreY();
    const int n = s->audio.getNumSamples();
    for (int x = 0; x < (int) W; ++x)
    {
        const int at = (int) ((int64) n * x / (int) W), len = jmax (1, jmin (n - at, n / (int) W + 1));
        const float f = (float) x / W;
        g.setColour (f >= a && f <= b ? c.withAlpha (0.75f) : T.textDim.withAlpha (0.35f));
        const float h = jmax (0.5f, std::pow (jmin (1.0f, jmax (s->audio.getMagnitude (0, at, len), s->audio.getMagnitude (1, at, len))), 0.7f) * r.getHeight() * 0.44f);
        g.fillRect ((float) x, mid - h, 1.0f, h * 2);
    }
    // Huellkurve in echter Zeit, das Loslassen bei drei Vierteln des Ausschnitts gezeichnet
    const float ms = (float) (n / s->rate * 1000.0), x0 = a * W, x1 = b * W;
    const float rate = std::exp2 (ed.proc.val (pad (p, "pitch")) / 12.0f), px = W / ms * rate;   // Pixel pro ms, gespielt
    const float A = ed.proc.val (ed.envId ("a")), D = ed.proc.val (ed.envId ("d")), S = ed.proc.val (ed.envId ("s")), R = ed.proc.val (ed.envId ("r"));
    const bool hold = ed.proc.val ("hold") > 0.5f;
    const float off = x0 + (x1 - x0) * (hold ? 0.75f : 1.0f);
    Path path;
    float level = 0.0f, atOff = 0.0f;
    for (float x = x0; x <= x1; x += 1.0f)
    {
        const float t = (x - x0) / px;
        if (x <= off) { level = t < A ? t / A : S + (1.0f - S) * std::exp (-3.0f * (t - A) / D); atOff = level; }
        else level = atOff * std::exp (-6.9f * (x - off) / px / R);
        const float y = r.getBottom() - 4.0f - level * (r.getHeight() - 10.0f);
        if (x == x0) path.startNewSubPath (x, y); else path.lineTo (x, y);
    }
    g.setColour (T.text);
    g.strokePath (path, PathStrokeType (1.8f));
    if (hold)
    {
        g.setColour (T.textDim);
        g.drawVerticalLine ((int) off, r.getY() + 14, r.getBottom());
        g.setFont (ed.lnf.F (9.0f));
        g.drawText ("LET GO", Rectangle<float> (off - 30, r.getY() + 1, 60, 12), Justification::centred, false);
    }
    for (float x : { x0, x1 })
    {
        g.setColour (T.text);
        g.fillRect (jlimit (0.0f, W - 2.0f, x - 1.0f), r.getY(), 2.0f, r.getHeight());
        g.fillRoundedRectangle (jlimit (0.0f, W - 10.0f, x - 5.0f), r.getBottom() - 16.0f, 10.0f, 16.0f, 2.0f);
    }
}

//==============================================================================
KeeperEditor::KeeperEditor (KeeperProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      sens (*this, "SENSITIVITY"), att (*this, "ATTACK"), dec (*this, "DECAY"), sus (*this, "SUSTAIN"), rel (*this, "RELEASE"),
      pitch (*this, "PITCH"), level (*this, "LEVEL"), vel (*this, "VELOCITY"), outK (*this, "OUTPUT"), bpm (*this, "BPM"), shift (*this, "SHIFT")
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (content);
    for (Component* c : std::initializer_list<Component*> { &tapeView, &grid, &sound, &menuBtn, &keepBtn, &clearTapeBtn, &allBtn, &ownBtn, &clearPadBtn,
                                                            &keepAllBtn, &clearAllBtn, &dragKit, &followBtn, &normBtn, &snapBtn, &randomBtn, &undoBtn,
                                                            &detectBtn, &chokeBtn, &lockBtn, &gridBox, &mode, &keys, &bpm, &shift,
                                                            &listen, &hold, &mono, &sens, &att, &dec, &sus, &rel, &pitch, &level, &vel, &outK })
        content.addAndMakeVisible (c);
    sens.bind ("sens"); vel.bind ("vel"); outK.bind ("out");
    listen.bind (P ("listen")); hold.bind (P ("hold")); mono.bind (P ("mono"));
    mode.bind (P ("mode")); keys.bind (P ("keys")); bpm.bind ("bpm"); shift.bind ("shift");

    menuBtn.setBounds (headerR.getRight() - 44, headerR.getY() + 9, 32, 26);
    tapeView.setBounds (tapeR.getX() + 14, tapeR.getY() + 16, tapeR.getWidth() - 28, 166);
    const int ty = tapeR.getY() + 194;
    listen.setBounds (tapeR.getX() + 14, ty + 18, 150, 28);
    clearTapeBtn.setBounds (tapeR.getX() + 176, ty + 18, 100, 28);
    sens.setBounds (tapeR.getX() + 434, ty - 4, 90, 72);
    mode.setBounds (tapeR.getX() + 290, ty + 18, 130, 28);
    gridBox.setBounds (tapeR.getX() + 434, ty + 4, 104, 25);
    detectBtn.setBounds (tapeR.getX() + 434, ty + 32, 104, 24);
    snapBtn.setBounds (tapeR.getX() + 544, ty + 4, 60, 52);
    bpm.setBounds (tapeR.getX() + 608, ty - 4, 64, 72);
    shift.setBounds (tapeR.getX() + 672, ty - 4, 68, 72);
    randomBtn.setBounds (tapeR.getRight() - 460, ty + 4, 100, 30);
    undoBtn.setBounds (tapeR.getRight() - 460, ty + 37, 100, 19);
    keepBtn.setBounds (tapeR.getRight() - 224, ty + 4, 210, 52);
    grid.setBounds (padsR.getX() + 14, padsR.getY() + 16, padsR.getWidth() - 28, padsR.getHeight() - 68);
    dragKit.setBounds (padsR.getX() + 14, padsR.getBottom() - 40, 150, 28);
    normBtn.setBounds (padsR.getX() + 170, padsR.getBottom() - 40, 104, 28);
    clearAllBtn.setBounds (padsR.getRight() - 144, padsR.getBottom() - 40, 130, 28);
    followBtn.setBounds (padsR.getX() + 292, padsR.getBottom() - 40, 116, 28);
    keepAllBtn.setBounds (tapeR.getRight() - 352, ty + 4, 120, 52);
    sound.setBounds (soundR.getX() + 14, soundR.getY() + 16, soundR.getWidth() - 28, 180);
    const int sx = soundR.getX() + 14, sy = soundR.getY() + 214;
    allBtn.setBounds (sx + 90, sy, 100, 26);
    ownBtn.setBounds (sx + 193, sy, 100, 26);
    chokeBtn.setBounds (sx + 308, sy, 98, 26);
    lockBtn.setBounds (sx + 412, sy, 86, 26);
    clearPadBtn.setBounds (soundR.getRight() - 114, sy, 100, 26);
    int k = 0;
    for (auto* c : { &att, &dec, &sus, &rel }) c->setBounds (sx + 76 * k++, sy + 38, 76, 74);
    pitch.setBounds (sx + 456, sy + 38, 76, 74); level.setBounds (sx + 532, sy + 38, 76, 74);
    hold.setBounds (sx, sy + 142, 170, 28);
    mono.setBounds (sx + 180, sy + 142, 130, 28);
    keys.setBounds (sx + 320, sy + 142, 130, 28);
    vel.setBounds (sx + 456, sy + 118, 76, 74); outK.setBounds (sx + 532, sy + 118, 76, 74);

    keepBtn.onClick = [this] { proc.keepLast(); };
    clearTapeBtn.onClick = [this] { proc.clearTape(); tapeView.back = 0.0; };
    allBtn.onClick = [this] { proc.set (pad (proc.uiPad, "own"), 0.0f); bindPad(); };
    ownBtn.onClick = [this]
    {
        // eigene Huellkurve startet mit den Werten von ALL
        const int i = proc.uiPad;
        if (proc.val (pad (i, "own")) < 0.5f)
            for (auto* c : { "a", "d", "s", "r" }) proc.set (pad (i, c), proc.val ("all_" + String (c)));
        proc.set (pad (i, "own"), 1.0f);
        bindPad();
    };
    clearPadBtn.onClick = [this] { proc.clearPad (proc.uiPad); };
    lastMidiHit = proc.midiHit.load();
    followBtn.bind (P ("follow")); normBtn.bind (P ("norm")); snapBtn.bind (P ("snap"));
    if (auto* c = dynamic_cast<AudioParameterChoice*> (P ("grid"))) gridBox.addItemList (c->choices, 1);
    gridAtt = std::make_unique<ComboBoxParameterAttachment> (*P ("grid"), gridBox);
    detectBtn.onClick = [this] { proc.detectBpm(); };
    randomBtn.onClick = [this] { proc.randomize(); };
    undoBtn.onClick = [this] { proc.undoRandom(); };
    chokeBtn.onClick = [this] { const String id = pad (proc.uiPad, "choke"); proc.set (id, (float) ((roundToInt (proc.val (id)) + 1) % 5)); };
    lockBtn.onClick = [this] { proc.setLocked (proc.uiPad, ! proc.isLocked (proc.uiPad)); };
    mode.b.setTooltip ("One slice per hit, chord or sound"); mode.a.setTooltip ("Cuts by bars and beats, or into equal parts. For vocals, chord progressions and whole songs");
    gridBox.setTooltip ("Length of a slice. PARTS cuts each recording into equal pieces, without a tempo");
    snapBtn.setTooltip ("Moves a grid line to the hit next to it, so early or late playing and latency don't cut into the sound");
    bpm.slider.setTooltip ("For files and free playing. When your DAW plays, the grid follows its bars");
    shift.slider.setTooltip ("Moves the whole grid, against latency");
    detectBtn.setTooltip ("Finds the tempo of the file on the tape");
    randomBtn.setTooltip ("Throws random slices from the tape on all free pads. Pads you kept stay");
    undoBtn.setTooltip ("Back to the throw before");
    normBtn.setTooltip ("Dragged sounds go up to full level, no matter how soft you played them. Playing in KEEPER stays as it is");
    chokeBtn.setTooltip ("Pads in the same group cut each other off, like closed and open hi-hat");
    lockBtn.setTooltip ("On: RANDOM leaves this pad alone");
    keys.a.setTooltip ("The selected pad over the whole keyboard, C3 is the original pitch. KEEP stays on the button and the sustain pedal");
    followBtn.setTooltip ("On: the pad you play by MIDI is selected, so its sound and envelope show on the right");
    keepAllBtn.onClick = [this] { proc.keepAll(); };
    clearAllBtn.onClick = [this] { for (int i = 0; i < numPads; ++i) proc.clearPad (i); };
    keepAllBtn.setTooltip ("Puts every new sound on the tape on the free pads, in the order you played them");
    dragKit.setTooltip ("Drag into an empty Drum Rack: one WAV per pad, with start, end, pitch, level and envelope. Saved in Music/KEEPER");
    menuBtn.onClick = [this] { showMenu(); };
    allBtn.setTooltip ("This pad uses the envelope for all pads");
    ownBtn.setTooltip ("This pad gets its own envelope");
    tapeView.setTooltip ("Hold to listen, double-click to keep, or drag onto a pad. Mouse wheel zooms, Shift + wheel scrolls");
    hold.a.setTooltip ("Plays while you hold the pad or note"); hold.b.setTooltip ("One hit plays the whole slice");
    listen.a.setTooltip ("The tape runs while sound comes in and pauses in silence");

    bindPad();
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) W / H);
    setResizeLimits (W * 6 / 10, H * 6 / 10, W * 3 / 2, H * 3 / 2);
    timerCallback();
    setSize (W, H);
    startTimerHz (30);
}

KeeperEditor::~KeeperEditor() { stopTimer(); setLookAndFeel (nullptr); }

void KeeperEditor::resized()
{
    content.setBounds (0, 0, W, H);
    content.setTransform (AffineTransform::scale ((float) getWidth() / (float) W));
}

String KeeperEditor::envId (const char* c) const
{
    return proc.val (pad (proc.uiPad, "own")) > 0.5f ? pad (proc.uiPad, c) : "all_" + String (c);
}

void KeeperEditor::bindPad()
{
    lastPad = proc.uiPad;
    lastOwn = proc.val (pad (proc.uiPad, "own")) > 0.5f;
    att.bind (envId ("a")); dec.bind (envId ("d")); sus.bind (envId ("s")); rel.bind (envId ("r"));
    pitch.bind (pad (proc.uiPad, "pitch")); level.bind (pad (proc.uiPad, "level"));
    allBtn.getProperties().set ("on", ! lastOwn); ownBtn.getProperties().set ("on", lastOwn);
    content.repaint();
}

void KeeperEditor::selectPad (int p) { proc.uiPad = p; bindPad(); }

bool KeeperEditor::shouldDropFilesWhenDraggedExternally (const DragAndDropTarget::SourceDetails& d, StringArray& files, bool& canMove)
{
    const String s = d.description.toString(), v = s.fromFirstOccurrenceOf (":", false, false);
    const File f = s.startsWith ("pad:") ? proc.exportPad (v.getIntValue()) : proc.exportSlice (v.getLargeIntValue());
    if (! f.existsAsFile()) return false;
    files.add (f.getFullPathName());
    canMove = false;
    return true;
}

void KeeperEditor::showMenu()
{
    PopupMenu m; m.setLookAndFeel (&lnf);
    m.addSectionHeader ("THEME");
    const auto n = KeeperColours::themeNames();
    for (int i = 0; i < n.size(); ++i) m.addItem (i + 1, n[i], true, i == theme);
    m.addSeparator();
    proc.keyRange.addTo (m, "Pad 1", &lnf);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (menuBtn).withMinimumWidth (180), [safe = Component::SafePointer<KeeperEditor> (this)] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        if (const auto t = safe->proc.keyRange.handle (r, "Pad 1"); t.isNotEmpty()) safe->proc.say (t);
        else safe->proc.set ("theme", (float) (r - 1));
    });
}

void KeeperEditor::timerCallback()
{
    const int t = roundToInt (proc.val ("theme"));
    if (t != theme) { theme = t; lnf.setTheme (&KeeperColours::themeFor (t)); sendLookAndFeelChange(); content.repaint(); }
    if (const int hit = proc.midiHit.load(); hit != lastMidiHit)
    {
        // nicht umschalten, waehrend an einem Regler gezogen wird
        if (proc.val ("follow") < 0.5f) lastMidiHit = hit;
        else if (! ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown()) { lastMidiHit = hit; proc.uiPad = hit % numPads; }
    }
    if (proc.uiPad != lastPad || (proc.val (pad (proc.uiPad, "own")) > 0.5f) != lastOwn || proc.version.load() != lastVersion)
    {
        lastVersion = proc.version.load();
        bindPad();
    }
    if (const int kb = proc.keyRange.note(); kb != lastKeyBase)
    {
        if (lastKeyBase >= 0) proc.say ("PAD 1 ON " + KeyRange::name (kb));
        lastKeyBase = kb;
        keepBtn.setTooltip ("Puts the sound you played last on the next free pad. Also on the sustain pedal" + (kb > 0 ? " and MIDI note " + KeyRange::name (kb - 1) : String()));
        keys.b.setTooltip ("One sound per note, from " + KeyRange::name (kb));
        grid.repaint();
    }
    if (proc.keyRange.isLearning()) proc.say ("PRESS THE KEY FOR PAD 1");
    if (showsFile && ! proc.tape.paused()) { showsFile = false; tapeView.back = 0.0; }
    if (const int m = proc.gridOn() ? 1 : 0; m != lastMode)
    {
        lastMode = m;
        sens.setVisible (m == 0);
        for (Component* c : std::initializer_list<Component*> { &gridBox, &detectBtn, &snapBtn, &bpm, &shift }) c->setVisible (m == 1);
        content.repaint (tapeR);
    }
    {
        const int ch = roundToInt (proc.val (pad (proc.uiPad, "choke")));
        const bool has = proc.getPad (proc.uiPad) != nullptr, lk = has && proc.isLocked (proc.uiPad);
        const String t = ch > 0 ? "CHOKE " + String (ch) : String ("CHOKE OFF");
        if (t != chokeBtn.getButtonText()) { chokeBtn.setButtonText (t); chokeBtn.getProperties().set ("on", ch > 0); grid.repaint(); }
        if ((bool) lockBtn.getProperties()["on"] != lk) { lockBtn.getProperties().set ("on", lk); lockBtn.repaint(); }
        if (undoBtn.isEnabled() != proc.canUndo()) undoBtn.setEnabled (proc.canUndo());
    }
    bool gl = false;
    for (int i = 0; i < 16; ++i)
    {
        const int h = proc.padHits[(size_t) i].load();
        auto& v = grid.glow[(size_t) i];
        if (h != grid.hits[(size_t) i]) { grid.hits[(size_t) i] = h; v = 1.0f; gl = true; }
        else if (v > 0.0f) { v = v < 0.02f ? 0.0f : v * 0.86f; gl = true; }
    }
    if (gl) grid.repaint();
    keepBtn.getProperties().set ("warn", proc.waiting >= 0);
    keepBtn.repaint();
    tapeView.repaint();
    sound.repaint();
    content.repaint (headerR);
    content.repaint (tapeR.withTop (tapeR.getBottom() - 80));
}

static void drawCard (Graphics& g, Rectangle<int> ri, const String& title, const KeeperColours::Theme& T, const KeeperLook& l, bool blue)
{
    auto r = ri.toFloat();
    const float rad = jmin (6.0f, T.radius);
    g.setColour (T.card);
    g.fillRoundedRectangle (r, rad);
    if (blue) { g.setColour (T.blue.withAlpha (0.18f * T.glowScale)); g.drawRoundedRectangle (r.expanded (2.0f), rad + 2.0f, 4.0f); }
    g.setColour (blue ? T.blue : T.cardBorder);
    g.drawRoundedRectangle (r, rad, blue ? 1.6f : 1.0f);
    g.setFont (l.F (10.5f));
    const float tw = GlyphArrangement::getStringWidth (g.getCurrentFont(), title);
    g.setColour (T.card);
    g.fillRect (r.getX() + 12.0f, r.getY() - 2.0f, tw + 26.0f, 4.0f);
    drawLed (g, Rectangle<float> (7.0f, 7.0f).withCentre ({ r.getX() + 21.5f, r.getY() }), true, blue ? T.blue : T.acc, T);
    g.setColour (T.text);
    g.drawText (title, Rectangle<float> (r.getX() + 29.0f, r.getY() - 7.0f, tw + 6.0f, 14.0f), Justification::centredLeft, false);
}

void KeeperEditor::paintContent (Graphics& g)
{
    const auto& Th = T();
    const Rectangle<float> full (0, 0, (float) W, (float) H);
    g.setGradientFill (ColourGradient (Th.bgTop, 0, 0, Th.bgBottom, 0, (float) H, false));
    g.fillRect (full);
    g.setColour (Th.frame);
    g.drawRect (full, 2.0f);
    {
        auto r = headerR.toFloat();
        g.setColour (Th.inset); g.fillRoundedRectangle (r, jmin (6.0f, Th.radius));
        g.setColour (Th.cardBorder); g.drawRoundedRectangle (r, jmin (6.0f, Th.radius), 1.0f);
        Font big = lnf.F (21.0f).withExtraKerningFactor (Th.titleKerning);
        g.setColour (Th.text); g.setFont (big);
        const float tw = GlyphArrangement::getStringWidth (big, "KEEPER");
        g.drawText ("KEEPER", Rectangle<float> (r.getX() + 16, r.getY(), tw + 10, r.getHeight()), Justification::centredLeft, false);
        g.setColour (Th.textDim); g.setFont (lnf.F (9.0f).withExtraKerningFactor (0.1f));
        g.drawText (String ("by Dani Koenig  v") + JucePlugin_VersionString, Rectangle<float> (r.getX() + 30 + tw, r.getY() + 19, 200, 14), Justification::centredLeft, false);
        if (proc.messageTicks > 0)
        {
            g.setColour (Th.acc); g.setFont (lnf.F (12.0f));
            g.drawText (proc.message, r.withTrimmedRight (60).withTrimmedLeft (680), Justification::centredRight, false);
        }
    }
    drawCard (g, tapeR, "TAPE", Th, lnf, true);
    drawCard (g, padsR, "PADS", Th, lnf, false);
    drawCard (g, soundR, "PAD " + String (proc.uiPad + 1), Th, lnf, false);

    // Eingang und Zaehler oben in der Kopfzeile
    const float mx = (float) headerR.getX() + 330.0f, my = (float) headerR.getY();
    g.setFont (lnf.F (10.0f));
    const Rectangle<float> bar (mx, my + 12, 150, 7);
    g.setColour (Th.knobTrack); g.fillRoundedRectangle (bar, 2.0f);
    const float dbv = Decibels::gainToDecibels (proc.inPeak.load(), -60.0f);
    g.setColour (dbv > -1.0f ? Th.acc : Th.blue);
    g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * jlimit (0.0f, 1.0f, (dbv + 60.0f) / 60.0f)), 2.0f);
    g.setColour (Th.text);
    String st = proc.reading() ? "READING FILE" : ! proc.hasInput.load() ? "NO SIDECHAIN" : (proc.val ("listen") < 0.5f ? "NOT LISTENING" : (proc.tape.paused() ? "WAITING FOR SOUND" : "TAPE RUNNING"));
    g.drawText (st, Rectangle<float> (mx, my + 24, 150, 12), Justification::centredLeft, false);
    int kept = 0; for (int i = 0; i < numPads; ++i) if (proc.getPad (i) != nullptr) ++kept;
    g.setColour (Th.textDim);
    g.drawText (String ((int) proc.slices.size()) + (proc.gridOn() ? " SLICES ON TAPE" : " SOUNDS ON TAPE"), Rectangle<float> (mx + 175, my + 9, 160, 12), Justification::centredLeft, false);
    g.drawText (String (kept) + " OF 16 PADS FILLED", Rectangle<float> (mx + 175, my + 24, 160, 12), Justification::centredLeft, false);

    g.setColour (Th.textDim);
    g.drawText ("ENVELOPE", Rectangle<float> ((float) soundR.getX() + 14, (float) soundR.getY() + 214, 80, 26), Justification::centredLeft, false);
}
