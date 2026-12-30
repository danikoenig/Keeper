#include "Tape.h"
#include <algorithm>
#include <cmath>

using namespace juce;

void Tape::prepare (double sampleRate)
{
    if (sampleRate == sr && cap > 0) return;
    SpinLock::ScopedLockType sl (writeLock);
    sr = sampleRate;
    cap = (int) (sr * seconds) / hop * hop;
    ring.setSize (2, cap);
    ring.clear();
    written.store (0); isPaused.store (true);
    clearedAt = 0; quiet = 1 << 30; numStops = 0;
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

void Tape::write (const float* l, const float* r, int n, bool listening)
{
    SpinLock::ScopedTryLockType sl (writeLock);
    if (! sl.isLocked() || cap == 0 || n <= 0) return;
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
    if (run) { isPaused.store (false); put (l, r, n); }
    else if (! isPaused.load())
    {
        addStop (written.load());
        isPaused.store (true);
    }
}

void Tape::inject (const AudioBuffer<float>& b)
{
    SpinLock::ScopedLockType sl (writeLock);
    if (cap == 0 || b.getNumSamples() == 0) return;
    addStop (written.load());
    const int n = jmin (b.getNumSamples(), cap - (int) sr);
    put (b.getReadPointer (0), b.getReadPointer (jmin (1, b.getNumChannels() - 1)), n);
    // eine Fensterlaenge Stille, damit auch das Ende ausgewertet wird
    std::vector<float> zero ((size_t) (winSize + hop * 10), 0.0f);
    addStop (written.load());
    put (zero.data(), zero.data(), (int) zero.size());
    isPaused.store (true);
    quiet = 1 << 30;
}

void Tape::clear() { clearedAt = written.load(); }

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

bool Tape::analyse()
{
    if (cap == 0) return false;
    const int64 w = written.load();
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

std::vector<TapeSlice> Tape::slices (float sensitivity)
{
    std::vector<TapeSlice> out;
    if (cap == 0) return out;
    const int64 b = begin(), w = written.load();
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
    for (int64 f = f0; f < f1 - (paused() ? 0 : ahead); ++f)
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

    std::vector<int64> st;
    {
        SpinLock::ScopedLockType sl (writeLock);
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
