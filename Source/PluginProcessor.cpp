#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;
using namespace KeeperIds;

AudioProcessorValueTreeState::ParameterLayout KeeperProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    // seit 1.1 dabei: hoeherer Hinweis, damit Audio Units die alten Parameter in ihrer Reihenfolge lassen
    auto pid = [] (const String& s)
    {
        const bool neu = StringArray { "mode", "grid", "bpm", "snap", "shift", "keys", "norm" }.contains (s) || s.endsWith ("_choke");
        return ParameterID { s, neu ? 2 : 1 };
    };
    auto ms = [] (float v, int) { return v < 1000.0f ? String (v, v < 10.0f ? 1 : 0) + " ms" : String (v * 0.001f, 2) + " s"; };
    auto pct = [] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; };
    auto db = [] (float v, int) { return v <= -59.9f ? String ("-inf") : String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB"; };
    auto st = [] (float v, int) { return (v >= 0.005f ? "+" : "") + String (std::abs (v) < 0.005f ? 0.0f : v, 2) + " st"; };
    auto range = [] (float a, float b, float mid) { NormalisableRange<float> r (a, b); r.setSkewForCentre (mid); return r; };
    auto F = [&] (const String& id, const String& n, NormalisableRange<float> r, float def, std::function<String (float, int)> f)
    { l.add (std::make_unique<AudioParameterFloat> (pid (id), n, r, def, AudioParameterFloatAttributes().withStringFromValueFunction (f))); };
    auto B = [&] (const String& id, const String& n, bool def) { l.add (std::make_unique<AudioParameterBool> (pid (id), n, def)); };

    auto C = [&] (const String& id, const String& n, const StringArray& c, int def) { l.add (std::make_unique<AudioParameterChoice> (pid (id), n, c, def)); };

    B ("listen", "Listen", true);
    B ("keep", "Keep", false);
    F ("sens", "Sensitivity", { 0.0f, 1.0f }, 0.5f, pct);
    C ("mode", "Slice By", { "Hits", "Grid" }, 0);
    C ("grid", "Grid", { "4 BARS", "2 BARS", "1 BAR", "1/2", "1/4", "1/8", "1/16", "4 PARTS", "8 PARTS", "16 PARTS", "32 PARTS" }, 2);
    F ("bpm", "BPM", { 50.0f, 200.0f }, 120.0f, [] (float v, int) { return String (v, 2); });
    B ("snap", "Snap To Hits", true);
    F ("shift", "Grid Shift", { -100.0f, 100.0f }, 0.0f, [] (float v, int) { return (v >= 0.05f ? "+" : "") + String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " ms"; });
    B ("hold", "Hold", true);
    B ("mono", "Mono", false);
    B ("follow", "Auto Select", true);
    B ("keys", "Keys", false);
    B ("norm", "Normalize Export", false);
    F ("vel", "Velocity", { 0.0f, 1.0f }, 0.5f, pct);
    F ("out", "Output", { -24.0f, 12.0f }, 0.0f, db);
    auto env = [&] (std::function<String (const char*)> id, const String& n)
    {
        F (id ("a"), n + "Attack",  range (0.5f, 2000.0f, 60.0f), 2.0f, ms);
        F (id ("d"), n + "Decay",   range (5.0f, 5000.0f, 500.0f), 500.0f, ms);
        F (id ("s"), n + "Sustain", { 0.0f, 1.0f }, 1.0f, pct);
        F (id ("r"), n + "Release", range (2.0f, 5000.0f, 250.0f), 60.0f, ms);
    };
    env ([] (const char* c) { return "all_" + String (c); }, "All ");
    for (int i = 0; i < numPads; ++i)
    {
        const String n = "Pad " + String (i + 1) + " ";
        B (pad (i, "own"), n + "Own Envelope", false);
        env ([i] (const char* c) { return pad (i, c); }, n);
        F (pad (i, "pitch"), n + "Pitch", { -24.0f, 24.0f }, 0.0f, st);
        F (pad (i, "level"), n + "Level", { -60.0f, 12.0f }, 0.0f, db);
        F (pad (i, "start"), n + "Start", { 0.0f, 1.0f }, 0.0f, pct);
        F (pad (i, "end"), n + "End", { 0.0f, 1.0f }, 1.0f, pct);
        C (pad (i, "choke"), n + "Choke", { "Off", "1", "2", "3", "4" }, 0);
    }
    l.add (std::make_unique<AudioParameterChoice> (pid ("theme"), "Theme", StringArray { "Init", "Light Gray", "Dark", "Colorblind" }, 0));
    return l;
}

