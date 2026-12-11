#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

namespace eurovox {

static constexpr float kPi         = 3.14159265358979323846f;
static constexpr float kTwoPi      = 6.28318530717958647692f;
static constexpr float kInvSqrt2   = 0.70710678118654752440f;
static constexpr int   kCtrlSubBlock = 8;

template <typename T>
inline constexpr T clamp(T v, T lo, T hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

inline constexpr float lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

inline float flushDenormal(float x) {
    return (std::fabs(x) < 1.0e-18f) ? 0.0f : x;
}

inline float sanitizeAudio(float x) {
    return std::isfinite(x) ? flushDenormal(x) : 0.0f;
}

// Padé rational tanh approximation: C1-continuous at +/-3, 0 expf calls.
inline float fastTanh(float x) {
    if (x <= -3.0f) return -1.0f;
    if (x >=  3.0f) return  1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

// -0.3 dBFS soft safety ceiling using fastTanh (no tanhf calls).
inline float softCeiling(float x) {
    constexpr float kThresh   = 0.89125f; // -1.0 dBFS
    constexpr float kHeadroom = 0.07480f; // asymptotically -0.3 dBFS (0.96605)
    const float ax = std::fabs(x);
    if (ax <= kThresh) return x;
    const float over = (ax - kThresh) / kHeadroom;
    const float limited = kThresh + kHeadroom * fastTanh(over);
    return (x >= 0.0f) ? limited : -limited;
}

// Fast IEEE-754 log2(x) for x > 0 (max error < 1e-4 on [1, 2)).
inline float fastLog2(float x) {
    if (x <= 1.0e-20f) return -66.43856f;
    uint32_t bits = 0;
    std::memcpy(&bits, &x, 4);
    const float expVal = static_cast<float>(static_cast<int32_t>(bits >> 23) - 127);
    bits = (bits & 0x007FFFFFu) | 0x3F800000u;
    float m = 0.0f;
    std::memcpy(&m, &bits, 4);
    const float u = (m - 1.0f) / (m + 1.0f);
    const float u2 = u * u;
    return expVal + 2.88539008f * u * (1.0f + u2 * (0.33333333f + 0.21130f * u2));
}

// Fast IEEE-754 2^p (max relative error ~2e-4).
inline float fastExp2(float p) {
    if (p < -126.0f) return 0.0f;
    if (p >  127.0f) p = 127.0f;
    const float pf = std::floor(p);
    const int32_t ip = static_cast<int32_t>(pf);
    const float f = p - pf;
    const float fracPow = 1.0f + f * (0.6931472f + f * (0.2402265f + f * (0.0555041f + 0.0111222f * f)));
    const uint32_t expBits = static_cast<uint32_t>(ip + 127) << 23;
    float scale = 0.0f;
    std::memcpy(&scale, &expBits, 4);
    return scale * fracPow;
}

inline float fastGainToDb(float g) {
    return 6.0205999f * fastLog2(g);
}

inline float fastDbToGain(float db) {
    return fastExp2(db * 0.16609640f);
}

// Zero-trig smoothstep triangle window for MicroPitch dual taps (w1 + w2 == 1.0).
inline void smoothstepWindow(float phi, float& w1, float& w2) {
    const float t = 1.0f - std::fabs(2.0f * phi - 1.0f);
    w1 = t * t * (3.0f - 2.0f * t);
    w2 = 1.0f - w1;
}

// Symplectic ("magic circle") quadrature oscillator: zero sinf/cosf in process loop.
struct SymplecticLfo {
    float w = 0.0f;
    float s = 0.0f;
    float c = 1.0f;

    void prepare(float freqHz, double sr) {
        w = 2.0f * std::sin(kPi * freqHz / static_cast<float>(sr));
        reset();
    }

    void reset() {
        s = 0.0f;
        c = 1.0f;
    }

    float next() {
        s += w * c;
        c -= w * s;
        return s;
    }

    void renormalize() {
        const float r2 = s * s + c * c;
        if (r2 > 1.0e-12f && std::isfinite(r2)) {
            const float invR = 1.0f / std::sqrt(r2);
            s *= invR;
            c *= invR;
        } else {
            reset();
        }
    }
};

// 1-pole exponential parameter smoother.
struct ParamSmoother {
    float value  = 0.0f;
    float target = 0.0f;
    float coeff  = 1.0f;

    void setTimeMs(float ms, double sr) {
        if (ms <= 0.0f || sr <= 0.0) {
            coeff = 1.0f;
            return;
        }
        const float n = ms * 0.001f * static_cast<float>(sr);
        coeff = (n <= 1.0f) ? 1.0f : (1.0f - std::exp(-1.0f / n));
    }

    void snap(float v) {
        value = target = v;
    }

    void setTarget(float t) {
        target = t;
    }

    float next() {
        value += coeff * (target - value);
        if (std::fabs(target - value) < 1.0e-6f) value = target;
        return value;
    }

    // Advance by N samples (used for sub-block coefficient updates).
    float advance(int n) {
        for (int i = 0; i < n; ++i) next();
        return value;
    }
};

// 1-pole lowpass / DC-blocker helper (denormal-safe).
struct OnePoleLP {
    float a = 0.0f;
    float y = 0.0f;

    void setCutoff(float fcHz, double sr) {
        const float nyq = 0.49f * static_cast<float>(sr);
        const float fc = clamp(fcHz, 1.0f, nyq);
        a = std::exp(-kTwoPi * fc / static_cast<float>(sr));
    }

    void reset() { y = 0.0f; }

    float process(float x) {
        y = flushDenormal((1.0f - a) * x + a * y);
        return y;
    }
};

// RBJ Biquad (Transposed Direct Form II) with explicit denormal flush.
struct RbjBiquad {
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float z1 = 0.0f, z2 = 0.0f;

    void reset() { z1 = z2 = 0.0f; }

    void setHighpass(double sr, float hz, float q = kInvSqrt2) {
        float w, c, s, alpha;
        common(sr, hz, q, w, c, s, alpha);
        normalise((1.0f + c) * 0.5f, -(1.0f + c), (1.0f + c) * 0.5f,
                  1.0f + alpha, -2.0f * c, 1.0f - alpha);
    }

    void setLowpass(double sr, float hz, float q = kInvSqrt2) {
        float w, c, s, alpha;
        common(sr, hz, q, w, c, s, alpha);
        normalise((1.0f - c) * 0.5f, 1.0f - c, (1.0f - c) * 0.5f,
                  1.0f + alpha, -2.0f * c, 1.0f - alpha);
    }

    void setBandpassPeak0dB(double sr, float hz, float q) {
        float w, c, s, alpha;
        common(sr, hz, q, w, c, s, alpha);
        normalise(alpha, 0.0f, -alpha, 1.0f + alpha, -2.0f * c, 1.0f - alpha);
    }

    float process(float x) {
        const float y = b0 * x + z1;
        z1 = flushDenormal(b1 * x - a1 * y + z2);
        z2 = flushDenormal(b2 * x - a2 * y);
        return y;
    }

private:
    static void common(double sr, float hz, float q, float& w, float& c, float& s, float& alpha) {
        const float nyq = 0.49f * static_cast<float>(sr);
        hz = clamp(hz, 1.0f, nyq);
        q  = (q < 0.025f) ? 0.025f : q;
        w = kTwoPi * hz / static_cast<float>(sr);
        c = std::cos(w);
        s = std::sin(w);
        alpha = s / (2.0f * q);
    }

    void normalise(float nb0, float nb1, float nb2, float na0, float na1, float na2) {
        const float inv = 1.0f / na0;
        b0 = nb0 * inv;
        b1 = nb1 * inv;
        b2 = nb2 * inv;
        a1 = na1 * inv;
        a2 = na2 * inv;
    }
};

struct StereoRbjBiquad {
    RbjBiquad l, r;

    void reset() {
        l.reset();
        r.reset();
    }

    void copyCoeffs(const RbjBiquad& src) {
        l.b0 = r.b0 = src.b0;
        l.b1 = r.b1 = src.b1;
        l.b2 = r.b2 = src.b2;
        l.a1 = r.a1 = src.a1;
        l.a2 = r.a2 = src.a2;
    }

    void setHighpass(double sr, float hz, float q = kInvSqrt2) {
        l.setHighpass(sr, hz, q);
        copyCoeffs(l);
    }

    void setLowpass(double sr, float hz, float q = kInvSqrt2) {
        l.setLowpass(sr, hz, q);
        copyCoeffs(l);
    }

    void setBandpassPeak0dB(double sr, float hz, float q) {
        l.setBandpassPeak0dB(sr, hz, q);
        copyCoeffs(l);
    }

    void process(float& xl, float& xr) {
        xl = l.process(xl);
        xr = r.process(xr);
    }
};

// Linear interpolated circular buffer read at `delaySamples >= 0` behind `wIdx`.
inline float lerpRing(const float* buf, int mask, int wIdx, float delaySamples) {
    if (delaySamples <= 0.0f) return buf[wIdx & mask];
    const float pos = static_cast<float>(wIdx) - delaySamples;
    const int i0 = static_cast<int>(std::floor(pos));
    const float frac = pos - static_cast<float>(i0);
    const float s0 = buf[i0 & mask];
    const float s1 = buf[(i0 + 1) & mask];
    return s0 + frac * (s1 - s0);
}

// 4-point Catmull-Rom / Hermite cubic circular buffer read at `delaySamples >= 1.0` behind `wIdx`.
inline float hermite4Ring(const float* buf, int mask, int wIdx, float delaySamples) {
    const float d = (delaySamples < 1.0f) ? 1.0f : delaySamples;
    const float pos = static_cast<float>(wIdx) - d;
    const int i1 = static_cast<int>(std::floor(pos));
    const float t = pos - static_cast<float>(i1);
    const float y0 = buf[(i1 - 1) & mask];
    const float y1 = buf[i1 & mask];
    const float y2 = buf[(i1 + 1) & mask];
    const float y3 = buf[(i1 + 2) & mask];
    const float c0 = y1;
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + c0;
}

} // namespace eurovox
