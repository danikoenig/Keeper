#include "Tape.h"
#include <algorithm>
#include <cmath>
#include <complex>

using namespace juce;

void Tape::prepare (double sampleRate)
{
    if (sampleRate == sr && cap > 0) return;
    sr = sampleRate;
    resize (seconds);
}

void Tape::resize (double secs)
{
    SpinLock::ScopedLockType sl (writeLock);
    SpinLock::ScopedLockType sm (markLock);
    cap = (int) (sr * secs) / hop * hop;
    ++gen;
    ring.setSize (2, cap);
    ring.clear();
    written.store (0); isPaused.store (true);
    clearedAt = 0; quiet = 1 << 30; numStops = numAnchors = numPendStops = numPendAnchors = 0;
    window.resize ((size_t) winSize);
    for (int i = 0; i < winSize; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * (float) i / (float) winSize);
    work.assign ((size_t) winSize * 2, 0.0f);
    for (auto& m : mags) m.assign ((size_t) winSize / 2, 0.0f);
    flux.assign ((size_t) (cap / hop), 0.0f);
    peaks.assign ((size_t) (cap / blockSize), 0.0f);
    framesDone = blocksDone = 0;
    refined.clear();
}

void Tape::put (const float* l, const float* r, int n)
{
    int64 w = written.load();
    for (int done = 0; done < n;)
    {
        const int at = (int) (w % cap), k = jmin (n - done, cap - at);
        ring.copyFrom (0, at, l + done, k);
        ring.copyFrom (1, at, r + done, k);
        done += k; w += k;
    }
    written.store (w);
}

void Tape::addStop (int64 pos)
{
    if (numStops > 0 && stops[(size_t) ((numStops - 1) % (int) stops.size())] == pos) return;
    stops[(size_t) (numStops++ % (int) stops.size())] = pos;
}

void Tape::addAnchor (const TapeAnchor& a)
{
    if (numAnchors > 0 && anchors[(size_t) ((numAnchors - 1) % (int) anchors.size())].pos == a.pos) --numAnchors;
    anchors[(size_t) (numAnchors++ % (int) anchors.size())] = a;
}

void Tape::flushMarks()
{
    if (numPendStops + numPendAnchors == 0) return;
    SpinLock::ScopedTryLockType sm (markLock);
    if (! sm.isLocked()) return;   // naechster Block versucht es wieder
    for (int i = 0; i < numPendStops; ++i) addStop (pendStops[(size_t) i]);
    for (int i = 0; i < numPendAnchors; ++i) addAnchor (pendAnchors[(size_t) i]);
    numPendStops = numPendAnchors = 0;
}

std::vector<TapeAnchor> Tape::getAnchors() const
{
    SpinLock::ScopedLockType sm (markLock);
    std::vector<TapeAnchor> v;
    for (int i = jmax (0, numAnchors - (int) anchors.size()); i < numAnchors; ++i) v.push_back (anchors[(size_t) (i % (int) anchors.size())]);
    return v;
}

void Tape::write (const float* l, const float* r, int n, bool listening, const HostTime& t)
{
    SpinLock::ScopedTryLockType sl (writeLock);
    if (! sl.isLocked() || cap == 0 || n <= 0) return;   // gesperrt nur, waehrend eine Datei aufs Band kommt
    float pk = 0.0f;
    if (listening)
    {
        const auto a = FloatVectorOperations::findMinAndMax (l, n), b = FloatVectorOperations::findMinAndMax (r, n);
        pk = jmax (jmax (-a.getStart(), a.getEnd()), jmax (-b.getStart(), b.getEnd()));
    }
    const bool loud = pk > 0.0007f;   // -63 dB
    if (loud) quiet = 0; else if (quiet < 1 << 29) quiet += n;
    // nach einer Sekunde Stille haelt das Band an, Pausen brauchen keinen Platz
    const bool run = listening && quiet < (int) sr;
    if (run)
    {
        const bool jump = t.playing != lastPlaying || (t.playing && (std::abs (t.ppq - nextPpq) > 0.01 || std::abs (t.bpm - lastBpm) > 0.001));
        if ((isPaused.load() || jump) && numPendAnchors < (int) pendAnchors.size())
            pendAnchors[(size_t) numPendAnchors++] = { written.load(), t.ppq, t.bpm, t.playing ? TapeAnchor::host : TapeAnchor::stopped };
        isPaused.store (false);
        put (l, r, n);
    }
    else if (! isPaused.load())
    {
        if (numPendStops < (int) pendStops.size()) pendStops[(size_t) numPendStops++] = written.load();
        isPaused.store (true);
    }
    lastPlaying = t.playing; lastBpm = t.bpm;
    nextPpq = t.ppq + n / sr * t.bpm / 60.0;
    flushMarks();
}