KeeperProcessor::KeeperProcessor()
    : AudioProcessor (BusesProperties().withInput ("Sidechain", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KEEPER", createLayout())
{
    formats.registerBasicFormats();
    Sinc::get();   // Tabellen jetzt bauen, nicht im Audio-Thread
    locked.fill (true);
    auto P = [this] (const String& id) { return apvts.getRawParameterValue (id); };
    pA = P ("all_a"); pD = P ("all_d"); pS = P ("all_s"); pR = P ("all_r");
    pHold = P ("hold"); pMono = P ("mono"); pListen = P ("listen"); pKeep = P ("keep"); pOut = P ("out"); pVel = P ("vel"); pKeys = P ("keys");
    for (int i = 0; i < numPads; ++i)
        pp[(size_t) i] = { P (pad (i, "own")), P (pad (i, "a")), P (pad (i, "d")), P (pad (i, "s")), P (pad (i, "r")),
                           P (pad (i, "pitch")), P (pad (i, "level")), P (pad (i, "start")), P (pad (i, "end")), P (pad (i, "choke")) };
    startTimerHz (30);
}

KeeperProcessor::~KeeperProcessor() { stopTimer(); }

bool KeeperProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    if (l.getMainOutputChannelSet() != AudioChannelSet::stereo()) return false;
    const auto in = l.getMainInputChannelSet();
    return in.isDisabled() || in == AudioChannelSet::stereo() || in == AudioChannelSet::mono();
}

void KeeperProcessor::set (const String& id, float v)
{
    if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
}

void KeeperProcessor::prepareToPlay (double rate, int)
{
    sr = rate;
    tape.prepare (rate);
    for (auto& v : voices) v.active = false;
}

//==============================================================================
// Audio-Thread
void KeeperProcessor::start (int p, int note, float vel, const SoundPtr& s, bool keys)
{
    if (s == nullptr || s->audio.getNumSamples() < 8) return;
    const bool mono = pMono->load() > 0.5f;
    const int group = p >= 0 ? roundToInt (pp[(size_t) p].choke->load()) : 0;
    for (auto& v : voices)
    {
        if (! v.active) continue;
        // dasselbe Pad schneidet sich selbst ab, bei KEYS nur dieselbe Taste
        const bool self = v.pad == p && (! keys || v.note == note);
        const bool choked = group > 0 && v.pad >= 0 && v.pad != p && roundToInt (pp[(size_t) v.pad].choke->load()) == group;
        if (mono || self || choked || v.pad < 0) v.killing = true;
    }
    Voice* slot = nullptr;
    for (auto& v : voices) if (! v.active) { slot = &v; break; }
    if (slot == nullptr) { slot = &voices[0]; for (auto& v : voices) if (v.age > slot->age) slot = &v; }
    auto& v = *slot;
    const double len = s->audio.getNumSamples();
    v = {};
    v.active = true; v.pad = p; v.note = note; v.snd = s; v.vel = vel;
    v.semis = keys ? jlimit (-48, 48, note - 60) : 0;   // C3 = Originalhoehe
    if (p >= 0)
    {
        const auto& q = pp[(size_t) p];
        v.pos = std::floor (q.start->load() * len);
        v.end = jmin (len, jmax (v.pos + 64.0, q.end->load() * len));
        padHits[(size_t) p].fetch_add (1);
    }
    else v.end = len;
}

void KeeperProcessor::stop (int p, int note)
{
    if (p >= 0 && pHold->load() < 0.5f) return;   // TRIGGER: spielt aus
    for (auto& v : voices) if (v.active && v.pad == p && v.note == note) v.released = true;
}

void KeeperProcessor::render (AudioBuffer<float>& out, int from, int n)
{
    if (n <= 0) return;
    const float fsr = (float) sr, killStep = 1.0f / (0.004f * fsr);
    for (auto& v : voices)
    {
        if (! v.active) continue;
        EnvP e { 1.0f, 100.0f, 1.0f, 15.0f };
        float gain = v.vel; double step = v.snd->rate / sr;
        if (v.pad >= 0)
        {
            const auto& q = pp[(size_t) v.pad];
            if (q.own->load() > 0.5f) e = { q.a->load(), q.d->load(), q.s->load(), q.r->load() };
            else                      e = { pA->load(), pD->load(), pS->load(), pR->load() };
            gain *= Decibels::decibelsToGain (q.level->load(), -59.9f);
            step *= std::exp2 (((double) q.pitch->load() + v.semis) / 12.0);
        }
        const float up = 1.0f / jmax (1.0f, e.a * 0.001f * fsr);
        const float dn = 1.0f - std::exp (-3.0f / jmax (1.0f, e.d * 0.001f * fsr));   // nach DECAY sind 95 % geschafft
        const float rel = std::exp (-6.9f / jmax (1.0f, e.r * 0.001f * fsr));         // nach RELEASE -60 dB
        const float tail = (float) (v.snd->rate * 0.005);
        const auto& a = v.snd->audio;
        const float *L = a.getReadPointer (0), *R = a.getReadPointer (1);
        const int last = a.getNumSamples() - 1;
        const float* tab = Sinc::get().table (step);
        const bool direct = step == 1.0 && v.pos == std::floor (v.pos);   // unveraendert: Sample fuer Sample
        float *oL = out.getWritePointer (0, from), *oR = out.getWritePointer (1, from);
        for (int i = 0; i < n; ++i)
        {
            const int ip = (int) v.pos;
            if (v.pos >= v.end || ip >= last) { v.active = false; break; }
            if (v.released) v.stage = 2;
            if (v.stage == 0) { v.env += up; if (v.env >= 1.0f) { v.env = 1.0f; v.stage = 1; } }
            else if (v.stage == 1) v.env += (e.s - v.env) * dn;
            else { v.env *= rel; if (v.env < 0.0005f) { v.active = false; break; } }
            if (v.stage == 1 && e.s < 0.0005f && v.env < 0.0005f) { v.active = false; break; }
            if (v.killing) { v.kill -= killStep; if (v.kill <= 0.0f) { v.active = false; break; } }
            float sl, sr2;
            if (direct) { sl = L[ip]; sr2 = R[ip]; }
            else Sinc::read (tab, L, R, last + 1, v.pos, sl, sr2);
            const float g = gain * v.env * v.kill * jmin (1.0f, (float) (v.end - v.pos) / tail);
            oL[i] += g * sl;
            oR[i] += g * sr2;
            v.pos += step; ++v.age;
        }
    }
}

void KeeperProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals nd;
    const int n = buffer.getNumSamples();
    {
        // Sidechain zuerst lesen: Ein- und Ausgang teilen sich den Speicher
        auto* bus = getBus (true, 0);
        const bool on = bus != nullptr && bus->isEnabled() && getTotalNumInputChannels() > 0;
        hasInput.store (on);
        if (on && n > 0)
        {
            const float* l = buffer.getReadPointer (0);
            const float* r = getTotalNumInputChannels() > 1 ? buffer.getReadPointer (1) : l;
            HostTime ht;
            if (auto* ph = getPlayHead())
                if (auto po = ph->getPosition())
                {
                    ht.bpm = po->getBpm().orFallback (0.0);
                    ht.ppq = po->getPpqPosition().orFallback (0.0);
                    ht.playing = po->getIsPlaying() && ht.bpm > 0.0 && po->getPpqPosition().hasValue();
                    hostBpm.store (ht.bpm);
                }
            tape.write (l, r, n, pListen->load() > 0.5f, ht);
            inPeak.store (jmax (inPeak.load() * 0.9f, FloatVectorOperations::findMaximum (l, n), -FloatVectorOperations::findMinimum (l, n),
                                FloatVectorOperations::findMaximum (r, n)));
        }
    }
    buffer.clear();
    {
        SpinLock::ScopedTryLockType sl (padLock);
        if (sl.isLocked()) audioPads = pads;
    }
    {
        SpinLock::ScopedTryLockType sl (eventLock);
        if (sl.isLocked())
        {
            for (int i = 0; i < numEvents; ++i)
            {
                auto& e = events[(size_t) i];
                if (e.type == 0) start (e.pad, -2, e.vel, audioPads[(size_t) e.pad]);
                if (e.type == 1) stop (e.pad, -2);
                if (e.type == 2) start (-1, -2, 0.9f, e.snd);
                if (e.type == 3) stop (-1, -2);
                e.snd = nullptr;
            }
            numEvents = 0;
        }
    }
    const float kp = pKeep->load();
    if (kp > 0.5f && lastKeepParam <= 0.5f) keepRequests.fetch_add (1);
    lastKeepParam = kp;

    int done = 0;
    const bool keys = pKeys->load() > 0.5f;
    keyRange.process (midi);
    const int firstNote = keyRange.note(), keepNote = firstNote - 1;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        const int at = jlimit (0, n, meta.samplePosition);
        render (buffer, done, at - done);
        done = jmax (done, at);
        const int p = m.getNoteNumber() - firstNote;
        if (m.isNoteOn())
        {
            const float vel = 1.0f - pVel->load() * (1.0f - m.getFloatVelocity());
            if (keys) { const int k = keysPad.load(); start (k, m.getNoteNumber(), vel, audioPads[(size_t) k], true); }
            else if (m.getNoteNumber() == keepNote) keepRequests.fetch_add (1);
            else if (isPositiveAndBelow (p, numPads))
            {
                midiHit.store (((midiHit.load() / numPads + 1) & 0xffffff) * numPads + p);
                start (p, m.getNoteNumber(), vel, audioPads[(size_t) p]);
            }
        }
        else if (m.isNoteOff())
        {
            // auch Tasten loslassen, die vor dem Umschalten oder auf einem anderen Pad gedrueckt wurden
            if (pHold->load() > 0.5f) for (auto& v : voices) if (v.active && v.note == m.getNoteNumber()) v.released = true;
        }
        else if (m.isController() && m.getControllerNumber() == 64)
        {
            const bool d = m.getControllerValue() >= 64;   // Fusspedal = KEEP
            if (d && ! pedalDown) keepRequests.fetch_add (1);
            pedalDown = d;
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff()) for (auto& v : voices) v.released = true;
    }
    render (buffer, done, n - done);
    const float g = Decibels::decibelsToGain (pOut->load());
    buffer.applyGainRamp (0, n, outGain, g);
    outGain = g;
    outPeak.store (jmax (outPeak.load() * 0.9f, buffer.getMagnitude (0, n)));
}

