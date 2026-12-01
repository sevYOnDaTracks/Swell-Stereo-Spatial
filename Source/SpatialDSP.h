#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// Swell Spatial : largeur et profondeur d'une image stéréo, sans latence.
//
// Règles tenues par construction :
//  - à LARGEUR 100 % et PROFONDEUR 0 %, le signal ressort identique ;
//  - l'élargissement n'ajoute que du « side » : la somme mono reste celle de l'entrée ;
//  - sous 120 Hz, le side n'est jamais amplifié (le bas reste au centre) ;
//  - le niveau perçu reste constant quand on tourne les potards (gain automatique lent).
/** Points de départ par type de source : largeur et profondeur, en %. */
struct SpatialPreset { const char* name; float width, depth; }; // name : UTF-8
inline constexpr std::array<SpatialPreset, 11> spatialPresets{{
    {"Neutre", 100, 0},          // rien ne change
    {"Voix lead", 110, 8},      // devant et au centre, juste un peu d'air
    {"Harmonies", 165, 35},  // larges, derrière la voix principale
    {"Ad-libs", 180, 22},        // sur les côtés, pour laisser le centre au lead
    {"Guitare", 140, 18},
    {"Piano", 150, 14},
    {"Pad", 190, 55},            // très large, au fond
    {"Bus mélodies", 135, 12},
    {"Bus batterie", 115, 10},       // un peu d'ouverture, le kick reste au centre
    {"Basse / 808", 40, 0},       // resserré, sans réflexions
    {"Master", 108, 0},          // retouche légère, compatible mono
}};

class SpatialDSP
{
public:
    static constexpr float bassHz = 120.f;

    bool autoGain = true; // désactivé dans certains tests pour mesurer le traitement nu

    void prepare(double sampleRate)
    {
        sr = sampleRate;
        sideHp.setHighPass(bassHz, sr);
        midHp.setHighPass(150.f, sr);
        const float decorMs[4]{1.13f, 2.57f, 4.03f, 6.71f};
        for (size_t i = 0; i < 4; ++i) decor[i].prepare(samples(decorMs[i]), .55f);
        erDiffL.prepare(samples(3.1f), .5f);
        erDiffR.prepare(samples(3.7f), .5f);

        // Premières réflexions : six échos courts, de plus en plus faibles, répartis gauche/droite.
        const float tapMs[taps]{11.3f, 17.9f, 23.3f, 29.9f, 37.1f, 43.7f};
        const float tapGain[taps]{.50f, .42f, .36f, .30f, .25f, .20f};
        const float tapPan[taps]{-.7f, .6f, -.4f, .8f, -.9f, .3f};
        int longest = 1;
        for (int i = 0; i < taps; ++i)
        {
            tapDelay[i] = samples(tapMs[i]);
            longest = std::max(longest, tapDelay[i]);
            const float angle = (tapPan[i] + 1.f) * .25f * pi;
            tapL[i] = tapGain[i] * std::cos(angle);
            tapR[i] = tapGain[i] * std::sin(angle);
        }
        int size = 1;
        while (size <= longest + 1) size <<= 1;
        erLine.assign((size_t)size, 0.f);
        erMask = size - 1;

        smooth = coefficient(.020);
        fade = coefficient(.008);
        airCoef = 1.f - std::exp(-2.f * pi * 5000.f / (float)sr);
        erCoef = 1.f - std::exp(-2.f * pi * 4500.f / (float)sr);
        energyCoef = coefficient(.300);
        gainCoef = coefficient(.030);
        meterCoef = coefficient(.150);
        reset();
    }

    void reset()
    {
        sideHp.reset(); midHp.reset();
        for (auto& a : decor) a.reset();
        erDiffL.reset(); erDiffR.reset();
        std::fill(erLine.begin(), erLine.end(), 0.f);
        erPos = 0;
        airL = airR = erLpL = erLpR = 0;
        energyIn = energyOut = 0; gain = 1;
        sumLR = sumLL = sumRR = 0;
        snap();
    }

    void setWidth(float percent) { widthTarget = std::clamp(percent, 0.f, 200.f) * .01f; }
    void setDepth(float percent) { depthTarget = std::clamp(percent, 0.f, 100.f) * .01f; }
    void setMono(bool on) { monoTarget = on ? 1.f : 0.f; }
    void setBypass(bool on) { wetTarget = on ? 0.f : 1.f; }
    /** Place les réglages lissés directement sur leur cible (début de lecture, tests). */
    void snap() { width = widthTarget; depth = depthTarget; mono = monoTarget; wet = wetTarget; }

    /** Corrélation de la sortie : +1 mono, 0 décorrélé, −1 hors phase. */
    float correlation() const
    {
        const double d = std::sqrt(sumLL * sumRR);
        return d > 1e-12 ? (float)std::clamp(sumLR / d, -1., 1.) : 1.f;
    }
    /** Queue des réflexions, en secondes. */
    static double tailSeconds() { return .25; }

