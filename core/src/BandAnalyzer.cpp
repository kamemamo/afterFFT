#include "afterfft/BandAnalyzer.h"

#include "afterfft/FFT.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <limits>
#include <stdexcept>

namespace afterfft {

namespace {

const double kPi = std::acos(-1.0);

// 相対 Floor で、帯域の最大がこれより小さければ無音とみなす
const double kSilenceDb = -120.0;

std::vector<double> hannWindow(std::size_t n) {
    std::vector<double> w(n);
    for (std::size_t i = 0; i < n; ++i) {
        w[i] = 0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(i) / static_cast<double>(n));
    }
    return w;
}

// 時定数 ms をフレームごとの係数にする（0 なら即時）
double smoothingCoefficient(double ms, double fps) {
    if (ms <= 0.0 || fps <= 0.0) {
        return 0.0;
    }
    const double framesPerTau = (ms / 1000.0) * fps;
    return std::exp(-1.0 / framesPerTau);
}

}  // namespace

std::vector<double> bandLevelsDb(const float* window,
                                 std::size_t fftSize,
                                 double sampleRate,
                                 const std::vector<Band>& bands) {
    if (!isPowerOfTwo(fftSize)) {
        throw std::invalid_argument("FFT size must be a power of two");
    }

    // 窓は毎回作り直さないよう、サイズごとに使い回す
    static thread_local std::vector<double> cachedWindow;
    if (cachedWindow.size() != fftSize) {
        cachedWindow = hannWindow(fftSize);
    }
    const std::vector<double>& w = cachedWindow;

    double windowPower = 0.0;  // Σ w²
    std::vector<std::complex<double>> spectrum(fftSize);
    for (std::size_t i = 0; i < fftSize; ++i) {
        spectrum[i] = std::complex<double>(static_cast<double>(window[i]) * w[i], 0.0);
        windowPower += w[i] * w[i];
    }
    fftInPlace(spectrum);

    // 片側スペクトルのパワーを、平均パワー（Parseval）として扱えるように正規化する。
    // 振幅 A の正弦波は平均パワー A²/2 になり、 sqrt(2·P) が A に対応する。
    const double binHz = sampleRate / static_cast<double>(fftSize);
    const std::size_t nyquistBin = fftSize / 2;
    const double scale = 2.0 / (static_cast<double>(fftSize) * windowPower);

    std::vector<double> result;
    result.reserve(bands.size());
    for (const Band& band : bands) {
        const double lo = std::max(0.0, std::min(band.lowHz, band.highHz));
        const double hi = std::max(band.lowHz, band.highHz);
        std::size_t firstBin = static_cast<std::size_t>(std::ceil(lo / binHz));
        std::size_t lastBin = static_cast<std::size_t>(std::floor(hi / binHz));
        firstBin = std::max<std::size_t>(firstBin, 1);  // 直流成分は除く
        lastBin = std::min(lastBin, nyquistBin);

        double power = 0.0;
        if (lastBin < firstBin) {
            // 帯域がビン幅より狭いときは、中心周波数をはさむ 2 つのビンを距離で按分する。
            // いちばん近いビンを 1 つだけ使うと、隣の狭い帯域と同じ値になってしまうため。
            const double c = std::clamp((lo + hi) * 0.5 / binHz, 1.0, static_cast<double>(nyquistBin));
            const std::size_t k0 = static_cast<std::size_t>(std::floor(c));
            const std::size_t k1 = std::min(k0 + 1, nyquistBin);
            const double t = c - static_cast<double>(k0);
            power = (1.0 - t) * std::norm(spectrum[k0]) + t * std::norm(spectrum[k1]);
        } else {
            for (std::size_t k = firstBin; k <= lastBin; ++k) {
                power += std::norm(spectrum[k]);
            }
        }
        power *= scale;

        const double amplitude = std::sqrt(2.0 * power);
        const double db = amplitude > 0.0 ? 20.0 * std::log10(amplitude) : -std::numeric_limits<double>::infinity();
        result.push_back(db);
    }
    return result;
}