void Tape::inject (const AudioBuffer<float>& b)
{
    if (cap == 0 || b.getNumSamples() == 0) return;
    // lange Dateien bekommen ein laengeres Band
    const double need = b.getNumSamples() / sr + 2.0;
    if (need > length()) { resize (jmin (need, maxSeconds)); clearedAt = 0; }
    SpinLock::ScopedLockType sl (writeLock);
    SpinLock::ScopedLockType sm (markLock);
    for (int i = 0; i < numPendStops; ++i) addStop (pendStops[(size_t) i]);
    for (int i = 0; i < numPendAnchors; ++i) addAnchor (pendAnchors[(size_t) i]);
    numPendStops = numPendAnchors = 0;
    addStop (written.load());
    const int n = jmin (b.getNumSamples(), cap - (int) sr);
    addAnchor ({ written.load(), 0.0, 0.0, TapeAnchor::file });
    put (b.getReadPointer (0), b.getReadPointer (jmin (1, b.getNumChannels() - 1)), n);
    // eine Fensterlaenge Stille, damit auch das Ende ausgewertet wird
    std::vector<float> zero ((size_t) (winSize + hop * 10), 0.0f);
    addStop (written.load());
    put (zero.data(), zero.data(), (int) zero.size());
    isPaused.store (true);
    quiet = 1 << 30;
}

void Tape::clear()
{
    if (length() > seconds + 1.0) { resize (seconds); clearedAt = 0; return; }
    clearedAt = written.load();
}

int64 Tape::begin() const
{
    // etwas Abstand zum Schreibkopf, dort wird gerade ueberschrieben
    return jmax (clearedAt, (int64) 0, written.load() - cap + (int64) (sr * 0.5));
}

float Tape::mono (int64 p) const
{
    if (p < 0) return 0.0f;
    const int i = (int) (p % cap);
    return 0.5f * (ring.getSample (0, i) + ring.getSample (1, i));
}

float Tape::peak (int64 b) const
{
    if (b < 0 || b >= blocksDone || (blocksDone - b) >= (int64) peaks.size()) return 0.0f;
    return peaks[(size_t) (b % (int64) peaks.size())];
}

int Tape::zeroCross (int64 pos, int maxDist) const
{
    for (int d = 0; d <= maxDist; ++d)
        for (int s : { -d, d })
            if (pos + s > 0 && pos + s < head() && (mono (pos + s - 1) <= 0.0f) != (mono (pos + s) <= 0.0f)) return s;
    return 0;
}

