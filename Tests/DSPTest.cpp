#include "../Source/SpatialDSP.h"
#include <cstdint>
#include <iostream>
#include <stdexcept>

// Vérifie les promesses du moteur, sans JUCE.
namespace {
using Signal = std::vector<float>;
void require(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }

struct Noise
{
    uint32_t state = 22222;
    float next() { state = state * 1664525u + 1013904223u; return (float)(state >> 8) / 8388608.f - 1.f; }
};
double rms(const Signal& a, size_t from, size_t to)
{
    double sum = 0;
    for (size_t i = from; i < to; ++i) sum += (double)a[i] * a[i];
    return std::sqrt(sum / (double)(to - from));
}
double db(double ratio) { return 20. * std::log10(std::max(ratio, 1e-12)); }

struct Run { Signal l, r; };
Run process(const Signal& l, const Signal& r, double rate, float width, float depth, bool autoGain = true, bool mono = false, bool bypass = false)
{
    SpatialDSP dsp;
    dsp.autoGain = autoGain;
    dsp.setWidth(width); dsp.setDepth(depth); dsp.setMono(mono); dsp.setBypass(bypass);
    dsp.prepare(rate);
    Run out{l, r};
    for (size_t i = 0; i < l.size(); ++i)
    {
        dsp.tick(out.l[i], out.r[i]);
        require(std::isfinite(out.l[i]) && std::isfinite(out.r[i]), "Sortie non finie");
    }
    return out;
}
Signal sine(double hz, double rate, size_t n, float gain = .5f)
{
    Signal s(n);
    for (size_t i = 0; i < n; ++i) s[i] = gain * (float)std::sin(2. * 3.14159265358979 * hz * (double)i / rate);
    return s;
}
// Un mix plausible : un centre commun et deux éléments indépendants sur les côtés,
// avec un spectre qui retombe dans l'aigu comme de la musique (le bruit blanc, lui,
// met l'essentiel de son énergie au-dessus de 10 kHz dès qu'on monte en fréquence d'échantillonnage).
void mix(Signal& l, Signal& r, size_t n, double rate)
{
    Noise c{1}, a{77}, b{4242};
    l.resize(n); r.resize(n);
    const float k = (float)(1. - std::exp(-2. * 3.14159265358979 * 3000. / rate));
    float fl = 0, fr = 0;
    for (size_t i = 0; i < n; ++i)
    {
        const float centre = .3f * c.next();
        fl += k * (centre + .2f * a.next() - fl); fr += k * (centre + .2f * b.next() - fr);
        l[i] = 3.f * fl; r[i] = 3.f * fr;
    }
}
Signal sideOf(const Run& x) { Signal s(x.l.size()); for (size_t i = 0; i < s.size(); ++i) s[i] = .5f * (x.l[i] - x.r[i]); return s; }
double correlation(const Run& x, size_t from)
{
    double lr = 0, ll = 0, rr = 0;
    for (size_t i = from; i < x.l.size(); ++i) { lr += (double)x.l[i] * x.r[i]; ll += (double)x.l[i] * x.l[i]; rr += (double)x.r[i] * x.r[i]; }
    return lr / std::sqrt(ll * rr + 1e-18);
}
}

