// 音声の周波数帯ごとの強さをフレーム単位で求める（AE SDK には依存しない）
#pragma once

#include <cstddef>
#include <vector>

namespace afterfft {

// 1 つの周波数帯
struct Band {
    double lowHz = 20.0;
    double highHz = 250.0;
};

struct AnalyzerSettings {
    std::size_t fftSize = 2048;   // 2 のべき乗
    double floorDb = -60.0;       // これ以下は 0
    bool floorFromPeak = false;   // true なら floorDb を「帯域の最大レベルから何 dB 下か」として扱い、
                                  // 最大レベルを 100 の上端にする（曲の音量に左右されにくい）
    double attackMs = 10.0;       // 0 で即時に追従
    double releaseMs = 150.0;     // 0 で即時に減衰
    bool normalize = true;        // 帯域ごとに最大値を 100 にそろえる
};

// 解析結果: levels[band][frame]、値は 0〜100
struct AnalysisResult {
    std::vector<std::vector<double>> levels;
};

// samples: モノラルの音声（-1〜1）
// sampleRate: サンプルレート (Hz)
// fps: 出力するフレームレート
// frameCount: 出力するフレーム数
// frame0Sample: フレーム 0 の中心にあたるサンプル位置。フレーム i の中心は
//               frame0Sample + i * sampleRate / fps
AnalysisResult analyzeBands(const std::vector<float>& samples,
                            double sampleRate,
                            double fps,
                            std::size_t frameCount,
                            const std::vector<Band>& bands,
                            const AnalyzerSettings& settings,
                            double frame0Sample = 0.0);

// lowHz〜highHz を対数で等間隔に count 本へ分ける（隣どうしの帯域は境目を共有する）。
// スペクトラム表示用。低い帯域が FFT のビン幅（sampleRate / fftSize）より狭いと、
// 隣の帯域と同じビンを使うことになり、同じ値になる。
std::vector<Band> logSpacedBands(double lowHz, double highHz, std::size_t count);

// 1 つの窓（fftSize サンプル）の帯域レベルを dBFS で返す。
// フルスケール（振幅 1）の正弦波が帯域内にあれば約 0 dB。
std::vector<double> bandLevelsDb(const float* window,
                                 std::size_t fftSize,
                                 double sampleRate,
                                 const std::vector<Band>& bands);

}  // namespace afterfft
