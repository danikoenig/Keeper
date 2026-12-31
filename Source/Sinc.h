#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <cmath>
#include <vector>

// Bandbegrenzte Interpolation (48 Punkte, Kaiser-Fenster). Beim Hochstimmen sinkt die Grenzfrequenz mit,
// damit nichts zurueckspiegelt. Tabellen einmal bauen (Konstruktor des Plugins), danach nur lesen.
class Sinc
{
public:
    static constexpr int taps = 48, phases = 512, half = taps / 2;

    static const Sinc& get() { static const Sinc s; return s; }

    // passende Tabelle fuer eine Abspielgeschwindigkeit
    const float* table (double step) const
    {
        size_t i = 0;
        while (i + 1 < ratios.size() && ratios[i] < step - 1.0e-9) ++i;
        return tables[i].data();
    }

    // Wert an der Stelle pos (in Samples), ausserhalb ist Stille
    static void read (const float* tab, const float* l, const float* r, int n, double pos, float& outL, float& outR)
    {
        const int ip = (int) std::floor (pos);
        const double f = (pos - ip) * phases;
        const int ph = juce::jmin (phases - 1, (int) f);
        const float mu = (float) (f - ph);
        const float *a = tab + ph * taps, *b = a + taps;
        const int first = ip - half + 1;
        const int k0 = juce::jmax (0, -first), k1 = juce::jmin (taps, n - first);
        if (k0 == 0 && k1 == taps)
        {
            // Regelfall in acht Bahnen: das rechnet der Prozessor parallel
            float al[8] {}, ar[8] {};
            const float *pl = l + first, *pr = r + first;
            for (int k = 0; k < taps; k += 8)
                for (int j = 0; j < 8; ++j)
                {
                    const float c = a[k + j] + mu * (b[k + j] - a[k + j]);
                    al[j] += c * pl[k + j];
                    ar[j] += c * pr[k + j];
                }
            outL = al[0] + al[1] + al[2] + al[3] + al[4] + al[5] + al[6] + al[7];
            outR = ar[0] + ar[1] + ar[2] + ar[3] + ar[4] + ar[5] + ar[6] + ar[7];
            return;
        }
        float sl = 0.0f, sr = 0.0f;
        for (int k = k0; k < k1; ++k)
        {
            const float c = a[k] + mu * (b[k] - a[k]);
            sl += c * l[first + k];
            sr += c * r[first + k];
        }
        outL = sl; outR = sr;
    }

    // ganze Datei umrechnen
    static juce::AudioBuffer<float> resample (const juce::AudioBuffer<float>& in, double from, double to)
    {
        if (std::abs (from - to) < 1.0e-6) return in;
        const double step = from / to;
        const int n = in.getNumSamples(), m = (int) (n / step);
        juce::AudioBuffer<float> out (2, m);
        const float* t = get().table (step);
        const float *l = in.getReadPointer (0), *r = in.getReadPointer (in.getNumChannels() > 1 ? 1 : 0);
        for (int i = 0; i < m; ++i) read (t, l, r, n, i * step, out.getWritePointer (0)[i], out.getWritePointer (1)[i]);
        return out;
    }

private:
    Sinc()
    {
        for (size_t t = 0; t < ratios.size(); ++t)
        {
            // Mitte der Flanke knapp unter der halben Abtastrate
            const double fc = 0.5 / ratios[t] - 0.045 / std::sqrt (ratios[t]);
            auto& v = tables[t];
            v.resize ((size_t) ((phases + 1) * taps));
            for (int p = 0; p <= phases; ++p)
            {
                double sum = 0.0;
                for (int k = 0; k < taps; ++k)
                {
                    const double x = (k - half + 1) - (double) p / phases, w = x / half;
                    const double win = std::abs (w) >= 1.0 ? 0.0 : bessel (8.0 * std::sqrt (1.0 - w * w)) / bessel (8.0);
                    const double a = juce::MathConstants<double>::twoPi * fc * x;
                    const double h = 2.0 * fc * (std::abs (a) < 1.0e-9 ? 1.0 : std::sin (a) / a) * win;
                    v[(size_t) (p * taps + k)] = (float) h;
                    sum += h;
                }
                for (int k = 0; k < taps; ++k) v[(size_t) (p * taps + k)] /= (float) sum;
            }
        }
    }
    static double bessel (double x)
    {
        double s = 1.0, t = 1.0;
        for (int k = 1; k < 40; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; }
        return s;
    }
    std::array<double, 10> ratios { 1.0, 1.12, 1.26, 1.5, 2.0, 2.52, 3.0, 4.0, 5.7, 8.0 };
    std::array<std::vector<float>, 10> tables;
};
