#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// Curva de saturación suave y asimétrica (calidez). La usan el DSP y la interfaz.
struct Shaper
{
    float g = 1.f, b = 0.f, tb = 0.f, n = 1.f;

    void set (float drive)
    {
        g  = 0.3f + drive * 4.7f;
        b  = 0.2f * drive;
        tb = std::tanh (b);
        constexpr float ref = 0.25f;
        n  = ref / (std::tanh (g * ref + b) - tb);
    }
    float operator() (float x) const { return n * (std::tanh (g * x + b) - tb); }
};

struct VerbParams
{
    float preMs = 20.f;     // 0..200
    float size = 5.f;       // 0..10
    float decay = 2.4f;     // segundos (RT60)
    float damp = 5.f;       // 0..10 (más = más oscuro/cálido)
    float mod = 3.f;        // 0..10
    float diffusion = 7.f;  // 0..10
};

// Reverb de red de retardos con realimentación (FDN) de 8 líneas.
// Sin dependencias de JUCE para poder probarla aparte.
class VerbCore
{
public:
    static constexpr int N = 8;
    static constexpr float kInGain = 0.5f;

    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        ratio = sr / 44100.f;
        const float twoPi = 6.2831853f;

        for (int i = 0; i < N; ++i)
        {
            baseS[(size_t) i] = (float) kBase[(size_t) i] * ratio;
            lines[(size_t) i].prepare ((int) std::ceil (baseS[(size_t) i] * 2.f + 16.f * ratio) + 8);
            phase[(size_t) i] = 0.37f * (float) i;
            phaseInc[(size_t) i] = twoPi * (0.07f + 0.043f * (float) i) / sr;
        }
        for (int c = 0; c < 2; ++c)
        {
            pre[(size_t) c].prepare ((int) (0.25f * sr) + 8);
            for (int k = 0; k < 4; ++k)
                ap[(size_t) c][(size_t) k].prepare (std::max (2, (int) ((float) kApLen[(size_t) c][(size_t) k] * ratio)));
        }
        hpC = 1.f - std::exp (-twoPi * 60.f / sr);
        reset();
    }

    void reset()
    {
        for (auto& l : lines) l.clear();
        for (auto& p : pre) p.clear();
        for (auto& c : ap) for (auto& a : c) a.clear();
        lpState.fill (0.f);
        hpState.fill (0.f);
    }

    void setParams (const VerbParams& p)
    {
        tScale = 0.4f + 0.16f * p.size;
        tPre   = p.preMs * 0.001f * sr;
        tMod   = p.mod * 1.2f * ratio;
        tDiff  = 0.2f + 0.05f * p.diffusion;

        const float T = std::max (0.1f, p.decay) * 1.4f;   // compensa lo que quitan la amortiguación y el filtro de graves
        for (int i = 0; i < N; ++i)
        {
            const float dSec = (float) kBase[(size_t) i] * tScale / 44100.f;
            gTgt[(size_t) i] = std::pow (10.f, -3.f * dSec / T);
        }
        float fc = 16000.f * std::pow (1500.f / 16000.f, p.damp / 10.f);
        fc = std::min (fc, 0.45f * sr);
        aTgt = std::exp (-6.2831853f * fc / sr);
    }

    void snapToTargets()
    {
        scale = tScale; preS = tPre; modD = tMod; diff = tDiff; aCur = aTgt;
        gCur = gTgt;
    }

    // drive 0..1 controla solo la saturación suave dentro del lazo
    void process (float inL, float inR, float drive, float& outL, float& outR)
    {
        scale += (tScale - scale) * 0.00004f;
        preS  += (tPre   - preS)  * 0.0004f;
        modD  += (tMod   - modD)  * 0.0008f;
        diff  += (tDiff  - diff)  * 0.0008f;
        aCur  += (aTgt   - aCur)  * 0.0020f;
        for (size_t i = 0; i < N; ++i) gCur[i] += (gTgt[i] - gCur[i]) * 0.0015f;

        // pre-delay
        pre[0].push (inL);
        pre[1].push (inR);
        const float pd = std::max (1.f, preS);
        float xl = pre[0].read (pd);
        float xr = pre[1].read (pd);

        // difusión de entrada
        for (size_t k = 0; k < 4; ++k)
        {
            xl = ap[0][k].process (xl, diff);
            xr = ap[1][k].process (xr, diff);
        }

        // lectura de las 8 líneas (con modulación lenta para evitar sonido metálico)
        float d[N];
        for (size_t i = 0; i < N; ++i)
        {
            const float lfo = std::sin (phase[i]);
            phase[i] += phaseInc[i];
            if (phase[i] > 6.2831853f) phase[i] -= 6.2831853f;
            d[i] = lines[i].read (baseS[i] * scale + lfo * modD);
        }

        outL = 0.5f * (d[0] - d[2] + d[4] - d[6]);
        outR = 0.5f * (d[1] - d[3] + d[5] - d[7]);

        // amortiguación (oscurece) + limpieza de graves dentro del lazo
        float v[N];
        for (size_t i = 0; i < N; ++i)
        {
            float x = d[i];
            lpState[i] = (1.f - aCur) * x + aCur * lpState[i];
            x = lpState[i];
            hpState[i] += hpC * (x - hpState[i]);
            x -= hpState[i];
            v[i] = x * gCur[i];
        }

        hadamard (v);

        const float k = 1.f + drive * 2.f;
        static constexpr float sign[N] = { 1.f, -1.f, 1.f, -1.f, -1.f, 1.f, -1.f, 1.f };
        for (size_t i = 0; i < N; ++i)
        {
            const float in = ((i & 1) ? xr : xl) * sign[i] * kInGain;
            const float fb = std::tanh (v[i] * k) / k;
            lines[i].push (in + fb);
        }
    }

    // para dibujar la curva de caída en la interfaz
    static float meanBaseSamples44k() { return 1925.f; }

