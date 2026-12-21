# Resolve Negative Converter

An OpenFX plugin for DaVinci Resolve that turns DSLR-scanned colour negatives into positives,
in the spirit of Negative Lab Pro. It is a normal OFX node, so it works on the Color page and
Fusion, and it does **not** need DCTL or scripting, both of which are Studio-only. The goal is
that it loads in the free version as well as Studio.

Status: **v0.1, unreleased.** The maths is verified against a Python reference; the plugin
itself has not yet been loaded in Resolve. Treat everything under "Known risks" as unconfirmed.

## How it works

1. **Film base**: sample the unexposed film border. Its colour (the orange mask) is the zero
   point of density for each channel.
2. **Density**: `D = -log10(T / base)` per channel, so the orange mask cancels out.
3. **Auto levels**: per-channel black/white from density percentiles of the frame interior,
   plus a midtone balance shift. Analysed once, stored as parameters, so the whole roll can
   reuse the values.
4. **Look**: *Neutral* (log -> linear -> display) or *Punchy* (lab-print style S-curve).
   Both are placeholders until the Noritsu / Frontier looks are researched and tuned.

## Using it

1. Put the clip's RAW decode on something neutral (Camera RAW tab, as-shot or daylight WB) and
   make sure the plugin sees linear-ish data. Pick **Output Encoding** to match the timeline.
2. Add the node, drag **Sample Point** onto the film border, press **Sample Film Base**.
3. Press **Auto Levels (this frame)**. Adjust Mode / Contrast / Exposure.
4. Copy the grade to the other frames of the roll (the parameters travel with it).

## Install (Windows)

Download the `NegativeConverter-windows` artifact from the latest successful Actions run, unzip,
copy `NegativeConverter.ofx.bundle` to `C:\Program Files\Common Files\OFX\Plugins\`, restart
Resolve. It then appears under *OpenFX > Nower Studio*.

## Build

    cmake -S . -B build
    cmake --build build --config Release
    ctest --test-dir build -C Release

CMake downloads a pinned OpenFX checkout; pass `-DOPENFX_DIR=/path/to/openfx` to use your own.
The bundle ends up in `build/bundle/`.

## Layout

- `core/negconv_core.h`: the conversion maths, header-only, no OpenFX dependency
- `plugin/NegativeConverter.cpp`: the OpenFX wrapper (float RGBA, CPU)
- `reference/`: Python reference implementation and `preview.py` for quick looks at RAW scans
- `tests/`: `golden.csv` (made by `reference/make_golden.py`) and the C++ test that checks the
  core against it to ~5e-7

## Known risks (verify in Resolve)

- The free version must accept a third-party OFX plugin. Many do, but some rely on Studio-only features.
- *Sample Film Base* and *Auto Levels* fetch the source image from inside a parameter-changed
  callback. Hosts differ on whether that is allowed; if Resolve returns no image the buttons will
  report an error and we will move analysis elsewhere.
- *Sample Point* is a plain position parameter. Whether Resolve draws an on-screen handle for it
  needs checking.
- Rendering is CPU only and float RGBA only; 24 MP frames should be fine but not fast.
