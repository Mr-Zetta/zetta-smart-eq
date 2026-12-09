# Zetta Smart EQ (v0.4)

Smart auto-EQ VST3 for Cubase. Pick the source type, press **LEARN**, play your part for ~8 seconds –
the plugin measures the spectrum, compares it with a target curve for that source and builds the EQ itself.
Every move is explained in plain words.

![screenshot](docs/screenshot.png)

## Features
- SOURCE menu with sub-menus (68 profiles):
  - Universal
  - Instruments: Drums (Kick, 808, Snare, Clap, Closed/Open HiHat, Ride, Crash/Cymbals, Toms, Rim, Shaker, Percussion),
    Bass (Bass, Sub, Synth Bass, Reese), Synth (Lead, Pad, Poly, Arp/Pluck, Vocal Chops, FX/Riser),
    Keys (Piano, Electric Piano, Organ), Guitar (Acoustic, Electric), Strings (Ensemble, Violin, Viola, Cello, Double Bass),
    Brass & Winds, Vocals (High, Low, Rap, Backing, Choir), Speech (Male, Female)
  - Groups / Buses: Drums, Tops, Percussion, Bass, Vocals, Synths
  - Mixes: Electronic (EDM, House, Techno, Bass Music), Hip Hop (Trap, Classic), Pop (Modern, KPop, 90s), RnB & Soul,
    Reggae (Reggaeton, Dub), Rock, Metal, Punk, Funk, Jazz, Acoustic, Classical
  - Reference Track: "Load Reference..." analyses a WAV/AIFF/FLAC/OGG/MP3 file (up to 5 min); its average spectrum becomes the target
- LEARN: 8 s of active audio; silence and quiet tails are ignored
- Auto high-pass per source + up to 6 bells, AMOUNT / OUTPUT
- Plain-English explanation of every move (TONE vs RESONANCE)
- Live spectrum: grey = input, cyan = output, gold dashed = target, magenta = EQ curve
- Drag points (freq/gain), mouse wheel (Q), double-click (on/off, or add a band on empty space)

## How the analysis works (v0.4)
1. **Smart filter** – a bank of 31 fixed 1/3-octave bells whose gains are fitted (least squares) so their sum draws a
   smooth, detailed correction curve. Correction = target − the source's ~1-octave-smoothed spectrum, shape only
   (zero-mean over the range where the source has energy), soft-limited with tanh (±4 dB instruments, ±3 groups, ±2 mixes).
2. **Targets** – 17 instrument targets are measured from real material (Source/DataCurves.h, see tests/benchmark);
   the rest are hand-made starting points.
3. **Resonances** – up to 2 narrow cuts for ringing peaks (drums, guitar, vocals).
4. High-pass is suggested, not switched on. AMOUNT (default 70 %) scales everything learned.
5. LEARN button during learning = GET RESULT early (after ≥ 2 s).

## Build
Push to GitHub – the included workflow builds the Windows VST3 automatically
(Actions tab → latest run → artifact "Zetta-Smart-EQ-VST3-Windows").

Local build (needs CMake + Visual Studio 2022 with "Desktop development with C++"):
```
cmake -B build
cmake --build build --config Release --target ZettaSmartEQ_VST3
```

## Install
Copy `Zetta Smart EQ.vst3` to `C:\Program Files\Common Files\VST3\`, then in Cubase:
Studio → VST Plug-in Manager → Rescan. It appears under EQ → "Zetta Smart EQ" (vendor "Mr Zetta").

## Tuning the sound
Target curves live in `Source/Profiles.cpp` (Hz / relative dB points). Changing them changes how every
Learn result sounds – this is where the "Zetta sound" is made.

## Roadmap
1. Stage 1 (this) – single-channel smart EQ
2. Reference-track matching
3. Group mode – instances talk to each other and un-mask channels (kick vs bass etc.)
4. Dynamic bands (cut only when the problem happens), linear-phase option
5. Commercial polish (installer, licensing)
