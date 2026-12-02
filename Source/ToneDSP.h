// ToneDSP.h - JUCE-oberoende ljudmotor for "Eyesight Lead" (Clapton ca 1974-75)
// Kedja: Strat-pickup -> tonratt -> FET-komp -> fuzz/överstyrt bord (DI)
//        (+ valfri forstarkare/kabinett) -> Opto-komp -> bords-EQ
//        -> slapback -> plattreverb (stereo). All olinjaritet 4x oversamplad.
#pragma once
#include <cmath>
#include <vector>
#include <array>
#include <algorithm>
#include <cstring>

namespace ctone {

constexpr double kPi = 3.14159265358979323846;
inline double dbToGain(double db) { return std::pow(10.0, db / 20.0); }

// ---------------------------------------------------------------- Biquad (RBJ)
struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    inline float process(float xin) {
        double x = xin, y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
    void reset() { z1 = z2 = 0; }
    void set(double nb0, double nb1, double nb2, double a0, double na1, double na2) {
        b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0; a1 = na1 / a0; a2 = na2 / a0;
    }
    static double clampF(double fs, double f) { return std::min(std::max(f, 10.0), fs * 0.45); }
    void lowpass(double fs, double f, double q) {
        double w = 2 * kPi * clampF(fs, f) / fs, c = std::cos(w), al = std::sin(w) / (2 * q);
        set((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void highpass(double fs, double f, double q) {
        double w = 2 * kPi * clampF(fs, f) / fs, c = std::cos(w), al = std::sin(w) / (2 * q);
        set((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void peak(double fs, double f, double q, double db) {
        double A = std::pow(10.0, db / 40.0), w = 2 * kPi * clampF(fs, f) / fs;
        double c = std::cos(w), al = std::sin(w) / (2 * q);
        set(1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void lowshelf(double fs, double f, double db) {
        double A = std::pow(10.0, db / 40.0), w = 2 * kPi * clampF(fs, f) / fs;
        double c = std::cos(w), al = std::sin(w) / 2 * std::sqrt(2.0), sA = std::sqrt(A);
        set(A * ((A + 1) - (A - 1) * c + 2 * sA * al), 2 * A * ((A - 1) - (A + 1) * c),
            A * ((A + 1) - (A - 1) * c - 2 * sA * al), (A + 1) + (A - 1) * c + 2 * sA * al,
            -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - 2 * sA * al);
    }
    void highshelf(double fs, double f, double db) {
        double A = std::pow(10.0, db / 40.0), w = 2 * kPi * clampF(fs, f) / fs;
        double c = std::cos(w), al = std::sin(w) / 2 * std::sqrt(2.0), sA = std::sqrt(A);
        set(A * ((A + 1) + (A - 1) * c + 2 * sA * al), -2 * A * ((A - 1) + (A + 1) * c),
            A * ((A + 1) + (A - 1) * c - 2 * sA * al), (A + 1) - (A - 1) * c + 2 * sA * al,
            2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - 2 * sA * al);
    }
};

struct OnePole {
    double a = 0, z = 0; bool hp = false;
    void lowpass(double fs, double f)  { a = std::exp(-2 * kPi * f / fs); hp = false; }
    void highpass(double fs, double f) { a = std::exp(-2 * kPi * f / fs); hp = true; }
    inline float process(float x) { z = (1 - a) * x + a * z; return hp ? (float) (x - z) : (float) z; }
    void reset() { z = 0; }
};

// ---------------------------------------------------- 4x oversampling (6:e ordn. Butterworth)
struct Oversampler4x {
    static constexpr int F = 4;
    std::array<Biquad, 3> up, down;
    void prepare(double fsBase) {
        const double fsOS = fsBase * F, fc = fsBase * 0.45;
        const double qs[3] = { 0.5176, 0.7071, 1.9319 };
        for (int i = 0; i < 3; ++i) { up[i].lowpass(fsOS, fc, qs[i]); down[i].lowpass(fsOS, fc, qs[i]); }
    }
    void reset() { for (auto& b : up) b.reset(); for (auto& b : down) b.reset(); }
    inline void upsample(float x, float* out) {
        for (int k = 0; k < F; ++k) {
            float v = (k == 0) ? x * F : 0.0f;
            for (auto& b : up) v = b.process(v);
            out[k] = v;
        }
    }
    inline float downsample(const float* in) {
        float v = 0;
        for (int k = 0; k < F; ++k) { v = in[k]; for (auto& b : down) v = b.process(v); }
        return v;
    }
};

// ---------------------------------------------------------------- Delay line
struct DelayLine {
    std::vector<float> buf; int w = 0;
    void resize(int n) { buf.assign(std::max(n, 2), 0.0f); w = 0; }
    void reset() { std::fill(buf.begin(), buf.end(), 0.0f); w = 0; }
    inline float read(int d) const { int i = w - d; if (i < 0) i += (int) buf.size(); return buf[i]; }
    inline void write(float x) { buf[w] = x; if (++w >= (int) buf.size()) w = 0; }
};

// ---------------------------------------------------- Plattreverb (Freeverb-variant)
struct Comb {
    std::vector<float> b; int i = 0; float store = 0, fb = 0.8f, damp = 0.3f;
    void resize(int n) { b.assign(n, 0.0f); i = 0; store = 0; }
    inline float process(float x) {
        float o = b[i]; store = o * (1 - damp) + store * damp;
        b[i] = x + store * fb; if (++i >= (int) b.size()) i = 0; return o;
    }
};
struct Allpass {
    std::vector<float> b; int i = 0;
    void resize(int n) { b.assign(n, 0.0f); i = 0; }
    inline float process(float x) {
        float bo = b[i], o = -x + bo; b[i] = x + bo * 0.5f; if (++i >= (int) b.size()) i = 0; return o;
    }
};
struct PlateReverb {
    std::array<Comb, 6> cl, cr; std::array<Allpass, 4> al, ar; DelayLine pre; int preSamps = 1;
    OnePole inHP, inLP;
    void prepare(double fs) {
        const double s = fs / 44100.0;
        const int cLen[6] = { 1116, 1188, 1277, 1356, 1422, 1491 };
        const int aLen[4] = { 556, 441, 341, 225 };
        for (int k = 0; k < 6; ++k) { cl[k].resize(int(cLen[k] * s * 0.8)); cr[k].resize(int((cLen[k] + 23) * s * 0.8));
                                      cl[k].fb = cr[k].fb = 0.80f; cl[k].damp = cr[k].damp = 0.28f; }
        for (int k = 0; k < 4; ++k) { al[k].resize(int(aLen[k] * s)); ar[k].resize(int((aLen[k] + 23) * s)); }
        preSamps = int(0.018 * fs); pre.resize(preSamps + 2);
        inHP.highpass(fs, 250.0); inLP.lowpass(fs, 6000.0);
    }
    inline void process(float x, float& oL, float& oR) {
        pre.write(inLP.process(inHP.process(x)));
        float in = pre.read(preSamps) * 0.06f, l = 0, r = 0;
        for (int k = 0; k < 6; ++k) { l += cl[k].process(in); r += cr[k].process(in); }
        for (int k = 0; k < 4; ++k) { l = al[k].process(l); r = ar[k].process(r); }
        oL = l; oR = r;
    }
};

// ---------------------------------------------------------------- Kompressor
// Feed-forward, mjukt kna, log-domän. "FET" = snabb 1176-typ, "Opto" = LA-2A-typ
// med tvåstegs, programberoende release.
struct Compressor {
    double fs = 48000; float thrDb = 0, ratio = 4, knee = 6, makeup = 1;
    float atk = 0, relFast = 0, relSlow = 0, envDb = 0, slowEnv = 0, det = 0, detK = 0; bool opto = false;
    void prepare(double sampleRate) { fs = sampleRate; envDb = 0; slowEnv = 0; det = 0; }
    static float coef(double fs, double sec) { return float(1.0 - std::exp(-1.0 / (sec * fs))); }
    void configure(float amount01, bool isOpto) {
        opto = isOpto;
        if (!opto) { thrDb = -45.0f * amount01; ratio = 20.0f; knee = 3.0f; detK = coef(fs, 0.004);
                     atk = coef(fs, 0.0004); relFast = coef(fs, 0.06); relSlow = relFast; }
        else       { thrDb = -36.0f * amount01; ratio = 10.0f; knee = 8.0f; detK = coef(fs, 0.012);
                     atk = coef(fs, 0.010); relFast = coef(fs, 0.08); relSlow = coef(fs, 1.2); }
        float gr = -thrDb * (1.0f - 1.0f / ratio);
        makeup = (float) dbToGain(gr * 0.6);
    }
    void reset() { envDb = 0; slowEnv = 0; det = 0; }
    inline float gainReductionDb(float lvlDb) const {
        float over = lvlDb - thrDb;
        if (2 * over < -knee) return 0;
        if (2 * std::fabs(over) <= knee) { float t = over + knee / 2; return (1 / ratio - 1) * t * t / (2 * knee); }
        return (1 / ratio - 1) * over;
    }
    inline float process(float x) {
        // FET: toppdetektor med kort hold, Opto: RMS (fotocell-tröghet)
        float a = opto ? x * x : std::fabs(x);
        if (!opto && a > det) det = a; else det += detK * (a - det);
        float lvl = opto ? 10.0f * std::log10(det * 2.0f + 1e-12f) : 20.0f * std::log10(det + 1e-6f);
        float target = -gainReductionDb(lvl);              // positiv dB reduktion
        if (target > envDb) envDb += atk * (target - envDb);
        else {
            float r = relFast;
            if (opto) { slowEnv += relSlow * (envDb - slowEnv); r = relFast * (1.0f / (1.0f + 0.25f * slowEnv)); }
            envDb += r * (target - envDb);
        }
        float y = x * (float) dbToGain(-envDb) * makeup;
        return opto ? y : std::tanh(y * 1.15f) / 1.15f;  // FET-steget färgar lite
    }
};

// ---------------------------------------------------------------- Parametrar
struct Params {
    int   pickup     = 3;    // 0 Neck, 1 Neck+Mid, 2 Mid, 3 Mid+Bridge, 4 Bridge
    float guitarTone = 8.0f; // 0..10
    float fuzz       = 8.0f; // 0..10  överstyrt bord / fuzz (hård klippning)
    float drive      = 3.0f; // 0..10  ampens gain (bara när DI/AMP > 0)
    float ampBlend   = 0.0f; // 0..10  0 = ren DI, 10 = bara förstärkare+kabinett
    float comp1      = 6.0f; // 0..10  FET (snabb)
    float comp2      = 5.0f; // 0..10  Opto (långsam)
    float bass       = 3.5f; // 0..10  mixerbords-EQ
    float mid        = 7.0f;
    float treble     = 5.5f;
    float sag        = 4.0f;
    float slap       = 1.5f; // slapback-mix
    float room       = 3.0f; // reverb-mix
    float output     = 0.0f; // dB
};

// ---------------------------------------------------------------- Referensmatchning
// EQ-kurva uppmätt mot det isolerade leadspåret (genomsnittsspektrum, 2/3-oktavband).
// Fuzz-voicingen (jämna övertoner, pulsbredd, för-HP) är också anpassad mot spåret.
constexpr int kRefBands = 10;
inline const double* refFreqs() { static const double f[kRefBands] = { 100, 160, 250, 400, 630, 1000, 1600, 2500, 4000, 6300 }; return f; }
inline float& evenAmt() { static float e = 2.0f; return e; }
inline float& emphDb()  { static float e = 3.0f; return e; }   // mittlyft in i fuzzen
inline float& emphHz()  { static float e = 1000.0f; return e; }
inline float& preHpHz() { static float e = 200.0f; return e; }  // tar bort grundton/bas före fuzzen
inline float& dutyBias() { static float e = 0.6f; return e; }  // svält-bias: ojämn pulsbredd i steg 2
inline double* refGains() { static double g[kRefBands] = { -3.7, 6.0, 9.0, -1.5, 0.7, -0.7, -5.6, 10.7, 6.4, 5.8 }; return g; }

// ---------------------------------------------------------------- Motorn
class ToneEngine {
public:
    void prepare(double sampleRate, int) {
        fs = sampleRate; fsOS = fs * Oversampler4x::F;
        os.prepare(fs); osBuf.assign(Oversampler4x::F, 0.0f);
        slapLine.resize(int(0.25 * fs));
        reverb.prepare(fs); c1.prepare(fs); c2.prepare(fs);
        dirty = true; updateFilters(); reset();
    }
    void reset() {
        for (auto* b : allBiquads()) b->reset();
        for (auto* o : allOnePoles()) o->reset();
        os.reset(); slapLine.reset(); env = 0; c1.reset(); c2.reset();
        reverb.prepare(fs);
    }
    void setParams(const Params& np) {
        if (std::memcmp(&np, &p, sizeof(Params)) != 0) { p = np; dirty = true; }
    }
    void process(const float* in, float* outL, float* outR, int n) {
        if (dirty) updateFilters();
        const float tgtG1 = (float) dbToGain(4.0 + p.drive * 3.0);
        const float tgtG2 = (float) dbToGain(p.drive * 1.4);
        const float tgtDI = (float) dbToGain(p.fuzz * 4.2);         // 0..42 dB in i fuzz/bord
        const float tgtDI2 = (float) dbToGain(p.fuzz * 1.5);        // andra klippsteget
        const float tgtOut = (float) dbToGain(p.output);
        const float blend = p.ampBlend / 10.0f;
        const float slapMix = p.slap / 10.0f * 0.45f, roomMix = p.room / 10.0f * 0.55f;
        const float sagAmt = p.sag / 10.0f, sm = 0.0015f;

        for (int i = 0; i < n; ++i) {
            g1 += (tgtG1 - g1) * sm; g2 += (tgtG2 - g2) * sm; gDI += (tgtDI - gDI) * sm; gDI2 += (tgtDI2 - gDI2) * sm; gOut += (tgtOut - gOut) * sm;

            float x = in[i];
            x = pkRes.process(x); x = pkBody.process(x); x = gtTone.process(x);

            // --- Komp 1 (FET) FÖRE fuzzen: pressar jämn hög nivå in -> långt sustain
            x = c1.process(x * 2.0f) * 0.5f;

            // 4x oversampling för all olinjäritet (DI-pre + ampväg)
            float* ob = osBuf.data();
            os.upsample(x, ob);
            for (int k = 0; k < Oversampler4x::F; ++k) {
                float v = ob[k];
                // --- DI-väg: överstyrd mic-pre/fuzz, två hårda asymmetriska klippsteg
                float di = diHP.process(v);
                di = fuzzEmph.process(di);                       // mer mitt/diskant in i klippningen
                di = geClip(di * gDI);                           // steg 1: germanium-asymmetri
                di = di + evenAmt() * (di * di - 0.25f * di * di * di * di); // jämna övertoner (2:a, 4:e)
                di = fuzzMid.process(di);                        // tämj fräset mellan stegen
                di = fuzzHP.process(di);
                di = geClip2((di + dutyBias()) * gDI2 * 1.3f) - geClip2(dutyBias() * gDI2 * 1.3f);                  // steg 2: mjukare, också asymmetriskt
                di = diLP.process(di);
                di = std::tanh(di * 0.8f + 0.05f) - std::tanh(0.05f); // ren DI vid fuzz=0
                // --- Ampväg
                float a = 0.0f;
                if (blend > 0.001f) {
                    a = couple1.process(v); a = bright.process(a);
                    a = tube(a * g1, 0.22f); a = miller1.process(a); a = couple2.process(a);
                    a = tube(a * g2 * 1.6f, -0.12f) * 0.9f; a = miller2.process(a);
                    a = ampStack.process(a) * 0.6f;
                    float e = std::fabs(a); env += (e > env ? atk : rel) * (e - env);
                    a = power(a * 1.8f / (1.0f + sagAmt * 1.6f * env));
                }
                ob[k] = blendOS(di, a, blend, k);
            }
            x = os.downsample(ob);
            x = dcBlock.process(x);

            // --- Komp 2 (Opto) efter: plattar ut allt till en vägg
            x = c2.process(x * 0.9f);

            // --- Mixerbords-EQ
            x = eqBass.process(x); x = eqMid.process(x); x = eqTreb.process(x); x = eqAir.process(x);
            for (auto& b : refEq) x = b.process(x);

            // --- Slapback + plattreverb
            float dl = slapLP.process(slapLine.read(slapSamps));
            slapLine.write(x + dl * 0.18f);
            float dry = x + dl * slapMix;
            float rl, rr; reverb.process(dry, rl, rr);
            outL[i] = (dry + rl * roomMix) * gOut * 0.24f;
            outR[i] = (dry + rr * roomMix) * gOut * 0.24f;
        }
    }

private:
    // ampvägen kabinettfiltreras på OS-takt för att kunna blandas före downsampling
    inline float blendOS(float di, float a, float blend, int) {
        if (blend > 0.001f) for (auto& b : cab) a = b.process(a);
        return di * (1.0f - blend) + a * blend * 1.4f;
    }
    static inline float tube(float x, float bias) {
        float y = std::tanh(x + bias) - std::tanh(bias);
        return y > 0 ? y : y * 0.85f + 0.15f * std::tanh(y * 1.5f);
    }
    // mjuk men skarp knä: x / (1+|x|^k)^(1/k)  (k högre = hårdare, mer fuzz)
    static inline float fuzzClip(float x, float k) {
        return x / std::pow(1.0f + std::pow(std::fabs(x), k), 1.0f / k);
    }
    // Germanium-transistor: positiv halvvåg rundas mjukt, negativ klipper tidigt och hårt
    // -> stark 2:a överton, som i originalet
    static inline float geClip(float x) {
        return x > 0 ? fuzzClip(x, 1.6f) : 0.38f * fuzzClip(x / 0.38f, 3.5f);
    }
    static inline float geClip2(float x) {
        return x > 0 ? fuzzClip(x, 2.0f) : 0.6f * fuzzClip(x / 0.6f, 2.5f);
    }
    static inline float power(float x) { return std::tanh(x * 0.9f) * 1.05f; }
    std::vector<Biquad*> allBiquads() {
        std::vector<Biquad*> v = { &pkRes, &pkBody, &gtTone, &bright, &ampStack, &eqBass, &eqMid, &eqTreb, &eqAir, &fuzzEmph, &fuzzMid };
        for (auto& b : cab) v.push_back(&b);
        for (auto& b : refEq) v.push_back(&b);
        return v;
    }
    std::vector<OnePole*> allOnePoles() {
        return { &couple1, &couple2, &miller1, &miller2, &dcBlock, &slapLP, &diHP, &diLP, &fuzzHP };
    }
    void updateFilters() {
        dirty = false;
        static const double resF[5] = { 2600, 3000, 3300, 3600, 4200 };
        static const double resDb[5] = { 4.0, 1.5, 4.5, 2.0, 5.0 };
        static const double bodyDb[5] = { 2.5, 1.5, 0.5, -0.5, -2.5 };
        const int pu = std::clamp(p.pickup, 0, 4);
        pkRes.peak(fs, resF[pu], 1.6, resDb[pu]);
        pkBody.lowshelf(fs, 250.0, bodyDb[pu]);
        gtTone.lowpass(fs, 1500.0 * std::pow(8.0, p.guitarTone / 10.0), 0.6 + p.guitarTone * 0.01);

        diHP.highpass(fsOS, preHpHz()); diLP.lowpass(fsOS, 7500.0);
        fuzzEmph.peak(fsOS, emphHz(), 0.6, emphDb());
        fuzzMid.peak(fsOS, 4500.0, 0.8, -6.0);
        fuzzHP.highpass(fsOS, 60.0);
        couple1.highpass(fsOS, 90.0);
        bright.highshelf(fsOS, 2500.0, 3.0 * (1.0 - p.drive / 10.0) + 1.0);
        miller1.lowpass(fsOS, 9000.0); couple2.highpass(fsOS, 45.0); miller2.lowpass(fsOS, 7000.0);
        ampStack.peak(fsOS, 650.0, 0.75, 2.0);
        atk = float(1.0 - std::exp(-1.0 / (0.004 * fsOS)));
        rel = float(1.0 - std::exp(-1.0 / (0.15 * fsOS)));
        cab[0].highpass(fsOS, 80.0, 0.8);  cab[1].peak(fsOS, 115.0, 1.3, 3.5);
        cab[2].peak(fsOS, 420.0, 1.1, -3.0); cab[3].peak(fsOS, 2600.0, 1.6, 4.0);
        cab[4].lowpass(fsOS, 5200.0, 0.7); cab[5].lowpass(fsOS, 6500.0, 0.55);

        c1.configure(p.comp1 / 10.0f, false);
        c2.configure(p.comp2 / 10.0f, true);

        dcBlock.highpass(fs, 20.0);
        eqBass.lowshelf(fs, 120.0, (p.bass - 5.0) * 2.4);
        eqMid.peak(fs, 1000.0, 0.8, (p.mid - 5.0) * 2.0);
        eqTreb.highshelf(fs, 3500.0, (p.treble - 5.0) * 2.4);
        eqAir.lowpass(fs, 12000.0, 0.7);   // 70-talsbord/tejp rullar av toppen
        for (int k = 0; k < kRefBands; ++k) refEq[k].peak(fs, refFreqs()[k], 2.1, refGains()[k]);
        slapSamps = std::max(1, int(0.118 * fs));
        slapLP.lowpass(fs, 2800.0);
    }

    double fs = 48000, fsOS = 192000;
    Params p; bool dirty = true;
    Biquad pkRes, pkBody, gtTone, bright, ampStack, eqBass, eqMid, eqTreb, eqAir, fuzzEmph, fuzzMid;
    std::array<Biquad, 6> cab; std::array<Biquad, kRefBands> refEq;
    OnePole couple1, couple2, miller1, miller2, dcBlock, slapLP, diHP, diLP, fuzzHP;
    Oversampler4x os; std::vector<float> osBuf;
    Compressor c1, c2;
    DelayLine slapLine; int slapSamps = 5000;
    PlateReverb reverb;
    float env = 0, atk = 0.01f, rel = 0.001f;
    float g1 = 10, g2 = 2, gDI = 2, gDI2 = 1, gOut = 1;
};

} // namespace ctone