//==============================================================================
// Message-Thread
void KeeperProcessor::send (Event e)
{
    SpinLock::ScopedLockType sl (eventLock);
    if (numEvents < (int) events.size()) events[(size_t) numEvents++] = std::move (e);
}
void KeeperProcessor::padDown (int p, float vel) { send ({ 0, p, vel, nullptr }); }
void KeeperProcessor::padUp (int p) { send ({ 1, p, 0.0f, nullptr }); }
void KeeperProcessor::previewOff() { send ({ 3, -1, 0.0f, nullptr }); }
void KeeperProcessor::remember (const SoundPtr& s) { if (s != nullptr) alive.push_back (s); }

const TapeSlice* KeeperProcessor::find (int64 at) const
{
    const TapeSlice* best = nullptr;
    for (auto& s : slices)
        if (std::abs (s.start - at) < (int64) (tape.rate() * 0.02) && (best == nullptr || std::abs (s.start - at) < std::abs (best->start - at))) best = &s;
    return best;
}

std::shared_ptr<PadSound> KeeperProcessor::grabSlice (const TapeSlice& s) const
{
    auto snd = std::make_shared<PadSound>();
    snd->audio = tape.copy (s.start, s.end);
    snd->rate = tape.rate();
    snd->tapeStart = s.start;
    snd->tapeGen = tape.generation();
    return snd;
}