std::vector<Band> logSpacedBands(double lowHz, double highHz, std::size_t count) {
    std::vector<Band> bands;
    if (count == 0) {
        return bands;
    }
    const double lo = std::max(1.0, std::min(lowHz, highHz));
    const double hi = std::max({lowHz, highHz, lo * 1.0001});
    const double ratio = hi / lo;
    bands.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const double a = lo * std::pow(ratio, static_cast<double>(i) / static_cast<double>(count));
        const double b = lo * std::pow(ratio, static_cast<double>(i + 1) / static_cast<double>(count));
        bands.push_back({a, b});
    }
    bands.back().highHz = hi;  // 丸め誤差で上端がずれないように
    return bands;
}

AnalysisResult analyzeBands(const std::vector<float>& samples,
                            double sampleRate,
                            double fps,
                            std::size_t frameCount,
                            const std::vector<Band>& bands,
                            const AnalyzerSettings& settings,
                            double frame0Sample) {
    if (!isPowerOfTwo(settings.fftSize)) {
        throw std::invalid_argument("FFT size must be a power of two");
    }
    if (sampleRate <= 0.0 || fps <= 0.0) {
        throw std::invalid_argument("sampleRate and fps must be positive");
    }

    const std::size_t n = settings.fftSize;
    const double floorDb = std::min(settings.floorDb, -1.0);

    AnalysisResult result;
    result.levels.assign(bands.size(), std::vector<double>(frameCount, 0.0));

    // 1) 各フレームの帯域レベル (dBFS)
    std::vector<std::vector<double>> dbs(bands.size(), std::vector<double>(frameCount, 0.0));
    std::vector<float> window(n);
    for (std::size_t frame = 0; frame < frameCount; ++frame) {
        const long long center =
            std::llround(frame0Sample + static_cast<double>(frame) * sampleRate / fps);
        const long long start = center - static_cast<long long>(n / 2);
        for (std::size_t i = 0; i < n; ++i) {
            const long long idx = start + static_cast<long long>(i);
            window[i] = (idx >= 0 && idx < static_cast<long long>(samples.size()))
                            ? samples[static_cast<std::size_t>(idx)]
                            : 0.0f;
        }
        const std::vector<double> frameDbs = bandLevelsDb(window.data(), n, sampleRate, bands);
        for (std::size_t b = 0; b < bands.size(); ++b) {
            dbs[b][frame] = frameDbs[b];
        }
    }

    // 2) dB を 0〜100 に割り当てる
    //    絶対: floorDb → 0、0 dBFS → 100
    //    相対: (帯域の最大 + floorDb) → 0、帯域の最大 → 100
    for (std::size_t b = 0; b < bands.size(); ++b) {
        double top = 0.0;
        if (settings.floorFromPeak) {
            top = -std::numeric_limits<double>::infinity();
            for (double d : dbs[b]) {
                top = std::max(top, d);
            }
            if (top < kSilenceDb) {
                continue;  // ほぼ無音の帯域は 0 のまま（雑音を 100 に引き上げない）
            }
        }
        const double bottom = top + floorDb;
        for (std::size_t frame = 0; frame < frameCount; ++frame) {
            const double t = (dbs[b][frame] - bottom) / (top - bottom);
            result.levels[b][frame] = std::clamp(t, 0.0, 1.0) * 100.0;
        }
    }

    // 3) アタック／リリース
    const double attack = smoothingCoefficient(settings.attackMs, fps);
    const double release = smoothingCoefficient(settings.releaseMs, fps);
    for (std::vector<double>& series : result.levels) {
        double prev = 0.0;
        for (double& v : series) {
            const double c = v > prev ? attack : release;
            v = c * prev + (1.0 - c) * v;
            prev = v;
        }
    }

    // 4) 正規化
    if (settings.normalize) {
        for (std::vector<double>& series : result.levels) {
            const double peak = series.empty() ? 0.0 : *std::max_element(series.begin(), series.end());
            if (peak > 1e-9) {
                for (double& v : series) {
                    v = v / peak * 100.0;
                }
            }
        }
    }

    return result;
}

}  // namespace afterfft
