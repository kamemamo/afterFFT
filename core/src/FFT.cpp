#include "afterfft/FFT.h"

#include <cmath>
#include <stdexcept>
#include <utility>

namespace afterfft {

void fftInPlace(std::vector<std::complex<double>>& data) {
    const std::size_t n = data.size();
    if (!isPowerOfTwo(n)) {
        throw std::invalid_argument("FFT size must be a power of two");
    }

    // ビット反転の並べ替え
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            std::swap(data[i], data[j]);
        }
    }

    // バタフライ演算
    const double pi = std::acos(-1.0);
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const double angle = -2.0 * pi / static_cast<double>(len);
        const std::complex<double> wLen(std::cos(angle), std::sin(angle));
        for (std::size_t i = 0; i < n; i += len) {
            std::complex<double> w(1.0, 0.0);
            for (std::size_t k = 0; k < len / 2; ++k) {
                const std::complex<double> u = data[i + k];
                const std::complex<double> v = data[i + k + len / 2] * w;
                data[i + k] = u + v;
                data[i + k + len / 2] = u - v;
                w *= wLen;
            }
        }
    }
}

}  // namespace afterfft