void KeeperProcessor::previewOn (int64 at)
{
    if (auto* s = find (at))
    {
        SoundPtr c = grabSlice (*s);
        remember (c);
        send ({ 2, -1, 1.0f, c });
    }
}

GridSpec KeeperProcessor::gridSpec() const
{
    static constexpr double beats[] { 16, 8, 4, 2, 1, 0.5, 0.25 };
    static constexpr int parts[] { 4, 8, 16, 32 };
    const int g = roundToInt (val ("grid"));
    GridSpec s;
    if (g < 7) s.beats = beats[g]; else s.parts = parts[jmin (3, g - 7)];
    s.bpm = val ("bpm"); s.snap = val ("snap") > 0.5f; s.shiftMs = val ("shift"); s.origin = fileOrigin;
    return s;
}

void KeeperProcessor::detectBpm()
{
    const auto an = tape.getAnchors();
    int64 to = tape.head();
    for (int i = (int) an.size(); --i >= 0;)
    {
        const auto& a = an[(size_t) i];
        if (a.kind != TapeAnchor::host && to > jmax (a.pos, tape.begin()))
        {
            double phase = 0.0;
            const double bpm = tape.detectTempo (jmax (a.pos, tape.begin()), to, phase);
            if (bpm > 0.0)
            {
                set ("bpm", (float) bpm);
                if (a.kind == TapeAnchor::file)
                {
                    // die Eins: der Schlag, der dem ersten Anschlag am naechsten liegt
                    const auto first = tape.slices (0.6f);
                    double at = (double) a.pos;
                    for (auto& s : first) if (s.start >= a.pos) { at = (double) s.start; break; }
                    const double beat = 60.0 / bpm * tape.rate();
                    // Schlag oder Offbeat? Die Kick ist lauter als die Hat dazwischen, sonst entscheidet der erste Anschlag
                    double onBeat = 1.0e-6, offBeat = 1.0e-6;
                    const int span = jmax (1, (int) (tape.rate() * 0.07) / Tape::blockSize);
                    const int64 b0 = jmax (a.pos, tape.begin());
                    int cnt = 0;
                    for (double q = phase + std::ceil (((double) b0 - phase) / beat) * beat; q + beat < (double) to && cnt < 600; q += beat, ++cnt)
                        for (int k = 0; k < span; ++k)
                        {
                            onBeat += tape.peak ((int64) q / Tape::blockSize + k);
                            offBeat += tape.peak ((int64) (q + beat * 0.5) / Tape::blockSize + k);
                        }
                    const double rel = (at - phase) / beat, dist = std::abs (rel - std::round (rel));
                    if (offBeat > onBeat * 1.15 || (onBeat < offBeat * 1.15 && dist > 0.25)) phase += beat * 0.5;
                    // fein: die Schlaege genau auf die Anschlaege legen
                    std::vector<double> off;
                    for (auto& x : first)
                    {
                        if (x.start < a.pos) continue;
                        const double d = ((double) x.start - phase) / beat, ms = (d - std::round (d)) * beat;
                        if (std::abs (ms) < tape.rate() * 0.06) off.push_back (ms);
                    }
                    if (off.size() > 3) { std::nth_element (off.begin(), off.begin() + (int) off.size() / 2, off.end()); phase += off[off.size() / 2]; }
                    fileOrigin = phase + std::round ((at - phase) / beat) * beat;
                }
                say (String (bpm, 1) + " BPM FOUND");
            }
            else say ("NO TEMPO FOUND, SET BPM BY HAND");
            dirty = true;
            return;
        }
        to = a.pos;
    }
    say ("THE GRID FOLLOWS YOUR DAW");
}

