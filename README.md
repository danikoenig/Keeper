# KEEPER

Free sound catcher and sampler plug-in for macOS (Apple Silicon), VST3, Audio Unit and CLAP. Signed and notarized. By Dani Koenig.

Play freely, keep only the good ones: KEEPER listens to the sidechain input and turns every sound into a slice.

### v1.2.0
- **KEYBOARD RANGE** in the menu (three lines, top right): puts pad 1 on C0, C1, C2, C3 or C4, so small keyboards reach the pads without octave buttons. KEEP moves along
- **Learn**: press the lowest key of your keyboard and it lands there
- **Start new instances on** remembers your choice for KEEPER, CHOP, CHOPPER and Repetitor. C1 stays the standard, older projects play as before

### v1.1.0
- **GRID**: cuts by bars and beats instead of hits, for vocals, chord progressions and whole songs. Follows the bars of your DAW while you play, finds the tempo of files by itself, or cuts into 4 to 32 equal parts
- **SNAP** moves grid lines to the hit next to them and evens out latency, **SHIFT** moves the whole grid. Cuts sit on zero crossings
- **RANDOM** throws slices from the tape on the pads. Pads you kept stay, KEPT holds a throw you like, UNDO brings the last one back
- **Whole songs**: files up to 10 minutes fit on the tape (2 minutes before)
- **CHOKE**: pads in the same group cut each other off, like closed and open hi-hat
- **KEYS** plays the selected pad over the whole keyboard, C3 is the original pitch
- **NORMALIZE** brings dragged sounds up to full level
- **Better sound**: new pitch engine without aliasing, sounds are stored in 32 bit exactly as they were played, no silent tail in short exports

### v1.0.0
- **TAPE** listens to the sidechain input, two minutes long, pauses in silence. Every sound becomes a slice: chords, drums, anything. SENSITIVITY sets how easily a new slice starts
- **KEEP** puts the last sound on the next free pad: button, sustain pedal or MIDI note B0
- Double-click a slice to keep it, drag it onto a pad, or mark your own in the strip on top
- **16 pads** from C1 to D#2, C1 bottom left like in Ableton and Bitwig. Empty pads show the standard MIDI drum of their note
- HOLD / TRIGGER, MONO / POLY, start, end, pitch and level per pad
- **Envelope** for all pads, or an own one per pad
- **AUTO SELECT**: the pad you play by MIDI is selected, its sound and envelope show on the right
- **KEEP ALL** puts everything on the tape on the pads in order. **DRAG ALL PADS** gives you the kit as WAVs for a Drum Rack
- Drag single pads and slices out as WAV, drop audio files on the tape

**Set up the sidechain:** load KEEPER on an instrument track, then choose your synth track in the sidechain section of the KEEPER device in your DAW.
