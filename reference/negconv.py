"""Reference colour-negative converter.

This is the source of truth for the maths in core/negconv_core.h. tests/golden.csv is
generated from it (reference/make_golden.py) and the C++ core must reproduce it.

Input is a LINEAR RGB float image of a DSLR-scanned negative plus a film-base patch.
"""
import numpy as np

EPS = 1e-4
STOPS = 8.0


def film_base(img, box):
    x0, x1, y0, y1 = box
    return np.median(img[y0:y1, x0:x1].reshape(-1, 3), axis=0)


def to_density(img, base):
    # density above film base, per channel; larger = more exposure in the scene
    return -np.log10(np.clip(img, EPS, None) / base)


def srgb_oetf(x):
    x = np.clip(x, 0, 1)
    return np.where(x <= 0.0031308, 12.92 * x, 1.055 * np.power(x, 1 / 2.4) - 0.055)


def srgb_eotf(y):
    return np.where(y <= 0.04045, y / 12.92, np.power((y + 0.055) / 1.055, 2.4))


def analyze(img, base, interior, lo=0.5, hi=99.5):
    """Auto levels: per-channel black/white (density percentiles) and a midtone balance offset."""
    x0, x1, y0, y1 = interior
    ref = to_density(img, base)[y0:y1, x0:x1].reshape(-1, 3)
    black = np.percentile(ref, lo, axis=0)
    white = np.percentile(ref, hi, axis=0)
    med = (np.median(ref, axis=0) - black) / (white - black)
    offset = med.mean() - med
    return black, white, offset


def apply(img, base, black, white, offset, mode='neutral', contrast=1.0, exposure=0.0, output='srgb'):
    D = to_density(img, base)
    X = (D - black) / (white - black) + offset + exposure
    if mode == 'neutral':
        E = np.power(2.0, (X - 1.0) * STOPS)
        E = np.clip(E - 2.0 ** (-STOPS), 0, None) / (1 - 2.0 ** (-STOPS))
        y = srgb_oetf(E)
        y = 0.5 + (y - 0.5) * contrast
    elif mode == 'punchy':
        p = 1.35 * contrast
        Xc = np.clip(X, 0, 1)
        y = Xc ** p / (Xc ** p + (1 - Xc) ** p + 1e-9)
        luma = (0.2126 * y[..., 0] + 0.7152 * y[..., 1] + 0.0722 * y[..., 2])[..., None]
        y = luma + (y - luma) * 1.15
    else:
        raise ValueError(mode)
    y = np.clip(y, 0, 1)          # y is now sRGB-encoded display value
    if output == 'srgb':
        return y
    lin = srgb_eotf(y)
    if output == 'linear':
        return lin
    if output == 'gamma24':
        return np.power(lin, 1 / 2.4)
    raise ValueError(output)


def convert(img, base, interior, **kw):
    black, white, offset = analyze(img, base, interior, kw.pop('lo', 0.5), kw.pop('hi', 99.5))
    return apply(img, base, black, white, offset, **kw)