void KeeperProcessor::tick()
{
    if (messageTicks > 0) --messageTicks;
    ++ticks;
    keysPad.store (uiPad);
    const bool news = tape.analyse (12.0);
    const bool behind = tape.behind();
    if (loading && ! behind) { loading = false; dirty = true; detectBpm(); }
    const std::array<float, 6> now { val ("sens"), val ("mode"), val ("grid"), val ("bpm"), val ("snap"), val ("shift") };
    const bool busy = keepRequests.load() > 0 || waiting >= 0;
    if (((news || busy) && (! behind || ticks % 8 == 0)) || dirty || now != lastSet)
    {
        lastSet = now; dirty = false;
        slices = gridOn() ? tape.grid (gridSpec()) : tape.slices (now[0]);
        const int64 b = tape.begin();
        manual.erase (std::remove_if (manual.begin(), manual.end(), [b] (const TapeSlice& t) { return t.start < b; }), manual.end());
        slices.insert (slices.end(), manual.begin(), manual.end());
        std::sort (slices.begin(), slices.end(), [] (const TapeSlice& x, const TapeSlice& y) { return x.start < y.start; });
    }
    for (int k = keepRequests.exchange (0); k > 0; --k) keepLast();
    if (waiting >= 0)
    {
        if (auto* s = find (waiting))
        {
            if (! s->open) { const int64 w = s->start; const int p = waitingPad; waiting = -1; waitingPad = -1; keepSlice (w, p); }
        }
        else { waiting = -1; waitingPad = -1; }
    }
    for (auto& s : slices) s.pad = -1;
    for (int i = numPads; --i >= 0;)
        if (auto& q = pads[(size_t) i]) if (q->tapeStart >= 0 && q->tapeGen == tape.generation())
            if (auto* s = find (q->tapeStart)) const_cast<TapeSlice*> (s)->pad = i;
    // Toene freigeben, die niemand mehr spielt
    alive.erase (std::remove_if (alive.begin(), alive.end(), [] (const SoundPtr& p) { return p.use_count() == 1; }), alive.end());
}

int KeeperProcessor::randomize()
{
    std::vector<const TapeSlice*> pool;
    float loudest = 0.0f;
    auto level = [this] (const TapeSlice& s)
    {
        float pk = 0.0f;
        for (int64 b = s.start / Tape::blockSize + 1; b < s.end / Tape::blockSize; ++b) pk = jmax (pk, tape.peak (b));
        return pk;
    };
    std::vector<int> targets;
    for (int i = 0; i < numPads; ++i) if (pads[(size_t) i] == nullptr || ! locked[(size_t) i]) targets.push_back (i);
    if (targets.empty()) { say ("ALL PADS ARE KEPT. UNLOCK SOME FIRST"); return 0; }
    for (auto& s : slices) loudest = jmax (loudest, level (s));
    for (auto& s : slices)
    {
        const bool kept = s.pad >= 0 && locked[(size_t) s.pad];
        if (! s.open && ! kept && level (s) > loudest * 0.03f) pool.push_back (&s);
    }
    if (pool.empty()) { say ("NOTHING NEW ON THE TAPE"); return 0; }

    Undo u; u.pads = pads; u.locked = locked;
    for (int i = 0; i < numPads; ++i) { u.cut[(size_t) i * 2] = val (pad (i, "start")); u.cut[(size_t) i * 2 + 1] = val (pad (i, "end")); }
    undo.push_back (u);
    if (undo.size() > 20) undo.erase (undo.begin());

    auto& rnd = Random::getSystemRandom();
    for (size_t i = pool.size(); i > 1; --i) std::swap (pool[i - 1], pool[(size_t) rnd.nextInt ((int) i)]);
    int n = 0;
    auto neu = pads;
    for (int t : targets)
    {
        if (n >= (int) pool.size()) break;
        auto snd = grabSlice (*pool[(size_t) n++]);
        snd->file = "rnd_" + String::toHexString (Time::currentTimeMillis()) + "_" + String::toHexString (rnd.nextInt64()) + ".wav";   // geschrieben wird erst beim Speichern
        neu[(size_t) t] = snd;
        locked[(size_t) t] = false;
        set (pad (t, "start"), 0.0f); set (pad (t, "end"), 1.0f);
    }
    for (auto& s : neu) remember (s);
    { SpinLock::ScopedLockType sl (padLock); pads = neu; }
    ++version;
    say (String (n) + (n == 1 ? " RANDOM SOUND" : " RANDOM SOUNDS"));
    return n;
}

