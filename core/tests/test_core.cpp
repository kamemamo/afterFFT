// 解析コアの簡易テスト（外部ライブラリなし）
#include "afterfft/BandAnalyzer.h"
#include "afterfft/FFT.h"

#include <cmath>
#include <complex>
#include <cstdio>
#include <vector>

using namespace afterfft;

namespace {

int failures = 0;

void check(bool ok, const char* what, double value = NAN) {
    if (ok) {
        std::printf("  OK   %s", what);
    } else {
        std::printf("  FAIL %s", what);
        ++failures;
    }
    if (!std::isnan(value)) {
        std::printf("  (%.3f)", value);
    }
    std::printf("\n");
}

const double kPi = std::acos(-1.0);
const double kRate = 48000.0;

std::vector<float> sine(double hz, double amplitude, double seconds) {
    std::vector<float> s(static_cast<std::size_t>(seconds * kRate));
    for (std::size_t i = 0; i < s.size(); ++i) {
        s[i] = static_cast<float>(amplitude * std::sin(2.0 * kPi * hz * static_cast<double>(i) / kRate));
    }
    return s;
}

const std::vector<Band> kBands = {{20, 250}, {250, 4000}, {4000, 20000}};

void testFftImpulse() {
    std::printf("FFT: インパルスは全ビンが 1\n");
    std::vector<std::complex<double>> d(16, 0.0);
    d[0] = 1.0;
    fftInPlace(d);
    bool ok = true;
    for (auto& c : d) ok = ok && std::abs(c - std::complex<double>(1.0, 0.0)) < 1e-12;
    check(ok, "impulse");
}

void testFullScaleSineIsZeroDb() {
    std::printf("bandLevelsDb: フルスケールの正弦波は約 0 dB\n");
    const auto s = sine(1000.0, 1.0, 0.1);
    const auto db = bandLevelsDb(s.data(), 2048, kRate, kBands);
    check(std::fabs(db[1]) < 0.5, "1kHz -> Mid ≈ 0 dB", db[1]);
    check(db[0] < -40.0, "1kHz -> Bass は小さい", db[0]);
    check(db[2] < -40.0, "1kHz -> High は小さい", db[2]);

    const auto half = sine(1000.0, 0.5, 0.1);
    const auto dbHalf = bandLevelsDb(half.data(), 2048, kRate, kBands);
    check(std::fabs(dbHalf[1] + 6.02) < 0.5, "振幅 0.5 -> 約 -6 dB", dbHalf[1]);
}

void testBandSeparation() {
    std::printf("analyzeBands: 周波数ごとに正しい帯域が反応する\n");
    AnalyzerSettings st;
    st.normalize = false;
    st.attackMs = 0;
    st.releaseMs = 0;

    struct Case { double hz; std::size_t band; const char* name; };
    const Case cases[] = {{100, 0, "100Hz -> Bass"}, {1000, 1, "1kHz -> Mid"}, {8000, 2, "8kHz -> High"}};
    for (const Case& c : cases) {
        const auto s = sine(c.hz, 0.8, 1.0);
        const auto r = analyzeBands(s, kRate, 30.0, 30, kBands, st);
        const double target = r.levels[c.band][15];
        bool othersLow = true;
        for (std::size_t b = 0; b < kBands.size(); ++b) {
            if (b != c.band) othersLow = othersLow && r.levels[b][15] < target * 0.5;
        }
        check(target > 90.0 && othersLow, c.name, target);
    }
}

void testSilence() {
    std::printf("analyzeBands: 無音はすべて 0（正規化オンでも 0 のまま）\n");
    std::vector<float> s(48000, 0.0f);
    const auto r = analyzeBands(s, kRate, 30.0, 30, kBands, AnalyzerSettings{});
    bool ok = true;
    for (auto& series : r.levels)
        for (double v : series) ok = ok && v == 0.0;
    check(ok, "silence");
}

void testReleaseAndNormalize() {
    std::printf("analyzeBands: リリースで減衰し、正規化で最大 100\n");
    // 前半 0.5 秒だけ 100Hz、後半は無音
    auto s = sine(100.0, 0.3, 1.0);
    for (std::size_t i = s.size() / 2; i < s.size(); ++i) s[i] = 0.0f;

    AnalyzerSettings st;
    st.attackMs = 0;
    st.releaseMs = 200;
    st.normalize = true;
    const auto r = analyzeBands(s, kRate, 30.0, 30, kBands, st);
    const auto& bass = r.levels[0];

    double peak = 0;
    for (double v : bass) peak = std::max(peak, v);
    check(std::fabs(peak - 100.0) < 1e-9, "最大値が 100", peak);
    // 無音になった直後（フレーム 17〜18）はまだ残っていて、最後（29）にはほぼ消えている
    check(bass[18] > 10.0, "無音直後はリリースで残る", bass[18]);
    check(bass[29] < bass[18] * 0.3, "時間がたつと減衰する", bass[29]);
}

void testFloorFromPeak() {
    std::printf("analyzeBands: 相対 Floor は音量によらず同じ値になる\n");
    // 前半は振幅 a、後半は 20 dB 小さい振幅 a/10 の 100Hz
    auto twoLevels = [](double a) {
        auto s = sine(100.0, a, 1.0);
        for (std::size_t i = s.size() / 2; i < s.size(); ++i) s[i] *= 0.1f;
        return s;
    };
    AnalyzerSettings st;
    st.floorFromPeak = true;
    st.floorDb = -40;
    st.normalize = false;
    st.attackMs = 0;
    st.releaseMs = 0;
    const auto loud = analyzeBands(twoLevels(0.5), kRate, 30.0, 30, kBands, st);
    const auto quiet = analyzeBands(twoLevels(0.02), kRate, 30.0, 30, kBands, st);
    check(std::fabs(loud.levels[0][5] - 100.0) < 1.0, "大きい区間が 100", loud.levels[0][5]);
    check(std::fabs(loud.levels[0][25] - 50.0) < 2.0, "20 dB 小さい区間が 50（-40 dB の半分）", loud.levels[0][25]);
    check(std::fabs(loud.levels[0][25] - quiet.levels[0][25]) < 1.0, "全体が 28 dB 小さくても同じ値",
          quiet.levels[0][25]);

    std::vector<float> silence(48000, 0.0f);
    const auto r = analyzeBands(silence, kRate, 30.0, 30, kBands, st);
    bool ok = true;
    for (auto& series : r.levels)
        for (double v : series) ok = ok && v == 0.0;
    check(ok, "無音は 0 のまま");
}

void testLogSpacedBands() {
    std::printf("logSpacedBands: 対数で等間隔に分ける\n");
    const auto b = logSpacedBands(40, 16000, 16);
    bool contiguous = true;
    bool sameRatio = true;
    const double r0 = b[0].highHz / b[0].lowHz;
    for (std::size_t i = 0; i < b.size(); ++i) {
        if (i > 0) contiguous = contiguous && std::fabs(b[i].lowHz - b[i - 1].highHz) < 1e-9;
        sameRatio = sameRatio && std::fabs(b[i].highHz / b[i].lowHz - r0) < 1e-6;
    }
    check(b.size() == 16, "本数");
    check(b.front().lowHz == 40.0 && b.back().highHz == 16000.0, "両端が指定どおり");
    check(contiguous, "すき間なく並ぶ");
    check(sameRatio, "どの帯域も上下の比が同じ", r0);
    check(logSpacedBands(40, 16000, 0).empty(), "0 本なら空");

    std::printf("analyzeBands: 正弦波はその周波数を含む帯域だけが反応する\n");
    AnalyzerSettings st;
    st.attackMs = 0;
    st.releaseMs = 0;
    st.normalize = false;
    st.floorFromPeak = false;
    st.fftSize = 4096;
    const auto s = sine(1000.0, 0.5, 1.0);
    const auto r = analyzeBands(s, kRate, 30.0, 30, b, st);
    std::size_t hit = 0;
    for (std::size_t i = 0; i < b.size(); ++i) {
        if (b[i].lowHz <= 1000.0 && 1000.0 < b[i].highHz) hit = i;
    }
    bool othersLow = true;
    for (std::size_t i = 0; i < b.size(); ++i) {
        if (i != hit && (i + 1 < hit || i > hit + 1)) othersLow = othersLow && r.levels[i][15] < 20.0;
    }
    check(r.levels[hit][15] > 80.0, "1kHz を含む帯域が大きい", r.levels[hit][15]);
    check(othersLow, "2 本以上離れた帯域は小さい");
}

}  // namespace

int main() {
    testFftImpulse();
    testFullScaleSineIsZeroDb();
    testBandSeparation();
    testSilence();
    testReleaseAndNormalize();
    testFloorFromPeak();
    testLogSpacedBands();
    if (failures) {
        std::printf("\n%d 件失敗\n", failures);
        return 1;
    }
    std::printf("\nすべて成功\n");
    return 0;
}