int main()
{
    try
    {
        for (double rate : {44100., 48000., 96000., 192000.})
        {
            const size_t n = (size_t)(rate * 3.), tail = (size_t)(rate * 2.);
            Signal l, r; mix(l, r, n, rate);

            // 1. Réglages neutres : rien ne change.
            auto neutral = process(l, r, rate, 100, 0);
            for (size_t i = 0; i < n; ++i) require(std::abs(neutral.l[i] - l[i]) < 1e-6f && std::abs(neutral.r[i] - r[i]) < 1e-6f, "Les reglages neutres modifient le signal");

            // 2. Bypass : entrée intacte, quel que soit le réglage.
            auto bypassed = process(l, r, rate, 200, 100, true, false, true);
            for (size_t i = 0; i < n; ++i) require(bypassed.l[i] == l[i] && bypassed.r[i] == r[i], "Le bypass modifie le signal");

            // 3. Compatibilité mono : la largeur ne touche pas à la somme L + R.
            for (float width : {0.f, 60.f, 150.f, 200.f})
            {
                auto wide = process(l, r, rate, width, 0, false);
                for (size_t i = 0; i < n; ++i) require(std::abs((wide.l[i] + wide.r[i]) - (l[i] + r[i])) < 1e-5f, "La largeur change la somme mono");
            }

            // 4. Largeur 0 % et bouton MONO : sortie strictement mono, même avec de la profondeur.
            auto narrow = process(l, r, rate, 0, 100);
            auto folded = process(l, r, rate, 200, 100, true, true);
            for (size_t i = tail; i < n; ++i)
            {
                require(std::abs(narrow.l[i] - narrow.r[i]) < 1e-5f, "Largeur 0 % n'est pas mono");
                require(std::abs(folded.l[i] - folded.r[i]) < 1e-4f, "Le bouton MONO n'est pas mono");
            }

            // 5. La largeur élargit vraiment, et rétrécit vraiment.
            const double sideIn = rms(sideOf({l, r}), tail, n);
            require(rms(sideOf(process(l, r, rate, 200, 0, false)), tail, n) > 1.8 * sideIn, "200 % n'elargit pas");
            require(rms(sideOf(process(l, r, rate, 50, 0, false)), tail, n) < .6 * sideIn, "50 % ne retrecit pas");

            // 6. Le bas reste au centre : à 200 %, le side grave n'est pas amplifié, le médium l'est.
            const Signal silence(n, 0.f);
            const auto low = sine(60, rate, n), midrange = sine(2000, rate, n);
            const double lowGain = rms(sideOf(process(low, silence, rate, 200, 0, false)), tail, n) / rms(sideOf({low, silence}), tail, n);
            const double midGain = rms(sideOf(process(midrange, silence, rate, 200, 0, false)), tail, n) / rms(sideOf({midrange, silence}), tail, n);
            require(lowGain < 1.1, "Le grave est elargi");
            // (sur un son pur, le centre décorrélé s'ajoute au side avec une phase quelconque : entre ×1,5 et ×2,5)
            require(midGain > 1.45 && midGain < 2.55, "Le medium n'est pas elargi");

            // 7. Une source mono s'ouvre au-delà de 100 %, sans passer hors phase.
            Signal monoSource(n); { Noise v{9}; for (auto& x : monoSource) x = .4f * v.next(); }
            const double opened = correlation(process(monoSource, monoSource, rate, 200, 0), tail);
            require(opened < .85 && opened > .2, "Une source mono ne s'ouvre pas correctement");
            require(correlation(process(monoSource, monoSource, rate, 100, 0), tail) > .999, "Une source mono est touchee a 100 %");

            // 8. Niveau constant : tourner un potard ne rend pas le son plus fort.
            const float settings[][2]{{0, 0}, {50, 0}, {200, 0}, {100, 100}, {200, 100}, {150, 50}, {0, 100}};
            const double levelIn = std::hypot(rms(l, tail, n), rms(r, tail, n));
            for (const auto& s : settings)
            {
                auto out = process(l, r, rate, s[0], s[1]);
                require(std::abs(db(std::hypot(rms(out.l, tail, n), rms(out.r, tail, n)) / levelIn)) < 1., "Le niveau change avec les reglages");
            }

            // 9. Profondeur : des réflexions arrivent après le son direct, puis tout s'éteint.
            Signal click(n, 0.f); click[0] = 1.f;
            auto room = process(click, click, rate, 100, 100, false);
            require(rms(room.l, (size_t)(rate * .009), (size_t)(rate * .050)) > 1e-3, "Pas de reflexions");
            require(rms(room.l, (size_t)(rate * SpatialDSP::tailSeconds()), n) < 1e-5, "La queue depasse la duree annoncee");
            auto dryClick = process(click, click, rate, 100, 0, false);
            require(rms(dryClick.l, 1, n) < 1e-7, "Une queue existe sans profondeur");

            // 10. Profondeur : le direct perd de l'aigu par rapport au médium, le grave ne reçoit aucune réflexion.
            // (moyenne sur plusieurs sons purs : sur un seul, les réflexions s'ajoutent avec une phase quelconque)
            auto change = [&](std::initializer_list<double> tones)
            {
                double sum = 0;
                for (double hz : tones) { const auto tone = sine(hz, rate, n); sum += db(rms(process(tone, tone, rate, 100, 100, false).l, tail, n) / rms(tone, tail, n)); }
                return sum / (double)tones.size();
            };
            require(change({8000, 9000, 10000, 11000, 12000}) < change({400, 500, 600, 700, 800}) - 2.5, "Les aigus ne reculent pas");
            require(std::abs(change({50, 60, 70}) + 2.5) < .5, "Le grave est colore par la profondeur");
        }
        std::cout << "PASS: neutre transparent, bypass exact, somme mono preservee, bas centre, source mono ouverte, niveau constant, reflexions et queue bornee, 44.1 a 192 kHz.\n";
    }
    catch (const std::exception& e) { std::cerr << "FAIL: " << e.what() << '\n'; return 1; }
    return 0;
}
