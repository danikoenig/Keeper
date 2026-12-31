#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "Look.h"

class KeeperEditor;
juce::Colour padColour (int pad);

class ParamKnob : public juce::Component
{
public:
    ParamKnob (KeeperEditor& e, const juce::String& label);
    void bind (const juce::String& id);
    void paint (juce::Graphics&) override;
    void resized() override;
    juce::Slider slider;
private:
    KeeperEditor& ed;
    juce::String label;
    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<juce::SliderParameterAttachment> att;
};

// Zwei Knoepfe fuer einen Schalter-Parameter
class Toggle2 : public juce::Component
{
public:
    Toggle2 (const juce::String& off, const juce::String& on);
    void bind (juce::RangedAudioParameter* p);
    void resized() override;
    juce::TextButton a, b;
private:
    std::unique_ptr<juce::ParameterAttachment> att;
};

class MenuButton : public juce::Button
{
public:
    MenuButton() : juce::Button ("Settings") {}
    void paintButton (juce::Graphics&, bool, bool) override;
};

// Zieht alle belegten Pads auf einmal als WAV in die DAW
class DragKitButton : public juce::TextButton
{
public:
    explicit DragKitButton (KeeperProcessor& p) : juce::TextButton ("DRAG ALL PADS"), proc (p) {}
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (started || e.getDistanceFromDragStart() < 6) return;
        started = true;
        const auto f = proc.exportKit();
        if (f.isEmpty()) proc.say ("NO PADS TO DRAG");
        else juce::DragAndDropContainer::performExternalDragDropOfFiles (f, false, this);
    }
    void mouseUp (const juce::MouseEvent& e) override { started = false; juce::TextButton::mouseUp (e); }
private:
    KeeperProcessor& proc;
    bool started = false;
};

// Das Band: Vorschlaege anhoeren, behalten, runterziehen, eigene markieren
class TapeView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit TapeView (KeeperEditor& e) : ed (e) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float f) override { zoom ((double) f, 0.5); }
    const TapeSlice* at (float x) const;
    double viewSec = 16.0;
    double back = 0.0;                 // Sekunden hinter dem Ende, 0 = laeuft mit
private:
    static constexpr float strip = 18.0f;
    void zoom (double f, double anchor);
    double left() const;               // Samples
    double perPx() const;
    float xOf (double s) const { return (float) ((s - left()) / perPx()); }
    juce::int64 posOf (float x) const { return (juce::int64) (left() + x * perPx()); }
    KeeperEditor& ed;
    juce::int64 pressed = -1, markA = -1, markB = -1;
    bool previewing = false, dragging = false;
};

class PadGrid : public juce::Component, public juce::DragAndDropTarget
{
public:
    explicit PadGrid (KeeperEditor& e) : ed (e) {}
    ~PadGrid() override { release(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { release(); pressPad = -1; }
    bool isInterestedInDragSource (const SourceDetails&) override { return true; }
    void itemDragMove (const SourceDetails& d) override { hover = padAt (d.localPosition); repaint(); }
    void itemDragExit (const SourceDetails&) override { hover = -1; repaint(); }
    void itemDropped (const SourceDetails&) override;
    juce::Rectangle<float> padRect (int) const;
    int padAt (juce::Point<int>) const;
    std::array<float, 16> glow {};
    std::array<int, 16> hits {};
private:
    void release();
    KeeperEditor& ed;
    int pressPad = -1, held = -1, hover = -1;
    bool dragged = false;
};

// Ton des gewaehlten Pads: Start und Ende ziehen, Huellkurve sehen
class SoundView : public juce::Component
{
public:
    explicit SoundView (KeeperEditor& e) : ed (e) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
private:
    int grab (float x) const;          // 0 = Start, 1 = Ende
    KeeperEditor& ed;
    int drag = -1;
    juce::String dragId;
};

class KeeperEditor : public juce::AudioProcessorEditor, public juce::DragAndDropContainer,
                     public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit KeeperEditor (KeeperProcessor&);
    ~KeeperEditor() override;
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (T().bgBottom); }
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& f, int, int) override
    {
        if (f.isEmpty() || ! proc.loadFile (juce::File (f[0]))) return;
        // Anfang der Datei zeigen, nicht das Ende. Sobald live gespielt wird, wieder das Jetzt
        tapeView.back = juce::jmax (0.0, (double) (proc.tape.head() - proc.tape.begin()) / juce::jmax (1.0, proc.tape.rate()) - tapeView.viewSec * 0.98);
        showsFile = true;
    }
    bool shouldDropFilesWhenDraggedExternally (const juce::DragAndDropTarget::SourceDetails&, juce::StringArray&, bool&) override;

    KeeperProcessor& proc;
    KeeperLook lnf;
    const KeeperColours::Theme& T() const { return lnf.theme(); }
    juce::RangedAudioParameter* P (const juce::String& id) { return proc.apvts.getParameter (id); }
    void selectPad (int);
    void readout (const juce::String& s) { proc.say (s.toUpperCase()); }
    juce::String envId (const char* c) const;
    static constexpr int W = 1240, H = 800;

private:
    struct Content : juce::Component
    {
        explicit Content (KeeperEditor& e) : ed (e) {}
        void paint (juce::Graphics& g) override { ed.paintContent (g); }
        KeeperEditor& ed;
    };
    void paintContent (juce::Graphics&);
    void timerCallback() override;
    void bindPad();
    void showMenu();

    Content content { *this };
    TapeView tapeView { *this };
    PadGrid grid { *this };
    SoundView sound { *this };
    MenuButton menuBtn;
    juce::TextButton keepBtn { "KEEP" }, clearTapeBtn { "CLEAR TAPE" }, allBtn { "ALL PADS" }, ownBtn { "THIS PAD" },
                     clearPadBtn { "CLEAR PAD" };
    juce::TextButton keepAllBtn { "KEEP ALL" }, clearAllBtn { "CLEAR ALL PADS" };
    // Schalter fuer einen Parameter, ein Knopf
    struct Switch : juce::TextButton
    {
        using juce::TextButton::TextButton;
        void bind (juce::RangedAudioParameter* p)
        {
            att = std::make_unique<juce::ParameterAttachment> (*p, [this] (float v) { on = v > 0.5f; getProperties().set ("on", on); repaint(); });
            att->sendInitialUpdate();
            onClick = [this] { att->setValueAsCompleteGesture (on ? 0.0f : 1.0f); };
        }
        std::unique_ptr<juce::ParameterAttachment> att;
        bool on = false;
    };
    Switch followBtn { "AUTO SELECT" }, normBtn { "NORMALIZE" }, snapBtn { "SNAP" };
    juce::TextButton randomBtn { "RANDOM" }, undoBtn { "UNDO" }, detectBtn { "DETECT BPM" }, chokeBtn { "CHOKE" }, lockBtn { "KEPT" };
    juce::ComboBox gridBox;
    std::unique_ptr<juce::ComboBoxParameterAttachment> gridAtt;
    int lastMidiHit = 0;
    DragKitButton dragKit { proc };
    Toggle2 listen { "OFF", "LISTEN" }, hold { "TRIGGER", "HOLD" }, mono { "POLY", "MONO" }, mode { "HITS", "GRID" }, keys { "PADS", "KEYS" };
    ParamKnob sens, att, dec, sus, rel, pitch, level, vel, outK, bpm, shift;
    juce::TooltipWindow tips { this, 700 };
    int theme = -1, lastPad = -1, lastVersion = -1;
    bool lastOwn = false;
    int lastMode = -1;
    bool showsFile = false;
    int lastKeyBase = -1;
    friend class TapeView;
};
