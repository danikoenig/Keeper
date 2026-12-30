#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <cstdio>
using namespace juce;
static int fails = 0;
static void check (bool ok, const char* n) { std::printf ("%s %s\n", ok ? "ok   " : "FEHLER", n); if (! ok) ++fails; }

// Ein Akkord aus gefilterten Saegezaehnen, Attack und Release in Sekunden
static void chord (AudioBuffer<float>& b, double sr, double at, double len, std::initializer_list<int> notes, double att, double rel, float g = 0.12f)
{
    for (int nt : notes)
    {
        const double f = 440.0 * std::pow (2.0, (nt - 69) / 12.0);
        for (int i = (int) (at * sr); i < jmin (b.getNumSamples(), (int) ((at + len + rel) * sr)); ++i)
        {
            const double t = i / sr - at;
            double e = jmin (1.0, t / att); if (t > len) e *= std::exp (-5.0 * (t - len) / rel);
            double s = 0; for (int h = 1; h <= 8; ++h) s += std::sin (2 * MathConstants<double>::pi * f * h * t + nt * h) / (h * h);
            for (int c = 0; c < 2; ++c) b.addSample (c, i, (float) (s * e * g));
        }
    }
}
static void feed (KeeperProcessor& p, const AudioBuffer<float>& in, MidiBuffer* first = nullptr)
{
    AudioBuffer<float> b (2, 512); MidiBuffer none;
    for (int i = 0; i + 512 <= in.getNumSamples(); i += 512)
    {
        for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, in, c, i, 512);
        MidiBuffer m; if (i == 0 && first) m = *first;
        p.processBlock (b, m);
        if ((i / 512) % 3 == 0) p.tick();
    }
    p.tick();
}
static float play (KeeperProcessor& p, int blocks, MidiBuffer m = {})
{
    AudioBuffer<float> b (2, 512); float last = 0;
    for (int i = 0; i < blocks; ++i) { b.clear(); p.processBlock (b, m); m.clear(); last = b.getMagnitude (0, 512); }
    return last;
}
int main()
{
    ScopedJuceInitialiser_GUI gui;
    const double sr = 48000.0;
    const std::initializer_list<int> A { 48, 55, 60, 63 }, B { 44, 51, 56, 60 }, C { 46, 53, 58, 62 }, D { 43, 50, 55, 58 };
    struct Case { const char* n; double att, rel, len; };
    for (auto k : { Case { "kurze Stabs", 0.003, 0.1, 0.3 }, Case { "Pad, 80 ms Attack", 0.08, 0.4, 1.4 }, Case { "weiches Pad, 300 ms Attack", 0.3, 0.8, 1.4 },
                    Case { "gebunden, langer Ausklang", 0.02, 2.5, 1.5 } })
    {
        AudioBuffer<float> in (2, (int) (sr * 9)); in.clear();
        const double t[4] { 0.5, 2.0, 3.5, 5.0 };
        chord (in, sr, t[0], k.len, A, k.att, k.rel); chord (in, sr, t[1], k.len, B, k.att, k.rel);
        chord (in, sr, t[2], k.len, C, k.att, k.rel); chord (in, sr, t[3], k.len, D, k.att, k.rel);
        KeeperProcessor p; p.setPlayConfigDetails (2, 2, sr, 512); p.prepareToPlay (sr, 512);
        if (k.att > 0.2) p.set ("sens", 0.75f);
        feed (p, in);
        std::printf ("      %s:", k.n);
        const double base = p.slices.empty() ? 0.0 : t[0] - p.slices[0].start / sr;   // Band startet erst bei Ton
        bool good = p.slices.size() == 4;
        for (size_t i = 0; i < p.slices.size(); ++i)
        {
            const double at = p.slices[i].start / sr + base;
            std::printf (" %.3f-%.3f", at, p.slices[i].end / sr + base);
            const double want = k.len + k.rel < 0.45 ? 0.5 + 1.4 * (double) i : t[i];   // Stabs: Band pausiert je 0.1 s
            if (i < 4 && std::abs (at - want) > (k.att > 0.2 ? 0.2 : 0.06)) good = false;
        }
        for (float s : { 0.2f, 0.35f, 0.65f, 0.8f }) std::printf ("  s%.2f:%d", s, (int) p.tape.slices (s).size());
        if (std::getenv ("FLUX")) { std::printf ("\n"); for (int f = 0; f < 700; ++f) if (p.tape.fluxAt (f) > 0.25f) std::printf (" %d:%.2f", f, p.tape.fluxAt (f)); }
        std::printf ("\n");
        check (good, k.n);
    }
    // Danis Beispiel: gut, schlecht, schlecht, gut. KEEP per Pedal waehrend Akkord 1 und 4
    KeeperProcessor p; p.setPlayConfigDetails (2, 2, sr, 512); p.prepareToPlay (sr, 512);
    check (! p.getPluginHasMainInput() && p.getBusCount (true) == 1, "Eingang ist ein Sidechain");
    int nr = 0;
    for (auto& ch : { A, B, C, D })
    {
        AudioBuffer<float> on (2, 512 * 56); on.clear(); chord (on, sr, 0.0, 0.8, ch, 0.01, 0.2);
        AudioBuffer<float> all (2, (int) (sr * 1.5)); all.clear(); chord (all, sr, 0.0, 0.8, ch, 0.01, 0.2);
        AudioBuffer<float> rest (2, (int) (sr * 1.5) - 512 * 56); for (int c = 0; c < 2; ++c) rest.copyFrom (c, 0, all, c, 512 * 56, rest.getNumSamples());
        feed (p, on);
        MidiBuffer ped; ped.addEvent (MidiMessage::controllerEvent (1, 64, 127), 0); ped.addEvent (MidiMessage::controllerEvent (1, 64, 0), 100);
        feed (p, rest, nr == 0 || nr == 3 ? &ped : nullptr); ++nr;
    }
    { AudioBuffer<float> sil (2, (int) (sr * 2)); sil.clear(); feed (p, sil); }
    int kept = 0; for (int i = 0; i < 16; ++i) kept += p.getPad (i) != nullptr;
    for (auto& s : p.slices) std::printf ("      %.3f-%.3f Pad %d\n", s.start / sr, s.end / sr, s.pad + 1);
    check (p.slices.size() == 4 && kept == 2 && p.getPad (0) && p.getPad (1) && p.slices[0].pad == 0 && p.slices[3].pad == 1 && p.slices[1].pad < 0,
           "gut, schlecht, schlecht, gut: Akkord 1 auf Pad 1, Akkord 4 auf Pad 2");
    check (p.tape.paused(), "Band haelt bei Stille an");
    const auto h = p.tape.head(); play (p, 200); check (p.tape.head() == h, "Stille braucht kein Band");

    // Spielen: HOLD, TRIGGER, Huellkurve
    MidiBuffer on, off; on.addEvent (MidiMessage::noteOn (1, 36, 1.0f), 0); off.addEvent (MidiMessage::noteOff (1, 36), 0);
    const float held = play (p, 30, on), rel = play (p, 12, off);
    check (held > 0.02f && rel < 0.001f, "HOLD: klingt beim Halten, stoppt beim Loslassen");
    p.padDown (0, 1.0f); const float mh = play (p, 30); p.padUp (0); const float mr = play (p, 12);
    check (mh > 0.02f && mr < 0.001f, "HOLD auch mit der Maus");
    p.set ("hold", 0.0f); play (p, 5, on); const float tr = play (p, 25, off);
    check (tr > 0.02f, "TRIGGER spielt aus"); play (p, 200); p.set ("hold", 1.0f);
    p.set (KeeperIds::pad (0, "own"), 1.0f); p.set (KeeperIds::pad (0, "d"), 60.0f); p.set (KeeperIds::pad (0, "s"), 0.0f);
    MidiBuffer on2, off2; on2.addEvent (MidiMessage::noteOn (1, 37, 1.0f), 0); off2.addEvent (MidiMessage::noteOff (1, 37), 0);
    const float own = play (p, 30, on); play (p, 20, off); const float all = play (p, 30, on2); play (p, 20, off2);
    check (own < 0.002f && all > 0.02f, "eigene Huellkurve wirkt nur auf ihr Pad");

    // AUTO SELECT: das per MIDI gespielte Pad erscheint rechts
    {
        std::unique_ptr<AudioProcessorEditor> e (p.createEditor());
        MidiBuffer m4; m4.addEvent (MidiMessage::noteOn (1, 39, 1.0f), 0);
        p.uiPad = 0; play (p, 2, m4); MessageManager::getInstance()->runDispatchLoopUntil (200);
        check (p.uiPad == 3, "AUTO SELECT springt auf das gespielte Pad");
        p.set ("follow", 0.0f); p.uiPad = 0; play (p, 2, m4); MessageManager::getInstance()->runDispatchLoopUntil (200);
        check (p.uiPad == 0, "AUTO SELECT aus: Auswahl bleibt"); p.set ("follow", 1.0f);
    }
    // Pads sind Kopien
    const float before = p.getPad (0)->audio.getMagnitude (0, p.getPad (0)->audio.getNumSamples());
    p.clearTape();
    check (p.slices.empty() && p.getPad (0) != nullptr && p.getPad (0)->audio.getMagnitude (0, p.getPad (0)->audio.getNumSamples()) == before, "CLEAR TAPE laesst die Pads in Ruhe");
    p.keepLast(); check (p.message == "NOTHING PLAYED YET", "KEEP ohne Akkord meldet sich");

    MemoryBlock st; p.getStateInformation (st);
    { KeeperProcessor q; q.setPlayConfigDetails (2, 2, sr, 512); q.prepareToPlay (sr, 512); q.setStateInformation (st.getData(), (int) st.getSize());
      check (q.getPad (0) && q.getPad (1) && ! q.getPad (2) && q.val (KeeperIds::pad (0, "own")) > 0.5f, "Projekt speichern und laden"); }
    const File w = p.exportPad (1); check (w.existsAsFile() && w.getSize() > 10000, "Pad als WAV");
    p.swapPads (1, 5); check (! p.getPad (1) && p.getPad (5), "Pads tauschen"); p.swapPads (1, 5);

    // Datei aufs Band, eigene Markierung, 16 Pads voll
    {
        AudioBuffer<float> f (2, (int) (44100 * 10)); f.clear(); for (int i = 0; i < 20; ++i) chord (f, 44100, i * 0.5, 0.3, i % 2 ? A : C, 0.004, 0.1);
        File t = File::getSpecialLocation (File::tempDirectory).getChildFile ("keeper-test.wav"); t.deleteFile();
        WavAudioFormat wf; std::unique_ptr<AudioFormatWriter> wr (wf.createWriterFor (new FileOutputStream (t), 44100, 2, 24, {}, 0)); wr->writeFromAudioSampleBuffer (f, 0, f.getNumSamples()); wr.reset();
        check (p.loadFile (t), "Datei laden"); std::printf ("      %d Akkorde aus der Datei (20 gespielt)\n", (int) p.slices.size());
        for (auto& s : p.slices) std::printf (" %.2f", (s.start - p.slices[0].start) / sr); std::printf ("\n");
        check (p.slices.size() == 20, "alle Akkorde der Datei gefunden");
        const auto a = p.slices[2].start + 5000; check (p.addManual (a, a + 20000), "eigene Markierung");
        bool found = false; for (auto& s : p.slices) if (s.manual) { found = p.keepSlice (s.start, 9) == 9; break; } check (found, "Markierung auf Pad 10");
        std::vector<int64> ids; for (auto& s : p.slices) if (! s.manual) ids.push_back (s.start);
        for (auto s : ids) p.keepSlice (s);
        check (p.nextFreePad() < 0 && p.message == "ALL PADS FULL", "alle Pads voll");
    }
    // Drums mit Abstand (Nord Drum): Kick, Snare, Hat, Tom, Rim, Cowbell. Kit bauen und ziehen
    {
        Random rnd (7); AudioBuffer<float> f (2, (int) (sr * 7)); f.clear();
        auto hit = [&] (double at, double f0, double sweep, double dec, float noise, float g)
        {
            double ph = 0; for (int i = 0; i < (int) (sr * dec * 6); ++i)
            {
                const double t = i / sr, e = std::exp (-t / dec); ph += (f0 + sweep * std::exp (-t / 0.02)) / sr;
                const float v = g * (float) e * ((1 - noise) * (float) std::sin (MathConstants<double>::twoPi * ph) + noise * (rnd.nextFloat() * 2 - 1));
                const int k = (int) (at * sr) + i; if (k < f.getNumSamples()) for (int c = 0; c < 2; ++c) f.addSample (c, k, v);
            }
        };
        struct H { double f0, sw, dec; float n, g; }; const H h[6] { { 48, 160, 0.12, 0.02f, 0.8f }, { 190, 60, 0.06, 0.6f, 0.5f }, { 8000, 0, 0.02, 1.0f, 0.15f }, { 95, 50, 0.2, 0.05f, 0.6f }, { 1700, 0, 0.012, 0.2f, 0.4f }, { 560, 0, 0.09, 0.0f, 0.3f } };
        for (int i = 0; i < 12; ++i) hit (0.2 + i * 0.5, h[i % 6].f0, h[i % 6].sw, h[i % 6].dec, h[i % 6].n, h[i % 6].g * (i < 6 ? 1.0f : 0.35f));
        KeeperProcessor q; q.setPlayConfigDetails (2, 2, sr, 512); q.prepareToPlay (sr, 512); feed (q, f);
        std::printf ("      Drums:"); bool ok = q.slices.size() == 12; const double b0 = q.slices.empty() ? 0 : 0.2 - q.slices[0].start / sr;
        for (size_t i = 0; i < q.slices.size(); ++i) { const double at = q.slices[i].start / sr + b0; std::printf (" %.3f(%.2f)", at, (q.slices[i].end - q.slices[i].start) / sr); if (std::abs (at - 0.2 - 0.5 * (double) i) > 0.005) ok = false; }
        std::printf ("\n"); check (ok, "12 Drum-Schlaege, auch leise, genau geschnitten");
        AudioBuffer<float> sil (2, (int) (sr * 2)); sil.clear(); feed (q, sil);
        check (q.keepAll() == 12 && q.getPad (11) && ! q.getPad (12) && q.slices[7].pad == 7, "KEEP ALL: der Reihe nach auf Pad 1 bis 12");
        const auto k1 = q.exportKit(), k2 = q.exportKit();
        check (k1.size() == 12 && k2.size() == 12 && k1[0] != k2[0] && File (k1[0]).existsAsFile() && File (k1[11]).getFileName() == "Keeper 12.wav", "Kit als 12 WAVs, nie ueberschrieben");
        AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (File (k1[0]))); AudioBuffer<float> a (2, 480); r->read (&a, 0, 480, 0, true, true);
        check (a.getMagnitude (0, 480) > 0.2f, "Kick sitzt am Dateianfang");
        File (k1[0]).getParentDirectory().deleteRecursively(); File (k2[0]).getParentDirectory().deleteRecursively();
    }
    // lange laufen lassen: Ring laeuft ueber
    {
        KeeperProcessor q; q.setPlayConfigDetails (2, 2, sr, 512); q.prepareToPlay (sr, 512);
        AudioBuffer<float> f (2, (int) (sr * 10)); f.clear(); for (int i = 0; i < 10; ++i) chord (f, sr, i, 0.6, i % 2 ? A : B, 0.01, 0.2);
        for (int r = 0; r < 15; ++r) feed (q, f);
        std::printf ("      nach 150 s: %d Akkorde\n", (int) q.slices.size());
        check (q.slices.size() >= 116 && q.slices.size() <= 121, "Band laeuft ueber zwei Minuten sauber weiter");
        const auto t0 = Time::getMillisecondCounterHiRes(); for (int i = 0; i < 50; ++i) q.tape.slices (0.5f);
        std::printf ("      Auswertung voll: %.2f ms\n", (Time::getMillisecondCounterHiRes() - t0) / 50.0);
    }
    // Bilder
    auto shot = [] (KeeperProcessor& q, const char* n)
    {
        std::unique_ptr<AudioProcessorEditor> e (q.createEditor());
        auto im = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
        FileOutputStream o (File::getCurrentWorkingDirectory().getChildFile (n)); o.setPosition (0); o.truncate(); PNGImageFormat().writeImageToStream (im, o);
    };
    { KeeperProcessor q; q.setPlayConfigDetails (2, 2, sr, 512); q.prepareToPlay (sr, 512); play (q, 2); shot (q, "shot-empty.png"); }
    {
        KeeperProcessor q; q.setPlayConfigDetails (2, 2, sr, 512); q.prepareToPlay (sr, 512);
        AudioBuffer<float> f (2, (int) (sr * 15)); f.clear(); int i = 0;
        for (auto& c : { A, B, C, D, A, C, B, D, A, B }) { chord (f, sr, i * 1.4 + 0.1, 0.5 + 0.1 * (i % 4), c, 0.01, 0.5, i % 3 ? 0.12f : 0.17f); ++i; }
        feed (q, f);
        for (int k : { 0, 3, 4, 7 }) if (k < (int) q.slices.size()) q.keepSlice (q.slices[(size_t) k].start);
        q.uiPad = 1; q.set ("all_d", 300.0f); q.set ("all_s", 0.4f); q.set ("all_a", 8.0f); q.tick();
        q.set (KeeperIds::pad (2, "own"), 1.0f);
        shot (q, "shot-full.png");
    }
    // Bild fuer Handbuch und Webseite: Drums und Akkorde gemischt, das Band laeuft
    {
        KeeperProcessor q; q.setPlayConfigDetails (2, 2, sr, 512); q.prepareToPlay (sr, 512);
        AudioBuffer<float> f (2, (int) (sr * 15)); f.clear(); Random rnd (3);
        auto hit = [&] (double at, double f0, double sweep, double dec, float noise, float g)
        {
            double ph = 0; for (int i = 0; i < (int) (sr * dec * 6); ++i)
            {
                const double t = i / sr, e = std::exp (-t / dec); ph += (f0 + sweep * std::exp (-t / 0.02)) / sr;
                const float v = g * (float) e * ((1 - noise) * (float) std::sin (MathConstants<double>::twoPi * ph) + noise * (rnd.nextFloat() * 2 - 1));
                const int k = (int) (at * sr) + i; if (k < f.getNumSamples()) for (int c = 0; c < 2; ++c) f.addSample (c, k, v);
            }
        };
        hit (0.1, 48, 160, 0.16, 0.02f, 0.9f); hit (0.9, 190, 60, 0.09, 0.6f, 0.7f); hit (1.5, 8000, 0, 0.04, 1.0f, 0.4f); hit (2.1, 95, 50, 0.2, 0.05f, 0.7f);
        chord (f, sr, 3.0, 0.5, A, 0.005, 0.5, 0.17f); chord (f, sr, 4.4, 0.35, B, 0.005, 0.3, 0.13f); chord (f, sr, 5.5, 0.7, C, 0.05, 0.6, 0.17f);
        hit (7.2, 560, 0, 0.12, 0.0f, 0.5f); hit (7.9, 190, 60, 0.13, 0.7f, 0.6f); hit (8.6, 8000, 0, 0.14, 1.0f, 0.35f);
        chord (f, sr, 9.6, 0.4, D, 0.005, 0.8, 0.16f); chord (f, sr, 11.2, 0.3, A, 0.005, 0.25, 0.12f); hit (12.1, 48, 160, 0.2, 0.02f, 0.9f); chord (f, sr, 13.0, 3.0, B, 0.02, 0.5, 0.17f);
        feed (q, f);
        std::printf ("      Bild: %d Slices\n", (int) q.slices.size());
        const int to[14] { 0, 2, 6, 5, 8, -1, 9, 4, -1, 7, 10, -1, -1, -1 };
        for (int k = 0; k < 14 && k < (int) q.slices.size(); ++k) if (to[k] >= 0) q.keepSlice (q.slices[(size_t) k].start, to[k]);
        q.uiPad = 8; q.set ("all_d", 300.0f); q.set ("all_s", 0.4f); q.set ("all_a", 8.0f); q.set ("all_r", 180.0f);
        q.set (KeeperIds::pad (9, "own"), 1.0f); q.set (KeeperIds::pad (8, "end"), 0.92f);
        q.tick(); q.messageTicks = 0;
        std::unique_ptr<AudioProcessorEditor> e (q.createEditor());
        auto im = e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f);
        FileOutputStream o (File::getCurrentWorkingDirectory().getChildFile ("shot-site.png")); o.setPosition (0); o.truncate(); PNGImageFormat().writeImageToStream (im, o);
    }
    std::printf ("\n%s\n", fails ? "FEHLER" : "ALLE TESTS OK");
    return fails;
}
