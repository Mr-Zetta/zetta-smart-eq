# Zetta Smart EQ (v0.2)

Smart auto-EQ VST3 for Cubase. Pick the source type, press **LEARN**, play your part for ~8 seconds –
the plugin measures the spectrum, compares it with a target curve for that source and builds the EQ itself.
Every move is explained in plain words.

![screenshot](docs/screenshot.png)

## Features (stage 1)
- Source types – instruments: Kick, Sub Bass, Bass, Snare, Clap, Closed Hats, Open Hats, Percussion, Lead, Pad,
  Arp / Pluck, Strings, Keys / Piano, Guitar, Lead Vocal, Backing Vocals
- Groups / buses: Drums, Bass, Percussion, Vocals, Synths / Music, Mix Bus
- LEARN: 8 s of active audio, silence is ignored, quiet tails are ignored (only frames within 25 dB of the loudest)
- Auto high-pass per source + up to 6 bell bands
- AMOUNT (0–100 %) blends the bells, OUTPUT trims level
- Live spectrum: grey = input, cyan = output, gold dashed = target, magenta = EQ curve
- Drag points (freq/gain), mouse wheel (Q), double-click (on/off, or add a band on empty space)
- All parameters are automatable and saved with the Cubase project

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
