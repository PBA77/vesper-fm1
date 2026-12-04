# Playing Vesper

Both layers receive the same notes, with four sounding notes shared across the keyboard. Use **ARP → LAYERS** to choose either layer for editing. Knob 3 mixes the two. The master volume sets the analog listening level. USB records the stereo mix before master volume.

| Page | Knob 1 | Knob 2 | Knob 3 | Knob 4 |
| --- | --- | --- | --- | --- |
| HOME | FM depth | Grain cloud | Resonator feedback | Drift |
| FX | Resonator tuning | Damping | Stereo space | Layer wet mix |
| ENV | Attack | Release | Tone | Excitation |
| SEQ | Tempo | Gate length | Step note | Step motion |
| GLO → FILTER | Low cut | Cutoff | Resonance | Drive |

**PRESETS** changes the edited layer. Selecting A recalls the shared effect when that preset specifies one. Selecting B preserves the current effect. The sequencer and edits live in RAM. On restart the instrument recalls the factory state.

## Effects and filters

Press **GLO** and turn **SELECT** to pick an output effect. Tape has mix, speed (0.5× to 2×), feedback and wear. Dark Hall has mix, decay time, damping and drift. Shatter has mix, rhythmic grid, feedback and chop. The selector also offers bypass.

Press **GLO** again to reach the master filter. **DRIVE** applies smooth saturation at four times the sample rate before the resonant low-pass. Set DRIVE to 0 for a clean input. **LOW CUT** acts after the effect, so it also removes bass from repeats and reverb tails. At startup, low cut is off (0) and the low-pass is bypassed (127). For an acid sweep, start with RESO around 100, DRIVE around 90 and move CUTOFF between 35 and 90. LOW CUT around 65 helps keep the bottom clear.

## Sequencer

Press **PLAY** to start or stop the eight-step pattern. Turn **SELECT** to choose a step. With **REC** on, a key writes the note and advances one step. **EDIT** writes a rest. Each step’s motion changes FM, brightness and excitation. You can play over the pattern.

## MIDI on channel 1

| Message | Function |
| --- | --- |
| Note On / Off | Play both layers |
| Program Change 0–31 | Select preset A |
| CC 16–27 | A macros in panel order, from FM to excitation |
| CC 28 | 0 bypass, 1 tape, 2 dark hall, 3 shatter |
| CC 29–32 | Four controls of the selected output effect |
| CC 33 / 34 | Preset B (0–31) / A–B mix (0–127) |
| CC 35–38 | Low cut, cutoff, resonance, drive |
| CC 40–51 | B macros in the same order as A |
| MIDI Start / Stop | Run or stop the sequencer at its internal tempo |
