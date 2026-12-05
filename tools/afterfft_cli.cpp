// afterfft_cli: WAV ファイルを AE プラグインと同じ処理で解析し、フレームごとの帯域レベルを CSV で出す。
//
// 使い方:
//   afterfft_cli 入力.wav [--fps 30] [--fft 4096] [--floor -30] [--attack 10] [--release 150]
//                [--no-normalize] [--absolute] [--band 低Hz:高Hz ...]
//                [--spectrum N [--spec-low 40] [--spec-high 16000]] [--rms]
//   --band を省くと AE プラグインの既定（Bass 20:250 / Mid 250:4000 / High 4000:20000 / Custom 60:120）
//   Floor は既定で「帯域の最大から何 dB 下か」（AE の Floor From Peak オンと同じ）。
//   --absolute を付けると dBFS の絶対値として扱う
//   --spectrum N で、--spec-low〜--spec-high（既定 40〜16000Hz）を対数で N 本に分けた帯域を後ろに足す
//   （AE の Band Count と同じ）
//   --rms は帯域ではなく全体の RMS (dBFS) を出す（ステムの音量の目安用）
#include "afterfft/BandAnalyzer.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace {

struct Wav {
    double sampleRate = 0;
    std::vector<float> mono;
};

bool readWav(const char* path, Wav& out, std::string& error) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        error = "ファイルを開けません";
        return false;
    }
    std::vector<char> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    auto u16 = [&](std::size_t o) { uint16_t v; std::memcpy(&v, &data[o], 2); return v; };
    auto u32 = [&](std::size_t o) { uint32_t v; std::memcpy(&v, &data[o], 4); return v; };
    if (data.size() < 12 || std::memcmp(&data[0], "RIFF", 4) || std::memcmp(&data[8], "WAVE", 4)) {
        error = "WAV ではありません";
        return false;
    }
    uint16_t format = 0, channels = 0, bits = 0;
    uint32_t rate = 0;
    std::size_t pos = 12, dataOff = 0, dataLen = 0;
    while (pos + 8 <= data.size()) {
        const uint32_t len = u32(pos + 4);
        if (!std::memcmp(&data[pos], "fmt ", 4)) {
            format = u16(pos + 8);
            channels = u16(pos + 10);
            rate = u32(pos + 12);
            bits = u16(pos + 22);
            if (format == 0xFFFE && len >= 26) format = u16(pos + 32);  // WAVE_FORMAT_EXTENSIBLE
        } else if (!std::memcmp(&data[pos], "data", 4)) {
            dataOff = pos + 8;
            dataLen = std::min<std::size_t>(len, data.size() - dataOff);
        }
        pos += 8 + len + (len & 1);
    }
    if (!dataOff || !channels || !rate) {
        error = "fmt / data チャンクが見つかりません";
        return false;
    }
    const std::size_t bytes = bits / 8;
    const std::size_t frames = dataLen / (bytes * channels);
    out.sampleRate = rate;
    out.mono.assign(frames, 0.0f);
    for (std::size_t i = 0; i < frames; ++i) {
        double sum = 0;
        for (std::size_t c = 0; c < channels; ++c) {
            const char* p = &data[dataOff + (i * channels + c) * bytes];
            double v = 0;
            if (format == 3 && bits == 32) {
                float x; std::memcpy(&x, p, 4); v = x;
            } else if (format == 1 && bits == 16) {
                int16_t x; std::memcpy(&x, p, 2); v = x / 32768.0;
            } else if (format == 1 && bits == 24) {
                int32_t x = (static_cast<uint8_t>(p[0]) | (static_cast<uint8_t>(p[1]) << 8) |
                             (static_cast<int8_t>(p[2]) * 65536));
                v = x / 8388608.0;
            } else if (format == 1 && bits == 32) {
                int32_t x; std::memcpy(&x, p, 4); v = x / 2147483648.0;
            } else {
                error = "対応していないサンプル形式です（16/24/32bit 整数、32bit float のみ）";
                return false;
            }
            sum += v;
        }
        out.mono[i] = static_cast<float>(sum / channels);
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s input.wav [--fps 30] [--fft 4096] [--floor -30] [--attack 10] "
                             "[--release 150] [--no-normalize] [--absolute] [--band lo:hi ...] "
                             "[--spectrum N [--spec-low 40] [--spec-high 16000]] [--rms]\n", argv[0]);
        return 2;
    }
    double fps = 30;
    bool rms = false;
    int spectrum = 0;
    double specLow = 40, specHigh = 16000;
    afterfft::AnalyzerSettings st;
    st.fftSize = 4096;  // ここから 3 行は AE プラグインの既定に合わせる
    st.floorDb = -30;
    st.floorFromPeak = true;
    std::vector<afterfft::Band> bands;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() { return (i + 1 < argc) ? argv[++i] : "0"; };
        if (a == "--fps") fps = std::atof(next());
        else if (a == "--fft") st.fftSize = static_cast<std::size_t>(std::atoi(next()));
        else if (a == "--floor") st.floorDb = std::atof(next());
        else if (a == "--attack") st.attackMs = std::atof(next());
        else if (a == "--release") st.releaseMs = std::atof(next());
        else if (a == "--no-normalize") st.normalize = false;
        else if (a == "--absolute") st.floorFromPeak = false;
        else if (a == "--rms") rms = true;
        else if (a == "--spectrum") spectrum = std::atoi(next());
        else if (a == "--spec-low") specLow = std::atof(next());
        else if (a == "--spec-high") specHigh = std::atof(next());
        else if (a == "--band") {
            double lo = 0, hi = 0;
            if (std::sscanf(next(), "%lf:%lf", &lo, &hi) == 2) bands.push_back({lo, hi});
        }
    }
    if (bands.empty()) bands = {{20, 250}, {250, 4000}, {4000, 20000}, {60, 120}};
    if (spectrum > 0) {
        const auto spec = afterfft::logSpacedBands(specLow, specHigh, static_cast<std::size_t>(spectrum));
        bands.insert(bands.end(), spec.begin(), spec.end());
    }

    Wav wav;
    std::string error;
    if (!readWav(argv[1], wav, error)) {
        std::fprintf(stderr, "%s: %s\n", argv[1], error.c_str());
        return 1;
    }
    const std::size_t frames = static_cast<std::size_t>(wav.mono.size() / wav.sampleRate * fps);

    if (rms) {
        // フレームを中心にした fftSize サンプルの RMS
        std::printf("frame,rms_db\n");
        const long long half = static_cast<long long>(st.fftSize / 2);
        for (std::size_t f = 0; f < frames; ++f) {
            const long long c = std::llround(f * wav.sampleRate / fps);
            double sum = 0;
            for (long long k = c - half; k < c + half; ++k) {
                const double v = (k >= 0 && k < static_cast<long long>(wav.mono.size())) ? wav.mono[k] : 0.0;
                sum += v * v;
            }
            const double r = std::sqrt(sum / (2 * half));
            std::printf("%zu,%.2f\n", f, r > 0 ? 20 * std::log10(r) : -200.0);
        }
        return 0;
    }

    const afterfft::AnalysisResult res = afterfft::analyzeBands(wav.mono, wav.sampleRate, fps, frames, bands, st);
    std::printf("frame");
    for (const auto& b : bands) std::printf(",%.0f-%.0f", b.lowHz, b.highHz);
    std::printf("\n");
    for (std::size_t f = 0; f < frames; ++f) {
        std::printf("%zu", f);
        for (std::size_t b = 0; b < bands.size(); ++b) std::printf(",%.2f", res.levels[b][f]);
        std::printf("\n");
    }
    return 0;
}
