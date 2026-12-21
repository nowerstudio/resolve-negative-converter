"""Convert DSLR-scanned negative RAWs with the reference algorithm and write JPEG previews.

    pip install rawpy numpy opencv-python-headless
    python reference/preview.py out_dir a.NEF b.NEF ...

The film base is sampled from a patch on the left film border (fractions of the frame below);
adjust BASE_BOX if your border sits elsewhere.
"""
import os, sys
import cv2, numpy as np, rawpy
from negconv import film_base, convert

BASE_BOX = (0.017, 0.027, 0.19, 0.78)   # x0, x1, y0, y1 as fractions of width/height
INTERIOR = 0.05                          # ignore this fraction of each edge when analysing


def load_linear(path):
    with rawpy.imread(path) as r:
        rgb = r.postprocess(use_camera_wb=True, no_auto_bright=True, output_bps=16, half_size=True,
                            gamma=(1, 1), output_color=rawpy.ColorSpace.sRGB, user_flip=0)
    return rgb.astype(np.float32) / 65535.0


def main(out_dir, paths):
    os.makedirs(out_dir, exist_ok=True)
    for path in paths:
        a = load_linear(path)
        H, W, _ = a.shape
        box = (int(BASE_BOX[0] * W), int(BASE_BOX[1] * W), int(BASE_BOX[2] * H), int(BASE_BOX[3] * H))
        base = film_base(a, box)
        mx, my = int(W * INTERIOR), int(H * INTERIOR)
        stem = os.path.splitext(os.path.basename(path))[0]
        for mode in ('neutral', 'punchy'):
            out = convert(a, base, (mx, W - mx, my, H - my), mode=mode)
            img = cv2.cvtColor((out * 255 + .5).astype(np.uint8), cv2.COLOR_RGB2BGR)
            cv2.imwrite(os.path.join(out_dir, f'{stem}_{mode}.jpg'), img, [cv2.IMWRITE_JPEG_QUALITY, 90])
        print(stem, 'film base', np.round(base, 3))


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2:])
