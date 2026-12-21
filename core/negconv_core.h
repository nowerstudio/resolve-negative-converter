// Colour-negative -> positive conversion core. Header-only, no OpenFX dependency.
// Must stay numerically in step with reference/negconv.py (checked by tests/test_core.cpp).
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace negconv {

enum Mode { kNeutral = 0, kPunchy = 1 };
enum Output { kSRGB = 0, kGamma24 = 1, kLinear = 2 };

struct Params {
  float base[3]   = {0.70f, 0.40f, 0.25f};  // film base, linear RGB
  float black[3]  = {0.f, 0.f, 0.f};        // density at black (per channel)
  float white[3]  = {1.f, 1.f, 1.f};        // density at white (per channel)
  float offset[3] = {0.f, 0.f, 0.f};        // midtone balance shift (normalised units)
  int   mode = kNeutral;
  int   output = kSRGB;
  float contrast = 1.f;
  float exposure = 0.f;
};

constexpr float kEps = 1e-4f;
constexpr float kStops = 8.f;

inline float clamp01(float x) { return x < 0.f ? 0.f : (x > 1.f ? 1.f : x); }

inline float srgbOetf(float x) {
  x = clamp01(x);
  return x <= 0.0031308f ? 12.92f * x : 1.055f * std::pow(x, 1.f / 2.4f) - 0.055f;
}
inline float srgbEotf(float y) {
  return y <= 0.04045f ? y / 12.92f : std::pow((y + 0.055f) / 1.055f, 2.4f);
}

inline float density(float t, float base) { return -std::log10(std::max(t, kEps) / base); }

// in/out are RGB triplets (alpha handled by the caller).
inline void convertPixel(const Params& p, const float in[3], float out[3]) {
  float X[3], y[3];
  for (int c = 0; c < 3; ++c)
    X[c] = (density(in[c], p.base[c]) - p.black[c]) / (p.white[c] - p.black[c]) + p.offset[c] + p.exposure;

  if (p.mode == kNeutral) {
    const float floorE = std::pow(2.f, -kStops);
    for (int c = 0; c < 3; ++c) {
      float E = std::pow(2.f, (X[c] - 1.f) * kStops);
      E = std::max(E - floorE, 0.f) / (1.f - floorE);
      y[c] = 0.5f + (srgbOetf(E) - 0.5f) * p.contrast;
    }
  } else {
    const float pw = 1.35f * p.contrast;
    for (int c = 0; c < 3; ++c) {
      float xc = clamp01(X[c]);
      float a = std::pow(xc, pw), b = std::pow(1.f - xc, pw);
      y[c] = a / (a + b + 1e-9f);
    }
    float luma = 0.2126f * y[0] + 0.7152f * y[1] + 0.0722f * y[2];
    for (int c = 0; c < 3; ++c) y[c] = luma + (y[c] - luma) * 1.15f;
  }

  for (int c = 0; c < 3; ++c) {
    float v = clamp01(y[c]);                 // sRGB-encoded display value
    if (p.output == kLinear)       v = srgbEotf(v);
    else if (p.output == kGamma24) v = std::pow(srgbEotf(v), 1.f / 2.4f);
    out[c] = v;
  }
}

// ---- analysis --------------------------------------------------------------------------------
// Accumulates per-channel density histograms over the image interior, then yields black/white
// (percentiles) and a midtone balance offset. Matches reference analyze() to histogram resolution.
class Analyzer {
 public:
  static constexpr int kBins = 8192;
  static constexpr float kMin = -1.f, kMax = 4.f;

  explicit Analyzer(const float base[3]) : hist_(3 * kBins, 0) {
    for (int c = 0; c < 3; ++c) base_[c] = base[c];
  }
  void add(const float rgb[3]) {
    for (int c = 0; c < 3; ++c) {
      float d = density(rgb[c], base_[c]);
      int b = (int)((d - kMin) / (kMax - kMin) * kBins);
      b = std::min(std::max(b, 0), kBins - 1);
      ++hist_[c * kBins + b];
    }
    ++n_;
  }
  // value at fraction q in [0,1] of channel c, linear interpolation inside the bin
  float quantile(int c, double q) const {
    if (n_ == 0) return 0.f;
    double target = q * (double)(n_ - 1), cum = 0;
    const unsigned* h = &hist_[c * kBins];
    for (int b = 0; b < kBins; ++b) {
      if (cum + h[b] > target) {
        double frac = h[b] ? (target - cum + 0.5) / h[b] : 0.5;
        frac = std::min(std::max(frac, 0.0), 1.0);
        return kMin + (float)((b + frac) * (kMax - kMin) / kBins);
      }
      cum += h[b];
    }
    return kMax;
  }
  void finish(float loPct, float hiPct, Params& p) const {
    float med[3];
    for (int c = 0; c < 3; ++c) {
      p.black[c] = quantile(c, loPct / 100.0);
      p.white[c] = quantile(c, hiPct / 100.0);
      float span = std::max(p.white[c] - p.black[c], 1e-3f);
      med[c] = (quantile(c, 0.5) - p.black[c]) / span;
    }
    float mean = (med[0] + med[1] + med[2]) / 3.f;
    for (int c = 0; c < 3; ++c) p.offset[c] = mean - med[c];
  }
  unsigned long long count() const { return n_; }

 private:
  float base_[3];
  std::vector<unsigned> hist_;
  unsigned long long n_ = 0;
};

}  // namespace negconv