bool Tape::analyse (double budgetMs)
{
    if (cap == 0) return false;
    const int64 w = written.load();
    const double t0 = Time::getMillisecondCounterHiRes();
    bool news = false;

    if (w - blocksDone * blockSize > cap) blocksDone = (w - cap) / blockSize + 1;
    for (; (blocksDone + 1) * blockSize <= w; ++blocksDone)
    {
        const int at = (int) ((blocksDone * blockSize) % cap);
        peaks[(size_t) (blocksDone % (int64) peaks.size())] = jmax (ring.getMagnitude (0, at, blockSize), ring.getMagnitude (1, at, blockSize));
        news = true;
    }

    if (w - framesDone * hop > cap - winSize) framesDone = (w - cap + winSize) / hop + 1;
    const int hiBin = jlimit (8, winSize / 2 - 1, (int) (6000.0 * winSize / sr));
    for (; framesDone * hop + winSize <= w; ++framesDone)
    {
        for (int i = 0; i < winSize; ++i) work[(size_t) i] = mono (framesDone * hop + i) * window[(size_t) i];
        std::fill (work.begin() + winSize, work.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (work.data(), true);
        // Zuwachs je Frequenz gegenueber 64 ms vorher: findet auch weiche und gebundene Akkordwechsel
        auto& old = mags[(size_t) (framesDone % lag)];
        float sum = 0.0f;
        for (int b = 1; b <= hiBin; ++b)
        {
            const float m = std::log1p (work[(size_t) b] * (4.0f / (float) winSize) * 1000.0f);
            sum += jmax (0.0f, m - old[(size_t) b]);
            old[(size_t) b] = m;
        }
        flux[(size_t) (framesDone % (int64) flux.size())] = sum / std::sqrt ((float) hiBin);
        news = true;
        if ((framesDone & 15) == 0 && Time::getMillisecondCounterHiRes() - t0 > budgetMs) { ++framesDone; break; }
    }
    return news;
}

int64 Tape::refine (int frame)
{
    if (auto it = refined.find (frame); it != refined.end()) return it->second;
    // Der Zuwachs beginnt, wenn der Anschlag ins Fenster kommt: dort den steilsten Anstieg suchen
    const auto fl = [this] (int64 f) { return f < 0 ? 0.0f : flux[(size_t) (f % (int64) flux.size())]; };
    const float top = fl (frame);
    int64 f = frame;
    while (f > 0 && frame - f < 14 && fl (f - 1) > 0.25f * top && fl (f - 1) <= fl (f) * 1.15f) --f;
    const int64 guess = f * hop + winSize - hop;
    const int step = jmax (32, (int) (sr * 0.001)), len = step * 6;
    const int64 from = jmax ((int64) 0, guess - (int64) (sr * 0.030)), to = jmin (head() - len, guess + (int64) (sr * 0.025));
    auto energy = [&] (int64 a) { double e = 1.0e-7; for (int i = 0; i < len; ++i) { const double x = mono (a + i); e += x * x; } return e; };
    int64 best = guess; double bestR = 1.6;
    for (int64 p = from; p < to; p += step)
    {
        const double ratio = energy (p) / energy (p - len);
        if (ratio > bestR) { bestR = ratio; best = p; }
    }
    // weicher Einsatz: den Anstieg hinunter bis zum Fuss, damit der Anfang nicht abgeschnitten wird
    auto soft = [&] (int64 a) { double e = 1.0e-7; for (int i = 0; i < (int) (sr * 0.015); i += 2) { const double x = mono (a + i); e += x * x; } return e; };
    const int back = (int) (sr * 0.005);
    double cur = soft (best);
    for (int k = 0; k < 20 && best > back && bestR < 20.0; ++k)   // harte Anschlaege sitzen schon genau
    {
        const double e = soft (best - back);
        if (e > cur * 0.93) break;
        cur = e; best -= back;
    }
    int64 pos = jmax ((int64) 0, best - (int64) (sr * (bestR > 1.6 ? 0.002 : 0.02)));
    pos = jmax ((int64) 0, pos + zeroCross (pos, (int) (sr * 0.001)));
    refined[frame] = pos;
    return pos;
}

std::vector<int64> Tape::onsets (float sensitivity)
{
    const int64 b = begin();
    const int64 f0 = b / hop, f1 = framesDone;
    while (! refined.empty() && refined.begin()->first < f0 - 20) refined.erase (refined.begin());
    const auto fl = [this] (int64 f) { return flux[(size_t) (f % (int64) flux.size())]; };
    const float s = jlimit (0.0f, 1.0f, sensitivity);
    const float q1 = 1.0f - s, thr = 0.5f * std::exp (0.83f * q1 + 2.06f * q1 * q1);   // 9 bis 0.5, Mitte 1.27
    const int gap = jmax (1, (int) (0.12 * sr / hop)), ahead = 5, around = 30;

    std::vector<int64> starts;
    int64 last = -1000000;
    float valley = 0.0f, lastPeak = 0.0f;                             // dazwischen muss es ruhiger werden
    double run = 0.0; int cnt = 0;                                    // gleitender Mittelwert davor
    for (int64 f = f0; f < f1 - (paused() && ! behind() ? 0 : ahead); ++f)
    {
        const float v = fl (f);
        const float mean = (float) (run / around);                    // vor dem Bandanfang war Stille
        bool isMax = v > thr && v > mean * 1.8f;
        for (int k = -ahead; isMax && k <= ahead; ++k)
        {
            const int64 j = f + k;
            if (k == 0 || j < f0 || j >= f1) continue;
            if (fl (j) > v || (k < 0 && fl (j) == v)) isMax = false;
        }
        valley = jmin (valley, v);
        if (isMax && lastPeak > 0.0f && valley > 0.5f * jmin (v, lastPeak)) isMax = false;
        run += v; ++cnt;
        if (cnt > around) { run -= fl (f - around); --cnt; }
        if (! isMax) continue;
        int64 p = refine ((int) f);
        if (p < b && p > b - (int64) (sr * 0.05)) p = b;
        if (p < b || p - last < gap * hop) continue;
        starts.push_back (p);
        last = p;
        lastPeak = valley = v;
    }
    return starts;
}

std::vector<TapeSlice> Tape::slices (float sensitivity)
{
    std::vector<TapeSlice> out;
    if (cap == 0) return out;
    const auto starts = onsets (sensitivity);
    const int64 w = behind() ? framesDone * hop : written.load();
    std::vector<int64> st;
    {
        SpinLock::ScopedLockType sl (markLock);
        for (int i = jmax (0, numStops - (int) stops.size()); i < numStops; ++i)
            st.push_back (stops[(size_t) (i % (int) stops.size())]);
    }
    for (size_t i = 0; i < starts.size(); ++i)
    {
        TapeSlice t;
        t.start = starts[i];
        const bool lastOne = i + 1 == starts.size();
        t.end = lastOne ? w : starts[i + 1];
        t.open = lastOne;
        for (auto q : st)
            if (q > t.start + (int64) (sr * 0.05) && q <= t.end)   // der Anschlag kann knapp vor dem letzten Halt liegen
                { t.end = q; t.open = false; break; }
        // stilles Ende abschneiden
        if (! t.open)
            while (t.end - t.start > blockSize * 4 && peak (t.end / blockSize - 1) < 0.0007f) t.end -= blockSize;
        if (t.end - t.start > (int64) (sr * 0.03)) out.push_back (t);
    }
    return out;
}

AudioBuffer<float> Tape::copy (int64 a, int64 e) const
{
    a = jmax (a, (int64) 0, head() - cap); e = jmin (e, head());
    const int n = (int) jmax ((int64) 0, e - a);
    AudioBuffer<float> o (2, n);
    for (int done = 0; done < n;)
    {
        const int at = (int) ((a + done) % cap), k = jmin (n - done, cap - at);
        for (int c = 0; c < 2; ++c) o.copyFrom (c, done, ring, c, at, k);
        done += k;
    }
    return o;
}

std::vector<TapeSlice> Tape::grid (const GridSpec& gs)
{
    std::vector<TapeSlice> out;
    if (cap == 0) return out;
    const auto on = onsets (0.6f);
    const int64 b = begin(), w = behind() ? framesDone * hop : written.load();
    std::vector<int64> st;
    {
        SpinLock::ScopedLockType sl (markLock);
        for (int i = jmax (0, numStops - (int) stops.size()); i < numStops; ++i) st.push_back (stops[(size_t) (i % (int) stops.size())]);
    }
    const auto an = getAnchors();
    const int64 minLen = (int64) (sr * 0.04), shift = (int64) (sr * gs.shiftMs * 0.001);
    for (size_t i = 0; i < an.size(); ++i)
    {
        int64 s = an[i].pos, e = i + 1 < an.size() ? an[i + 1].pos : w;
        bool closed = i + 1 < an.size();
        for (auto q : st) if (q > s && q <= e) { e = q; closed = true; break; }
        if (closed) while (e - s > blockSize * 4 && peak (e / blockSize - 1) < 0.0007f && an[i].kind != TapeAnchor::file) e -= blockSize;
        if (e <= b || e - s < minLen) continue;

        // Nullpunkt: Takt des Hosts, sonst der erste Anschlag
        const double bpm = an[i].kind == TapeAnchor::host ? an[i].bpm : gs.bpm;
        double step = gs.beats * 60.0 / jmax (20.0, bpm) * sr, origin = (double) s;
        const auto firstOn = std::lower_bound (on.begin(), on.end(), s - (int64) (sr * 0.005));
        const int64 fo = firstOn != on.end() && *firstOn < e ? *firstOn : s;
        if (gs.parts > 0)
        {
            const int64 from = fo - s < (int64) (sr * 0.05) ? s : fo;
            origin = (double) from;
            step = (double) (e - from) / gs.parts;
        }
        else if (an[i].kind == TapeAnchor::host)
        {
            const double beat = 60.0 / jmax (20.0, bpm) * sr;
            origin = (double) s + (std::ceil (an[i].ppq / gs.beats - 1.0e-6) * gs.beats - an[i].ppq) * beat;
        }
        else if (an[i].kind == TapeAnchor::file && gs.origin >= 0.0) origin = gs.origin;
        else origin = fo - s < (int64) (sr * 0.05) ? (double) s : (double) fo;
        if (step < (double) minLen) continue;

        std::vector<int64> lines;
        const auto k0 = (int64) std::floor (((double) s - origin) / step) , k1 = (int64) std::ceil (((double) e - origin) / step);
        const int64 win = jmin ((int64) (sr * 0.045), (int64) (step * 0.2));
        // Laeuft alles gleichmaessig zu spaet (Latenz), rutschen auch die Linien ohne eigenen Anschlag mit
        double late = 0.0;
        if (gs.snap && gs.parts == 0)
        {
            std::vector<double> off;
            for (auto it = std::lower_bound (on.begin(), on.end(), s); it != on.end() && *it < e; ++it)
            {
                const double rel = ((double) *it - origin - (double) shift) / step, d = (rel - std::round (rel)) * step;
                if (std::abs (d) <= (double) win) off.push_back (d);
            }
            if (off.size() >= 4) { std::nth_element (off.begin(), off.begin() + (int) off.size() / 2, off.end()); late = off[off.size() / 2]; }
        }
        for (int64 k = k0; k <= k1; ++k)
        {
            if (gs.parts > 0 && (k < 0 || k >= gs.parts)) continue;
            int64 p = (int64) std::llround (origin + (double) k * step) + shift;
            bool hit = false;
            if (gs.snap)
            {
                // zu frueh oder zu spaet gespielt: die Linie geht zum Anschlag
                auto it = std::lower_bound (on.begin(), on.end(), p - win);
                int64 best = -1;
                for (; it != on.end() && *it <= p + win; ++it) if (best < 0 || std::abs (*it - p) < std::abs (best - p)) best = *it;
                if (best >= 0) { p = best; hit = true; }
            }
            if (! hit) p += (int64) late;
            if (! hit) p += zeroCross (p, (int) (sr * 0.0015));
            if (p < s) p = s;
            if (p < b || p >= e - minLen) continue;
            if (! lines.empty() && p - lines.back() < minLen) { if (hit) lines.back() = p; continue; }
            lines.push_back (p);
        }
        for (size_t k = 0; k < lines.size(); ++k)
        {
            TapeSlice t;
            t.start = lines[k];
            const bool lastOne = k + 1 == lines.size();
            t.end = lastOne ? e : lines[k + 1];
            t.open = lastOne && ! closed;
            float pk = 0.0f;
            for (int64 q = t.start / blockSize; q <= t.end / blockSize && pk < 0.001f; ++q) pk = jmax (pk, peak (q));
            if (pk >= 0.001f || t.open) out.push_back (t);
        }
    }
    return out;
}

double Tape::detectTempo (int64 from, int64 to, double& phase) const
{
    const int64 f0 = jmax ((int64) 0, from / hop, framesDone - (int64) flux.size() + 1), f1 = jmin (framesDone, to / hop);
    const int n = (int) jmin (f1 - f0, (int64) (sr / hop * 180.0));   // drei Minuten genuegen
    phase = (double) from;
    if (n < (int) (sr / hop * 2.0)) return 0.0;
    std::vector<float> v ((size_t) n);
    double mean = 0.0;
    for (int i = 0; i < n; ++i) { v[(size_t) i] = jmin (12.0f, flux[(size_t) ((f0 + i) % (int64) flux.size())]); mean += v[(size_t) i]; }
    mean /= n;
    for (auto& x : v) x = jmax (0.0f, x - (float) mean);
    const double fps = sr / hop;
    // grob: Aehnlichkeit mit sich selbst nach 1 bis 4 Schlaegen
    auto corr = [&] (double lagF)
    {
        const int l = (int) lagF; const float fr = (float) (lagF - l);
        double c = 0.0; int cnt = 0;
        for (int i = 0; i + l + 1 < n; ++i, ++cnt) c += v[(size_t) i] * (v[(size_t) (i + l)] * (1.0f - fr) + v[(size_t) (i + l + 1)] * fr);
        return cnt > 0 ? c / cnt : 0.0;
    };
    double best = 0.0, bpm = 0.0;
    for (double t = 72.0; t < 176.0; t *= 1.004)
    {
        const double beat = fps * 60.0 / t;
        double c = 0.0; int used = 0;
        for (int k : { 1, 2, 4 }) if (beat * k < n * 0.7) { c += corr (beat * k); ++used; }
        if (used == 0) continue;
        c = c / used * std::exp (-0.5 * square (std::log2 (t / 120.0) / 0.9));   // im Zweifel nahe bei 120
        if (c > best) { best = c; bpm = t; }
    }
    if (best <= 0.0) return 0.0;
    // fein: Schwingung mit einem, zwei und vier Schlaegen ueber die ganze Laenge
    auto comb = [&] (double t, double* ang)
    {
        double sum = 0.0;
        for (int h : { 1, 2, 4 })
        {
            const double w = MathConstants<double>::twoPi * t / 60.0 / fps * h;
            std::complex<double> z (1.0, 0.0), acc (0.0, 0.0); const std::complex<double> rot (std::cos (w), -std::sin (w));
            for (int i = 0; i < n; ++i) { acc += z * (double) v[(size_t) i]; z *= rot; }
            sum += std::abs (acc);
            if (h == 1 && ang != nullptr) *ang = -std::arg (acc);
        }
        return sum;
    };
    for (double width : { 0.012, 0.002, 0.0003 })
    {
        double b = -1.0, at = bpm;
        for (int k = -12; k <= 12; ++k) { const double t = bpm * (1.0 + width * k / 12.0), c = comb (t, nullptr); if (c > b) { b = c; at = t; } }
        bpm = at;
    }
    // gerade Tempi sind viel wahrscheinlicher
    const double drift = std::abs (bpm - std::round (bpm)) / bpm * n / fps;   // Sekunden Abweichung am Ende
    if (drift < 0.03 || std::abs (bpm - std::round (bpm)) < 0.03) bpm = std::round (bpm);
    double ang = 0.0; comb (bpm, &ang);
    const double beat = fps * 60.0 / bpm;
    phase = (double) (f0 * hop) + std::fmod (ang / MathConstants<double>::twoPi + 1.0, 1.0) * beat * hop + winSize * 0.8;
    return bpm;
}