void KeeperProcessor::undoRandom()
{
    if (undo.empty()) { say ("NOTHING TO UNDO"); return; }
    const auto u = undo.back(); undo.pop_back();
    for (auto& s : pads) remember (s);
    for (auto& s : u.pads) remember (s);
    for (int i = 0; i < numPads; ++i) { set (pad (i, "start"), u.cut[(size_t) i * 2]); set (pad (i, "end"), u.cut[(size_t) i * 2 + 1]); }
    locked = u.locked;
    { SpinLock::ScopedLockType sl (padLock); pads = u.pads; }
    ++version;
}

void KeeperProcessor::keepLast()
{
    const TapeSlice* last = nullptr;
    for (auto& s : slices) if (! s.manual) last = &s;
    if (last == nullptr) { say ("NOTHING PLAYED YET"); return; }
    // liegt schon auf einem Pad: ein Wurf wird damit behalten, sonst nichts zu tun
    if (last->pad >= 0) { setLocked (last->pad, true); return; }
    keepSlice (last->start);
}

int KeeperProcessor::keepAll()
{
    std::vector<int64> ids;
    for (auto& s : slices) if (s.pad < 0 && ! s.manual && ! s.open) ids.push_back (s.start);
    int n = 0;
    const int first = nextFreePad();
    for (auto id : ids) { if (nextFreePad() < 0) break; if (keepSlice (id) >= 0) ++n; }
    if (first < 0) say ("ALL PADS FULL");
    else if (n == 0) say ("NOTHING NEW ON THE TAPE");
    else say (String (n) + (n == 1 ? " SOUND KEPT" : " SOUNDS KEPT") + (n < (int) ids.size() ? ", PADS FULL" : ""));
    if (n > 0) uiPad = first;
    return n;
}

int KeeperProcessor::nextFreePad() const
{
    for (int i = 0; i < numPads; ++i) if (pads[(size_t) i] == nullptr) return i;
    return -1;
}

int KeeperProcessor::keepSlice (int64 at, int p)
{
    auto* s = const_cast<TapeSlice*> (find (at));
    if (s == nullptr) return -1;
    if (s->open) { waiting = s->start; waitingPad = p; return -1; }   // klingt noch: wird behalten, sobald er zu Ende ist
    if (p < 0) p = nextFreePad();
    if (p < 0) { say ("ALL PADS FULL"); return -1; }
    auto snd = grabSlice (*s);
    const int len = snd->audio.getNumSamples();
    if (len < 8) return -1;
    int64 h = Time::currentTimeMillis();
    for (int i = 0; i < len; i += 37) h = h * 31 + (int64) (snd->audio.getSample (0, i) * 1.0e6f);
    snd->file = "keep_" + String::toHexString (h) + ".wav";
    writeWav (cacheDir().getChildFile (snd->file), snd->audio, snd->rate, true);
    put (p, snd);
    s->pad = p;
    uiPad = p;
    say ("KEPT ON PAD " + String (p + 1));
    return p;
}

void KeeperProcessor::put (int p, std::shared_ptr<PadSound> s)
{
    // Neuer Ton: Schnitt, Stimmung und eigene Huellkurve zurueck auf Anfang. CHOKE gehoert zum Pad und bleibt
    for (auto* w : { "own", "a", "d", "s", "r", "pitch", "level", "start", "end" })
        if (auto* q = apvts.getParameter (pad (p, w))) q->setValueNotifyingHost (q->getDefaultValue());
    if (s == nullptr) set (pad (p, "choke"), 0.0f);
    SoundPtr c = s;
    remember (c);
    remember (pads[(size_t) p]);
    {
        SpinLock::ScopedLockType sl (padLock);
        pads[(size_t) p] = c;
    }
    locked[(size_t) p] = true;
    ++version;
}

void KeeperProcessor::clearPad (int p) { put (p, nullptr); }

void KeeperProcessor::swapPads (int a, int b)
{
    if (a == b) return;
    for (auto* w : { "own", "a", "d", "s", "r", "pitch", "level", "start", "end", "choke" })
    {
        auto *x = apvts.getParameter (pad (a, w)), *y = apvts.getParameter (pad (b, w));
        const float vx = x->getValue(), vy = y->getValue();
        x->setValueNotifyingHost (vy); y->setValueNotifyingHost (vx);
    }
    SpinLock::ScopedLockType sl (padLock);
    std::swap (pads[(size_t) a], pads[(size_t) b]);
    std::swap (locked[(size_t) a], locked[(size_t) b]);
    ++version;
}