    void tick(float& left, float& right)
    {
        const float inL = left, inR = right;
        width += smooth * (widthTarget - width);
        depth += smooth * (depthTarget - depth);
        mono += fade * (monoTarget - mono);
        wet += fade * (wetTarget - wet);
        // Fin de fondu : on se pose exactement sur la cible, pour un bypass bit à bit.
        if (std::abs(monoTarget - mono) < 1e-4f) mono = monoTarget;
        if (std::abs(wetTarget - wet) < 1e-4f) wet = wetTarget;

        // ── Largeur ──
        const float mid = .5f * (inL + inR), side = .5f * (inL - inR);
        const float sideHigh = sideHp.tick(side);
        const float sideLow = side - sideHigh; // complément exact : low + high = side
        const float midHigh = midHp.tick(mid);
        // Au-delà de 100 %, un peu de centre décorrélé part dans le side : une source mono
        // s'ouvre aussi, et ce qu'on ajoute s'annule quand on somme L + R.
        float spread = midHigh;
        for (auto& a : decor) spread = a.tick(spread);
        const float narrow = std::min(width, 1.f), extra = std::max(width - 1.f, 0.f);
        const float wide = sideLow * narrow + sideHigh * width + extra * .5f * spread;
        float l = mid + wide, r = mid - wide;

        // ── Profondeur : premières réflexions, un peu moins d'air, direct en retrait ──
        erLine[(size_t)erPos] = midHigh;
        float eL = 0, eR = 0;
        for (int i = 0; i < taps; ++i)
        {
            const float v = erLine[(size_t)((erPos - tapDelay[i]) & erMask)];
            eL += tapL[i] * v; eR += tapR[i] * v;
        }
        erPos = (erPos + 1) & erMask;
        erLpL += erCoef * (eL - erLpL); erLpR += erCoef * (eR - erLpR);
        eL = erDiffL.tick(erLpL); eR = erDiffR.tick(erLpR);
        // Les réflexions suivent la largeur : à 0 % la sortie est strictement mono.
        const float eMid = .5f * (eL + eR), eSide = .5f * (eL - eR) * narrow;
        airL += airCoef * (l - airL); airR += airCoef * (r - airR);
        const float air = .7f * depth, direct = 1.f - .25f * depth, room = .6f * depth;
        l = direct * (l - air * (l - airL)) + room * (eMid + eSide);
        r = direct * (r - air * (r - airR)) + room * (eMid - eSide);

        // ── Niveau constant ──
        energyIn += energyCoef * ((double)inL * inL + (double)inR * inR - energyIn);
        energyOut += energyCoef * ((double)l * l + (double)r * r - energyOut);
        float target = 1.f;
        if (autoGain)
        {
            // Sous −70 dB on fige le gain : pas de remontée des queues ni du silence.
            target = energyIn > 1e-7 ? (float)std::clamp(std::sqrt(energyIn / std::max(energyOut, 1e-12)), .5, 2.) : gain;
        }
        gain += gainCoef * (target - gain);
        l *= gain; r *= gain;

        // ── Écoute mono, bypass fondu ──
        const float sum = .5f * (l + r);
        l += mono * (sum - l); r += mono * (sum - r);
        left = inL + wet * (l - inL);
        right = inR + wet * (r - inR);

        sumLR += meterCoef * ((double)left * right - sumLR);
        sumLL += meterCoef * ((double)left * left - sumLL);
        sumRR += meterCoef * ((double)right * right - sumRR);
    }

private:
    static constexpr float pi = 3.14159265358979f;
    static constexpr int taps = 6;

    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void setHighPass(float hz, double sampleRate)
        {
            const double w = 2. * 3.14159265358979323846 * hz / sampleRate, c = std::cos(w);
            const double alpha = std::sin(w) / (2. * .70710678118654752);
            const double a0 = 1. + alpha;
            b0 = (1. + c) * .5 / a0; b1 = -(1. + c) / a0; b2 = b0;
            a1 = -2. * c / a0; a2 = (1. - alpha) / a0;
        }
        void reset() { z1 = z2 = 0; }
        float tick(float x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return (float)y;
        }
    };
    struct AllPass
    {
        std::vector<float> line; int pos = 0; float g = .5f;
        void prepare(int length, float feedback) { line.assign((size_t)std::max(1, length), 0.f); pos = 0; g = feedback; }
        void reset() { std::fill(line.begin(), line.end(), 0.f); pos = 0; }
        float tick(float x)
        {
            const float delayed = line[(size_t)pos], y = delayed - g * x;
            line[(size_t)pos] = x + g * y;
            if (++pos >= (int)line.size()) pos = 0;
            return y;
        }
    };

    int samples(float ms) const { return std::max(1, (int)std::lround(ms * .001 * sr)); }
    float coefficient(double seconds) const { return (float)(1. - std::exp(-1. / (seconds * sr))); }

    double sr = 48000;
    Biquad sideHp, midHp;
    std::array<AllPass, 4> decor;
    AllPass erDiffL, erDiffR;
    std::vector<float> erLine{0.f};
    int erPos = 0, erMask = 0;
    std::array<int, taps> tapDelay{};
    std::array<float, taps> tapL{}, tapR{};
    float widthTarget = 1, depthTarget = 0, monoTarget = 0, wetTarget = 1;
    float width = 1, depth = 0, mono = 0, wet = 1;
    float smooth = 0, fade = 0, airCoef = 0, erCoef = 0, energyCoef = 0, gainCoef = 0, meterCoef = 0;
    float airL = 0, airR = 0, erLpL = 0, erLpR = 0, gain = 1;
    double energyIn = 0, energyOut = 0, sumLR = 0, sumLL = 0, sumRR = 0;
};
