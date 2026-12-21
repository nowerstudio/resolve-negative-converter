// Checks core/negconv_core.h against golden values from reference/negconv.py,
// and sanity-checks the histogram analyzer.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include "../core/negconv_core.h"

int main(int argc, char** argv) {
  const char* path = argc > 1 ? argv[1] : "tests/golden.csv";
  std::ifstream f(path);
  if (!f) { std::fprintf(stderr, "cannot open %s\n", path); return 2; }
  std::string line;
  int rows = 0, bad = 0;
  double worst = 0;
  while (std::getline(f, line)) {
    std::stringstream ss(line);
    double v[22]; std::string tok; int n = 0;
    while (std::getline(ss, tok, ',') && n < 22) v[n++] = std::atof(tok.c_str());
    if (n != 22) continue;
    negconv::Params p;
    for (int c = 0; c < 3; ++c) { p.base[c] = v[c]; p.black[c] = v[3 + c]; p.white[c] = v[6 + c]; p.offset[c] = v[9 + c]; }
    p.mode = (int)v[12]; p.contrast = v[13]; p.exposure = v[14]; p.output = (int)v[15];
    float in[3] = {(float)v[16], (float)v[17], (float)v[18]}, out[3];
    negconv::convertPixel(p, in, out);
    for (int c = 0; c < 3; ++c) {
      double err = std::fabs(out[c] - v[19 + c]);
      worst = std::max(worst, err);
      if (err > 2e-4) { ++bad; std::printf("row %d ch %d: got %.6f want %.6f\n", rows, c, out[c], v[19 + c]); }
    }
    ++rows;
  }
  std::printf("golden: %d rows, worst abs error %.2e, %d failures\n", rows, worst, bad);
  if (rows < 100 || bad) return 1;

  // analyzer: uniform density spread -> percentiles should land near the true ones
  float base[3] = {0.7f, 0.4f, 0.25f};
  negconv::Analyzer an(base);
  std::mt19937 rng(7);
  std::uniform_real_distribution<float> u(0.f, 2.f);   // density 0..2
  for (int i = 0; i < 400000; ++i) {
    float rgb[3];
    for (int c = 0; c < 3; ++c) rgb[c] = base[c] * std::pow(10.f, -u(rng));
    an.add(rgb);
  }
  negconv::Params p;
  an.finish(0.5f, 99.5f, p);
  for (int c = 0; c < 3; ++c) {
    if (std::fabs(p.black[c] - 0.01f) > 0.02f || std::fabs(p.white[c] - 1.99f) > 0.02f || std::fabs(p.offset[c]) > 0.01f) {
      std::printf("analyzer off on ch %d: black %.4f white %.4f offset %.4f\n", c, p.black[c], p.white[c], p.offset[c]);
      return 1;
    }
  }
  std::printf("analyzer ok (black %.3f white %.3f)\n", p.black[0], p.white[0]);
  return 0;
}