private:
    static constexpr std::array<int, N> kBase { 1117, 1327, 1559, 1783, 2029, 2273, 2521, 2791 };
    static constexpr std::array<std::array<int, 4>, 2> kApLen { { { 113, 163, 223, 307 }, { 127, 181, 241, 331 } } };

    struct Delay
    {
        std::vector<float> buf;
        int mask = 0, w = 0;
        void prepare (int maxSamples)
        {
            int n = 1;
            while (n < maxSamples + 4) n <<= 1;
            buf.assign ((size_t) n, 0.f);
            mask = n - 1;
            w = 0;
        }
        void clear() { std::fill (buf.begin(), buf.end(), 0.f); w = 0; }
        void push (float x) { buf[(size_t) w] = x; w = (w + 1) & mask; }
        float read (float d) const
        {
            const float pos = (float) w - d;
            const int i0 = (int) std::floor (pos);
            const float fr = pos - (float) i0;
            const float a = buf[(size_t) (i0 & mask)];
            const float b = buf[(size_t) ((i0 + 1) & mask)];
            return a + (b - a) * fr;
        }
    };

    struct Allpass
    {
        std::vector<float> buf;
        int idx = 0;
        void prepare (int len) { buf.assign ((size_t) len, 0.f); idx = 0; }
        void clear() { std::fill (buf.begin(), buf.end(), 0.f); idx = 0; }
        float process (float x, float g)
        {
            const float dly = buf[(size_t) idx];
            const float v = x - g * dly;
            buf[(size_t) idx] = v;
            if (++idx >= (int) buf.size()) idx = 0;
            return dly + g * v;
        }
    };

    static void hadamard (float* x)
    {
        for (int len = 1; len < N; len <<= 1)
            for (int i = 0; i < N; i += len << 1)
                for (int j = i; j < i + len; ++j)
                {
                    const float a = x[j], b = x[j + len];
                    x[j] = a + b;
                    x[j + len] = a - b;
                }
        for (int i = 0; i < N; ++i) x[i] *= 0.35355339f;
    }

    float sr = 44100.f, ratio = 1.f, hpC = 0.f;
    std::array<float, N> baseS {}, phase {}, phaseInc {}, lpState {}, hpState {}, gCur {}, gTgt {};
    std::array<Delay, N> lines;
    std::array<Delay, 2> pre;
    std::array<std::array<Allpass, 4>, 2> ap;
    float scale = 1.f, tScale = 1.f, preS = 1.f, tPre = 1.f, modD = 0.f, tMod = 0.f, diff = 0.5f, tDiff = 0.5f, aCur = 0.5f, aTgt = 0.5f;
};
