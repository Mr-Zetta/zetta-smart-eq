# Zetta Smart EQ (v0.3)

Smart auto-EQ VST3 for Cubase. Pick the source type, press **LEARN**, play your part for ~8 seconds –
the plugin measures the spectrum, compares it with a target curve for that source and builds the EQ itself.
Every move is explained in plain words.

![screenshot](docs/screenshot.png)

## Features
- SOURCE menu with sub-menus (63 profiles):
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

## How the analysis works (v0.2)
1. **Tone** – the learned spectrum (1-octave smoothed) is compared with the target curve for the source.
   The target is aligned where the source has its energy (weighted median), so a kick is judged on its low end
   and hats on their top. Only broad, gentle bells (Q 0.5–1, 70 % of the difference, max 3 per result).
   No boosts where the source has no energy, and no boosts in the 120–500 Hz mud zone (snare/clap excepted).
2. **Resonances** (drums, percussion, guitar, vocals only) – narrow peaks that stick out of the source's own
   smoothed spectrum get narrow cuts (max 3). Tonal synths/bass are skipped, so their harmonics are never notched.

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
