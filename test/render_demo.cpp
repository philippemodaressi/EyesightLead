// Testrigg: syntetiserar en Strat-lik bluesfras (Karplus-Strong med bends/vibrato),
// kör den genom ToneEngine och skriver DI + bearbetad WAV.
// Bygg: g++ -O2 -std=c++17 -I../Source render_demo.cpp -o render_demo
#include "ToneDSP.h"
#include <cstdio>
#include <cstdint>
#include <random>
#include <cstdlib>

struct Note { double t, dur, midi, bend, vib; };

static void writeWav(const char* path, const std::vector<float>& L, const std::vector<float>& R, int fs) {
    FILE* f = std::fopen(path, "wb"); if (!f) return;
    uint32_t n = (uint32_t) L.size(), data = n * 4, riff = 36 + data; uint16_t ch = 2, bits = 16, fmt = 1, ba = 4;
    uint32_t sr = fs, br = fs * 4, sz = 16;
    std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f);
    std::fwrite(&sz, 4, 1, f); std::fwrite(&fmt, 2, 1, f); std::fwrite(&ch, 2, 1, f); std::fwrite(&sr, 4, 1, f);
    std::fwrite(&br, 4, 1, f); std::fwrite(&ba, 2, 1, f); std::fwrite(&bits, 2, 1, f);
    std::fwrite("data", 1, 4, f); std::fwrite(&data, 4, 1, f);
    for (uint32_t i = 0; i < n; ++i) {
        int16_t a = (int16_t) std::clamp(L[i] * 32767.0f, -32767.0f, 32767.0f);
        int16_t b = (int16_t) std::clamp(R[i] * 32767.0f, -32767.0f, 32767.0f);
        std::fwrite(&a, 2, 1, f); std::fwrite(&b, 2, 1, f);
    }
    std::fclose(f);
}

int main(int argc, char** argv) {
    const int shift = argc > 1 ? std::atoi(argv[1]) : -4;
    for (int k = 0; k < ctone::kRefBands && argc > 2 + k; ++k) ctone::refGains()[k] = std::atof(argv[2 + k]);
    const int fs = 48000;
    // E-moll pentatonisk lead, i andan av 70-talsblues (egen fras)
    std::vector<Note> ph = {
        {0.00,0.30,76,0,0},{0.30,0.30,79,0,0},{0.60,0.90,81,2,1},{1.50,0.25,79,0,0},{1.75,0.25,76,0,0},
        {2.00,1.00,74,0,1},{3.10,0.20,76,0,0},{3.30,0.20,79,0,0},{3.50,0.20,81,0,0},{3.70,1.20,84,0,1},
        {5.00,0.30,83,-1,0},{5.30,0.30,81,0,0},{5.60,0.30,79,0,0},{5.90,1.50,76,0,1}};
    const double total = 8.5;
    std::vector<float> di((size_t) (total * fs), 0.0f);
    std::mt19937 rng(1); std::uniform_real_distribution<float> U(-1, 1);
    for (auto& nt : ph) {
        double f0 = 440.0 * std::pow(2.0, (nt.midi + shift - 69) / 12.0);
        int maxLen = int(fs / (f0 * 0.8)) + 4; std::vector<float> line(maxLen + 4);
        int L0 = int(fs / f0); for (int i = 0; i < L0; ++i) line[i] = U(rng);
        // plockposition: kamfilter (nära stallet)
        double w = 0, prev = 0; int start = int(nt.t * fs), len = int((nt.dur + 0.6) * fs);
        std::vector<float> buf(maxLen + 4, 0.0f); for (int i = 0; i < L0; ++i) buf[i] = line[i] - 0.6f * line[(i + L0 / 7) % L0];
        double readPos = 0; int wpos = L0 % (maxLen + 4);
        for (int i = 0; i < len && start + i < (int) di.size(); ++i) {
            double tt = i / (double) fs, semis = 0;
            if (nt.bend != 0) semis = nt.bend * std::min(1.0, std::max(0.0, (tt - 0.08) / 0.12));
            if (nt.vib) semis += 0.35 * std::sin(2 * ctone::kPi * 5.5 * tt) * std::min(1.0, tt / 0.3);
            double f = f0 * std::pow(2.0, semis / 12.0), dly = fs / f;
            readPos = wpos - dly; while (readPos < 0) readPos += buf.size();
            int i0 = int(readPos), i1 = (i0 + 1) % buf.size(); double fr = readPos - i0;
            double s = buf[i0] * (1 - fr) + buf[i1] * fr;
            double y = 0.5 * (s + prev) * 0.9985; prev = s;
            buf[wpos] = (float) y; wpos = (wpos + 1) % buf.size();
            double envOff = (tt > nt.dur) ? std::exp(-(tt - nt.dur) * 25) : 1.0;
            di[start + i] += (float) (y * 0.35 * envOff);
            (void) w;
        }
    }
    ctone::ToneEngine eng; eng.prepare(fs, 512); ctone::Params p;
    auto env = [](const char* n, float d) { const char* v = std::getenv(n); return v ? (float) std::atof(v) : d; };
    p.comp1 = env("COMP1", p.comp1); p.comp2 = env("COMP2", p.comp2); p.fuzz = env("FUZZ", p.fuzz);
    p.room = env("ROOM", p.room); ctone::evenAmt() = env("EVEN", ctone::evenAmt()); ctone::emphDb() = env("EMPH", ctone::emphDb()); ctone::emphHz() = env("EMPHHZ", ctone::emphHz()); ctone::preHpHz() = env("PREHP", ctone::preHpHz()); ctone::dutyBias() = env("DUTY", ctone::dutyBias()); p.slap = env("SLAP", p.slap);
    eng.setParams(p);
    std::vector<float> L(di.size()), R(di.size());
    for (size_t i = 0; i < di.size(); i += 512) {
        int n = (int) std::min<size_t>(512, di.size() - i);
        eng.process(di.data() + i, L.data() + i, R.data() + i, n);
    }
    float pkDI = 0, pk = 0; double rmsDI = 0, rms = 0;
    for (size_t i = 0; i < di.size(); ++i) { pkDI = std::max(pkDI, std::fabs(di[i])); pk = std::max(pk, std::fabs(L[i]));
        rmsDI += di[i] * di[i]; rms += L[i] * L[i]; if (!std::isfinite(L[i])) { std::printf("NaN!\n"); return 1; } }
    std::printf("DI peak %.3f rms %.4f | ut peak %.3f rms %.4f | crest DI %.1f dB, ut %.1f dB\n", pkDI, std::sqrt(rmsDI / di.size()),
                pk, std::sqrt(rms / L.size()), 20 * std::log10(pkDI / std::sqrt(rmsDI / di.size())), 20 * std::log10(pk / std::sqrt(rms / L.size())));
    writeWav("demo_DI.wav", di, di, fs);
    writeWav("demo_EyesightLead.wav", L, R, fs);
    return 0;
}
