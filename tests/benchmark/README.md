# Benchmark against smart:EQ 4 (Mr. Zetta's test set, Dec 2026)

Audio and screenshots are NOT in the repo (local test data only).

1. `dig.py`  – digitises the smart:EQ 4 correction curve (white line) from each screenshot
2. `an.py`   – measures each WAV's average spectrum (same method as the plugin)
3. `gen2.py` – builds target curves = spectrum + smart:EQ correction -> `Source/DataCurves.h`
4. `sim.py`  – model selection; leave-one-out on the 4 kicks (generalisation to unseen sounds)
5. `bench.py`– runs the real plugin (tests/plugin_test) on every WAV and compares its EQ with smart:EQ 4,
   RMS dB where the sound has energy (shape only, level removed)

Results (mean RMS difference to smart:EQ 4): v0.3 = 4.14 dB, no EQ = 2.29 dB, v0.4 = 1.80 dB.
Note: v0.4 targets were built from these same sounds, so this is partly in-sample.
Leave-one-out on kicks (unseen kick): ~2.5 dB vs ~3.2 dB without EQ.
