// 基数 2 の FFT（AE SDK には依存しない）
#pragma once

#include <complex>
#include <cstddef>
#include <vector>

namespace afterfft {

inline bool isPowerOfTwo(std::size_t n) { return n != 0 && (n & (n - 1)) == 0; }

// data をその場で順方向 FFT する。サイズは 2 のべき乗であること。
void fftInPlace(std::vector<std::complex<double>>& data);

}  // namespace afterfft