SoundPtr KeeperProcessor::getPad (int p) const { return isPositiveAndBelow (p, numPads) ? pads[(size_t) p] : nullptr; }

bool KeeperProcessor::addManual (int64 a, int64 b)
{
    if (b < a) std::swap (a, b);
    a = jmax (a, tape.begin()); b = jmin (b, tape.head());
    if (b - a < (int64) (tape.rate() * 0.03)) return false;
    TapeSlice t;
    t.start = a + tape.zeroCross (a, (int) (tape.rate() * 0.002));
    t.end = b; t.manual = true;
    for (auto& s : slices) if (s.start == t.start) ++t.start;   // Start ist der Name der Slice, muss eindeutig sein
    manual.push_back (t);
    dirty = true;
    tick();
    return true;
}

void KeeperProcessor::removeManual (int64 at)
{
    manual.erase (std::remove_if (manual.begin(), manual.end(), [at] (const TapeSlice& t) { return t.start == at; }), manual.end());
    dirty = true;
}

void KeeperProcessor::clearTape()
{
    tape.clear(); manual.clear(); waiting = -1; fileOrigin = -1.0; loading = false; dirty = true;
    tick();
}

bool KeeperProcessor::loadFile (const File& f)
{
    std::unique_ptr<AudioFormatReader> r (formats.createReaderFor (f));
    if (r == nullptr || r->lengthInSamples < 64 || tape.rate() <= 0.0) { say ("CAN'T READ THIS FILE"); return false; }
    const int len = (int) jmin (r->lengthInSamples, (int64) (r->sampleRate * (Tape::maxSeconds - 4.0)));
    AudioBuffer<float> in (2, len);
    r->read (&in, 0, len, 0, true, true);
    if (r->numChannels == 1) in.copyFrom (1, 0, in, 0, 0, len);
    in = Sinc::resample (in, r->sampleRate, tape.rate());
    const int g = tape.generation();
    tape.inject (in);
    if (g != tape.generation()) { manual.clear(); waiting = -1; }
    fileOrigin = -1.0; loading = dirty = true;
    if (r->lengthInSamples > (int64) len) say ("LONG FILE: FIRST 10 MINUTES LOADED");
    tick();
    return true;
}

File KeeperProcessor::cacheDir()
{
    auto d = File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile (
       #if JUCE_MAC
        "Application Support/"
       #endif
        "Dani Koenig/KEEPER/Samples");
    d.createDirectory();
    return d;
}

// ganz nach vorne, knapp unter Vollausschlag. Stille bleibt Stille
void KeeperProcessor::normalize (AudioBuffer<float>& b)
{
    const float pk = b.getMagnitude (0, b.getNumSamples());
    if (pk > 0.0005f) b.applyGain (Decibels::decibelsToGain (-0.3f) / pk);
}

// 24 Bit, im Projekt-Ordner und bei Pegeln ueber 0 dB 32 Bit Float: nichts geht verloren
File KeeperProcessor::writeWav (const File& f, const AudioBuffer<float>& b, double rate, bool exact) const
{
    if (b.getMagnitude (0, b.getNumSamples()) > 0.99999f) exact = true;
    f.deleteFile();
    WavAudioFormat wav;
    std::unique_ptr<OutputStream> os (f.createOutputStream());
    if (os == nullptr) return {};
    std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (os.get(), rate, 2, exact ? 32 : 24, {}, 0));
    if (w == nullptr) return {};
    os.release();
    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    return f;
}

// Bleibender Ordner: die DAW verweist auf diese Dateien, sie duerfen nie ueberschrieben werden
static File dragDir (const String& what)
{
    auto d = File::getSpecialLocation (File::userMusicDirectory).getChildFile ("KEEPER")
                 .getChildFile (what + " " + Time::getCurrentTime().formatted ("%Y-%m-%d %H.%M.%S")).getNonexistentSibling();
    d.createDirectory();
    return d;
}

File KeeperProcessor::exportSlice (int64 at)
{
    auto* s = find (at);
    if (s == nullptr) return {};
    auto b = tape.copy (s->start, s->end);
    const int n = b.getNumSamples(), fo = jmin (n / 2, (int) (tape.rate() * 0.005));
    b.applyGainRamp (0, jmin (n / 2, 48), 0.0f, 1.0f);
    b.applyGainRamp (n - fo, fo, 1.0f, 0.0f);
    if (val ("norm") > 0.5f) normalize (b);
    return writeWav (dragDir ("Slice").getChildFile ("Keeper Slice.wav"), b, tape.rate());
}

// Das Pad, wie es klingt: Schnitt, Stimmung, Lautstaerke und Huellkurve eingerechnet
StringArray KeeperProcessor::exportKit()
{
    StringArray files;
    File dir;
    for (int i = 0; i < numPads; ++i)
    {
        if (getPad (i) == nullptr) continue;
        if (dir == File()) dir = dragDir ("Kit");
        const File f = exportPad (i, dir);
        if (f.existsAsFile()) files.add (f.getFullPathName());
    }
    return files;
}

