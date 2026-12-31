#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <map>
#include <vector>

// Ein Vorschlag auf dem Band: von einem Anschlag bis zum naechsten (oder bis zur Stille)
struct TapeSlice
{
    juce::int64 start = 0, end = 0;
    bool open = false;     // klingt noch, das Ende steht noch nicht fest
    bool manual = false;   // von Hand markiert
    int pad = -1;          // liegt auf diesem Pad
};

// Wo das Band neu angelaufen ist oder das Tempo sprang. Daran haengt das Raster.
struct TapeAnchor
{
    enum Kind { stopped, host, file };
    juce::int64 pos = 0;
    double ppq = 0.0, bpm = 0.0;   // nur bei host
    int kind = stopped;
};

struct HostTime { bool playing = false; double ppq = 0.0, bpm = 0.0; };

struct GridSpec
{
    double beats = 1.0;      // Laenge einer Slice in Vierteln
    int parts = 0;           // > 0: stattdessen in so viele gleiche Teile
    double bpm = 120.0;
    bool snap = true;        // auf nahe Anschlaege einrasten
    double shiftMs = 0.0;
    double origin = -1.0;    // Datei: Position der Eins, -1 = erster Anschlag
};

// Das Band: laeuft immer mit, haelt bei Stille an. Positionen sind fortlaufende Samples.
// Schreiben: Audio-Thread (write) oder Message-Thread (inject). Alles andere: Message-Thread.
class Tape
{
public:
    static constexpr double seconds = 120.0, maxSeconds = 600.0;   // live, und laengste Datei
    static constexpr int hop = 512, order = 11, winSize = 1 << order, lag = 6, blockSize = 256;

    void prepare (double sampleRate);
    void write (const float* l, const float* r, int n, bool listening, const HostTime& = {});
    void inject (const juce::AudioBuffer<float>& stereo);            // Datei aufs Band
    void clear();
    int generation() const { return gen; }                            // neu, wenn die Positionen wieder bei 0 beginnen
    double length() const { return cap > 0 ? cap / sr : seconds; }

    std::vector<TapeSlice> grid (const GridSpec&);                    // Raster statt Anschlaege
    double detectTempo (juce::int64 from, juce::int64 to, double& phase) const;   // BPM, phase = Position eines Schlags
    std::vector<TapeAnchor> getAnchors() const;
    bool behind() const { return cap > 0 && framesDone * hop + winSize + hop <= written.load(); }   // noch nicht alles ausgewertet

    bool analyse (double budgetMs = 1.0e9);                                                   // neue Samples auswerten, true = etwas Neues
    std::vector<TapeSlice> slices (float sensitivity);                // Vorschlaege, aufsteigend
    juce::AudioBuffer<float> copy (juce::int64 start, juce::int64 end) const;

    juce::int64 head() const { return written.load(); }
    juce::int64 begin() const;                                        // aeltestes noch vorhandenes Sample
    double rate() const { return sr; }
    float peak (juce::int64 block) const;                             // Spitze je 256 Samples, fuer die Anzeige
    int zeroCross (juce::int64 pos, int maxDist) const;               // Versatz zum naechsten Nulldurchgang
    float fluxAt (int f) const { return f < framesDone ? flux[(size_t) (f % (int) flux.size())] : 0.0f; }   // nur Tests
    bool paused() const { return isPaused.load(); }

private:
    float mono (juce::int64 p) const;
    juce::int64 refine (int frame);
    void put (const float* l, const float* r, int n);
    void addStop (juce::int64 pos);
    void addAnchor (const TapeAnchor&);
    void flushMarks();                                                // Audio-Thread: wartende Marken eintragen
    void resize (double secs);
    std::vector<juce::int64> onsets (float sensitivity);

    double sr = 0.0;
    int cap = 0, gen = 0;
    juce::AudioBuffer<float> ring;
    std::atomic<juce::int64> written { 0 };
    std::atomic<bool> isPaused { true };
    juce::int64 clearedAt = 0;
    int quiet = 1 << 30;
    juce::SpinLock writeLock;                                         // Ring: nur Laden und Groesse aendern sperren laenger
    mutable juce::SpinLock markLock;                                  // Halte und Anker: immer nur ganz kurz
    std::array<juce::int64, 8> pendStops {}; int numPendStops = 0;
    std::array<TapeAnchor, 8> pendAnchors {}; int numPendAnchors = 0;
    std::array<TapeAnchor, 512> anchors {}; int numAnchors = 0;
    double nextPpq = 0.0, lastBpm = 0.0; bool lastPlaying = false;
    std::array<juce::int64, 512> stops {};                            // hier hat das Band angehalten
    int numStops = 0;

    juce::dsp::FFT fft { order };
    std::vector<float> window, work;
    std::array<std::vector<float>, lag> mags;
    std::vector<float> flux;                                          // je Frame, Index modulo Laenge
    juce::int64 framesDone = 0, blocksDone = 0;
    std::vector<float> peaks;
    std::map<juce::int64, juce::int64> refined;                       // Frame -> genaue Position
};
