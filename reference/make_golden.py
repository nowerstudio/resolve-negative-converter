"""Writes tests/golden.csv: random pixels + params -> expected output from the Python reference."""
import numpy as np, os
from negconv import apply

rng = np.random.default_rng(12345)
rows = []
modes = ['neutral', 'punchy']
outs = ['srgb', 'gamma24', 'linear']
for i in range(240):
    base = rng.uniform([0.5, 0.25, 0.15], [0.9, 0.55, 0.4])
    black = rng.uniform(-0.1, 0.15, 3)
    white = black + rng.uniform(0.8, 1.8, 3)
    offset = rng.uniform(-0.08, 0.08, 3)
    mode = modes[i % 2]
    out = outs[(i // 2) % 3]
    contrast = rng.uniform(0.7, 1.4)
    exposure = rng.uniform(-0.15, 0.15)
    px = base * 10 ** (-rng.uniform(-0.1, 1.6, 3))   # transmission relative to base
    res = apply(px[None, None, :], base, black, white, offset, mode, contrast, exposure, out)[0, 0]
    rows.append([*base, *black, *white, *offset, modes.index(mode), contrast, exposure, outs.index(out), *px, *res])
here = os.path.dirname(os.path.abspath(__file__))
np.savetxt(os.path.join(here, '..', 'tests', 'golden.csv'), np.array(rows), delimiter=',', fmt='%.9g')
print(len(rows), 'rows')