File KeeperProcessor::exportPad (int p, const File& folder)
{
    auto s = getPad (p);
    if (s == nullptr) return {};
    KeeperProcessor off;
    off.stopTimer();
    off.keyRange.set (KeyRange::standard);
    for (auto* q : getParameters())
        if (auto* a = dynamic_cast<AudioProcessorParameterWithID*> (q))
            if (auto* t = off.apvts.getParameter (a->paramID)) t->setValueNotifyingHost (q->getValue());
    off.set ("out", 0.0f); off.outGain = 1.0f;
    off.set ("hold", 0.0f);
    off.set ("keep", 0.0f);
    off.set ("keys", 0.0f);
    off.setPlayConfigDetails (2, 2, s->rate, 512);
    off.sr = s->rate;
    off.pads[(size_t) p] = s;
    const double sp = std::exp2 ((double) val (pad (p, "pitch")) / 12.0);
    const int n = (int) (s->audio.getNumSamples() * jmax (0.0f, val (pad (p, "end")) - val (pad (p, "start"))) / sp) + 16;
    AudioBuffer<float> out (2, n), b (2, 512);
    MidiBuffer m; m.addEvent (MidiMessage::noteOn (1, KeyRange::standard + p, 1.0f), 0);
    out.clear();
    for (int i = 0; i < n; i += 512)
    {
        b.clear();
        off.processBlock (b, m);
        m.clear();
        for (int c = 0; c < 2; ++c) out.copyFrom (c, i, b, c, 0, jmin (512, n - i));
    }
    // verklungen, bevor das Sample zu Ende ist: kein stiller Rest in der Datei
    if (val (val (pad (p, "own")) > 0.5f ? pad (p, "s") : String ("all_s")) < 0.0005f)
    {
        int e = n;
        while (e > 64 && std::abs (out.getSample (0, e - 1)) < 1.0e-6f && std::abs (out.getSample (1, e - 1)) < 1.0e-6f) --e;
        out.setSize (2, e, true);
    }
    if (val ("norm") > 0.5f) normalize (out);
    return writeWav ((folder == File() ? dragDir ("Pad") : folder).getChildFile ("Keeper " + String (p + 1).paddedLeft ('0', 2) + ".wav"), out, s->rate);
}

//==============================================================================
void KeeperProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("PADS"), nullptr);
    ValueTree t ("PADS");
    t.setProperty ("sel", uiPad, nullptr);
    t.setProperty ("keyBase", keyRange.note(), nullptr);
    std::array<SoundPtr, numPads> cp;
    { SpinLock::ScopedLockType sl (padLock); cp = pads; }
    for (int i = 0; i < numPads; ++i)
        if (auto& c = cp[(size_t) i])
        {
            t.setProperty ("f" + String (i), c->file, nullptr);
            t.setProperty ("k" + String (i), locked[(size_t) i], nullptr);
            const File f = cacheDir().getChildFile (c->file);
            if (! f.existsAsFile()) writeWav (f, c->audio, c->rate, true);
        }
    state.appendChild (t, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void KeeperProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto state = ValueTree::fromXml (*xml);
    if (! state.hasType (apvts.state.getType())) return;
    auto t = state.getChildWithName ("PADS");
    apvts.replaceState (state);
    uiPad = jlimit (0, numPads - 1, (int) t.getProperty ("sel", 0));
    keyRange.set (t.getProperty ("keyBase", KeyRange::standard));
    std::array<SoundPtr, numPads> neu;
    std::array<bool, numPads> lock; lock.fill (true);
    int missing = 0;
    for (int i = 0; i < numPads; ++i)
    {
        const String name = t.getProperty ("f" + String (i), String()).toString();
        if (name.isEmpty()) continue;
        std::unique_ptr<AudioFormatReader> r (formats.createReaderFor (cacheDir().getChildFile (File::createLegalFileName (name))));
        if (r == nullptr) { ++missing; continue; }
        auto s = std::make_shared<PadSound>();
        s->audio.setSize (2, (int) r->lengthInSamples);
        r->read (&s->audio, 0, (int) r->lengthInSamples, 0, true, true);
        s->rate = r->sampleRate; s->file = name;
        neu[(size_t) i] = s;
        lock[(size_t) i] = (bool) t.getProperty ("k" + String (i), true);
    }
    locked = lock;
    undo.clear();
    keysPad.store (uiPad);
    {
        SpinLock::ScopedLockType sl (padLock);
        for (auto& s : pads) remember (s);
        for (auto& s : neu) remember (s);
        pads = neu;
    }
    if (missing > 0) say (String (missing) + " SOUND FILES MISSING");
    ++version;
}

AudioProcessorEditor* KeeperProcessor::createEditor() { return new KeeperEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KeeperProcessor(); }
