# CurveClip EQ

JUCE 8 plugin: dynamic pre-EQ > oversampled curve shaper / soft clipper > post-EQ > safety limiter.

## Signal flow
input gain > (M/S) > 7 Hz DC block > 12-band dynamic TPT SVF EQ > up 1-16x > drive > pre-smooth >
curve LUT / soft clip > post-smooth > down > DC block > auto gain > (decode) > tilt/air/de-harsh >
dry/wet > output > lookahead limiter > delta / solo / bypass / phase / mono > meters

## Build
Windows (Visual Studio 2022 with C++, CMake, Git):

    cmake -B build -G "Visual Studio 17 2022" -A x64
    cmake --build build --config Release
    ctest --test-dir build -C Release --output-on-failure

macOS (Xcode command line tools, CMake):

    cmake -B build -G Xcode "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"
    cmake --build build --config Release
    ctest --test-dir build -C Release --output-on-failure

Plugins land in build/CurveClipEQ_artefacts/Release/. Copy the whole `CurveClip EQ.vst3` folder to
`C:\Program Files\Common Files\VST3` (Windows) or `~/Library/Audio/Plug-Ins/VST3` (macOS; AU goes in `Components`).
CLAP: add `-DCURVECLIP_CLAP=ON` (not yet tested).

No local compiler: push to GitHub with these files at the repository root; Actions builds both platforms.

## Checked so far (Linux, GCC, 48 kHz)
| Check | Result |
|---|---|
| 0% mix null, 1x and 4x | -163 dB peak error |
| THD+N, no clipping | -120 dB |
| Aliasing, 5 kHz, 18 dB drive, full band | -15 dB (1x), -37 dB (4x/16x) |
| Same, below 20 kHz, 16x | -71 dB |
| Limiter sample peak, ceiling -1 | -1.00 dBFS |

## Limits of version 0.1
- No linear-phase EQ (minimum phase only). The FIR option applies to oversampling.
- Curve nodes use Catmull-Rom splines; no bezier handles, no separate L/R curves.
- Analyser has no adjustable tilt or decay. Band slopes apply to cuts only, set from the menu or panel.
- A/B/C/D slots are not saved with the DAW project.
- Delta includes the phase shift of the DC blockers and IIR oversampling, so it is not a pure difference.
- True-peak limiting is estimated at 4x; it has not been measured with a BS.1770 true-peak meter.
- LUFS is an approximate momentary reading.
- Not yet built on MSVC or Xcode, or tried in a DAW.
