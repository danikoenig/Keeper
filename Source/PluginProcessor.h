#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include <atomic>
#include <memory>
#include "Tape.h"
#include "Sinc.h"
#include "KeyRange.h"
#if KEEPER_HAS_CLAP
 #include <clap-juce-extensions/clap-juce-extensions.h>
#endif

namespace KeeperIds
{
    constexpr int numPads = 16;
    // Pad 1 liegt auf keyRange.note(), KEEP eine Taste darunter (Standard C1 und B0)
    inline juce::String pad (int i, const char* what) { return "p" + juce::String (i + 1) + "_" + what; }
}

// Ton eines Pads: eine eigene Kopie, unabhaengig vom Band
struct PadSound
{
    juce::AudioBuffer<float> audio;   // stereo
    double rate = 44100.0;
    juce::String file;                // Datei im Projekt-Ordner
    juce::int64 tapeStart = -1;       // Herkunft auf dem Band
    int tapeGen = -1;
};
using SoundPtr = std::shared_ptr<const PadSound>;

class KeeperProcessor : public juce::AudioProcessor, public juce::VST3ClientExtensions,
                       #if KEEPER_HAS_CLAP
                        public clap_juce_extensions::clap_juce_audio_processor_capabilities,
                       #endif
                        private juce::Timer
{
public:
    KeeperProcessor();
    ~KeeperProcessor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "KEEPER"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Der Eingang ist ein Sidechain, kein Haupteingang (sonst zeigen Hosts ihn bei Instrumenten nicht an)
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return this; }
    bool getPluginHasMainInput() const override { return false; }
   #if KEEPER_HAS_CLAP
    bool isInputMain (int) override { return false; }   // dasselbe fuer CLAP (Bitwig)
   #endif

    KeyRange keyRange;
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    float val (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    void set (const juce::String& id, float v);

    // Alles ab hier: Message-Thread
    Tape tape;
    std::vector<TapeSlice> slices;                       // aktuelle Vorschlaege
    void tick();                                         // Band auswerten, wartende KEEPs erledigen (Timer)
    bool addManual (juce::int64 a, juce::int64 b);
    void removeManual (juce::int64 start);
    void clearTape();
    bool loadFile (const juce::File&);                   // Datei aufs Band
    const TapeSlice* find (juce::int64 at) const;        // Slice, die hier beginnt (Rasterlinien duerfen leicht wandern)
    void detectBpm();                                    // Tempo des letzten Stuecks ohne Host-Takt
    void setBarStart (juce::int64 pos) { fileOrigin = (double) pos; dirty = true; }
    bool reading() const { return loading; }
    bool gridOn() const { return val ("mode") > 0.5f; }
    std::atomic<double> hostBpm { 0.0 };

    void keepLast();                                     // KEEP: den zuletzt gespielten Akkord behalten
    int keepSlice (juce::int64 start, int pad = -1);     // auf ein Pad (-1 = naechstes freies), liefert das Pad oder -1
    int keepAll();                                       // alles vom Band der Reihe nach auf freie Pads
    int randomize();                                     // zufaellige Slices auf alle Pads, die nicht behalten sind
    void undoRandom();
    bool canUndo() const { return ! undo.empty(); }
    bool isLocked (int p) const { return locked[(size_t) p]; }
    void setLocked (int p, bool on) { locked[(size_t) p] = on; ++version; }
    int nextFreePad() const;
    void clearPad (int);
    void swapPads (int a, int b);
    SoundPtr getPad (int) const;
    juce::File exportPad (int, const juce::File& folder = {});
    juce::StringArray exportKit();                       // alle belegten Pads als WAV, eigener Ordner pro Kit
    juce::File exportSlice (juce::int64 start);
    juce::int64 waiting = -1;                            // KEEP gedrueckt, Akkord klingt noch
    int waitingPad = -1;

    void padDown (int pad, float vel);
    void padUp (int pad);
    void previewOn (juce::int64 start);
    void previewOff();

    std::array<std::atomic<int>, KeeperIds::numPads> padHits {};
    std::atomic<int> midiHit { 0 };                      // Zaehler * 16 + Pad, fuer AUTO SELECT
    std::atomic<float> inPeak { 0.0f }, outPeak { 0.0f };
    std::atomic<bool> hasInput { false };
    std::atomic<int> version { 0 };
    juce::String message; int messageTicks = 0;
    void say (const juce::String& s) { message = s; messageTicks = 90; }
    int uiPad = 0;

private:
    struct EnvP { float a = 0, d = 0, s = 1, r = 0; };
    struct Voice
    {
        bool active = false, released = false, killing = false;
        int pad = -1, note = -1;       // pad -1 = Vorhoeren
        SoundPtr snd;
        double pos = 0, end = 0, semis = 0;
        float vel = 1, env = 0, kill = 1;
        int stage = 0;                 // 0 Attack, 1 Decay/Sustain, 2 Release
        int age = 0;
    };
    struct Event { int type; int pad; float vel; SoundPtr snd; };   // 0 an, 1 aus, 2 Vorhoeren an, 3 Vorhoeren aus
    void timerCallback() override { tick(); }
    void start (int pad, int note, float vel, const SoundPtr&, bool keys = false);
    void stop (int pad, int note);
    void render (juce::AudioBuffer<float>&, int from, int n);
    void put (int pad, std::shared_ptr<PadSound>);
    std::shared_ptr<PadSound> grabSlice (const TapeSlice&) const;
    static void normalize (juce::AudioBuffer<float>&);
    GridSpec gridSpec() const;
    void remember (const SoundPtr&);
    static juce::File cacheDir();
    juce::File writeWav (const juce::File&, const juce::AudioBuffer<float>&, double rate, bool exact = false) const;
    void send (Event);

    std::array<Voice, 32> voices;
    std::array<SoundPtr, KeeperIds::numPads> pads, audioPads;
    std::vector<SoundPtr> alive;       // haelt alles, damit der Audio-Thread nie Speicher freigibt
    mutable juce::SpinLock padLock;
    juce::SpinLock eventLock;
    std::array<Event, 64> events;
    int numEvents = 0;
    std::atomic<int> keepRequests { 0 };
    bool pedalDown = false;
    float lastKeepParam = 0.0f;
    std::vector<TapeSlice> manual;
    bool dirty = true, loading = false;
    int ticks = 0;
    std::array<float, 6> lastSet {};
    double fileOrigin = -1.0;
    std::array<bool, KeeperIds::numPads> locked {};
    struct Undo { std::array<SoundPtr, KeeperIds::numPads> pads; std::array<bool, KeeperIds::numPads> locked; std::array<float, KeeperIds::numPads * 2> cut; };
    std::vector<Undo> undo;
    std::atomic<int> keysPad { 0 };
    double sr = 44100.0;
    float outGain = 1.0f;
    juce::AudioFormatManager formats;

    struct PadP { std::atomic<float> *own, *a, *d, *s, *r, *pitch, *level, *start, *end, *choke; };
    std::array<PadP, KeeperIds::numPads> pp {};
    std::atomic<float> *pA, *pD, *pS, *pR, *pHold, *pMono, *pListen, *pKeep, *pOut, *pVel, *pKeys;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KeeperProcessor)
};
