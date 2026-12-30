O, B = '#ff9a4d', '#4d8dff'
CONTENT = {'title': 'KEEPER', 'file': 'Keeper', 'repo': 'Keeper', 'accent': O, 'accent2': B}
CONTENT['en'] = {
 'subtitle': 'Play freely, keep the good ones',
 'kind': 'Instrument for macOS (Apple Silicon)  ·  VST3, Audio Unit and CLAP', 'by': 'by Dani Koenig',
 'intro': 'KEEPER listens to another track while you play. Every sound becomes a slice: chords, drums, anything. You put the good ones on 16 pads, shape them and play them as a new instrument, or drag them into a Drum Rack.',
 'note': 'No bouncing, no cutting by hand. Bad takes simply stay on the tape.', 'blocks': [],
 'quick_title': 'Quick start',
 'quick': [('1. Load', 'Put <b>KEEPER</b> on an instrument track and choose your synth or drum track as its <b>sidechain input</b> (see below).'),
           ('2. Play', 'Every sound shows up on the <b>TAPE</b>. Leave a little space between the sounds.'),
           ('3. Keep', 'Double-click a slice, drag it onto a pad, or press <b>KEEP</b> right after a good one.'),
           ('4. Use', 'Play the pads from C1, or drag them into your DAW with <b>DRAG ALL PADS</b>.')],
 'first': 'First kit: play eight drum sounds with a gap after each, press KEEP ALL, then drag DRAG ALL PADS into an empty Drum Rack.',
 'sections': [
  (B, 'SIDECHAIN INPUT', [
    ('ABLETON LIVE', 'Open the sidechain section of the KEEPER device and choose the track you want to record.'),
    ('BITWIG', 'Click the sidechain icon on the KEEPER device and choose the track. The modulator called Audio Sidechain does not work for this: it only sends a control signal, no sound.'),
    ('OTHER DAWS', 'Look for the sidechain menu in the plug-in window or on the channel.'),
    ('NO SIDECHAIN', 'Drop an audio file on the window. It lands on the tape and is sliced the same way.')]),
  (B, 'TAPE', [
    ('LISTEN / OFF', 'The tape runs while sound comes in and pauses in silence. It holds the last two minutes of sound.'),
    ('SENSITIVITY', 'Too few slices: turn up. Too many: turn down. Soft pads need more, drums less.'),
    ('SLICES', 'Hold the mouse to listen. Double-click to keep, or drag onto a pad. Kept slices take the colour and number of their pad.'),
    ('OWN SLICE', 'Drag in the strip above the tape to mark any part yourself. Right-click removes the mark.'),
    ('ZOOM', 'Mouse wheel zooms, Shift + wheel scrolls back. Double-click the strip to return to now.'),
    ('KEEP', 'Puts the last sound on the next free pad. Also with the <b>sustain pedal</b> or MIDI note <b>B0</b> on the KEEPER track. If the sound is still ringing, KEEPER waits until it ends.'),
    ('KEEP ALL', 'Puts every new sound on the free pads, in the order you played them.'),
    ('CLEAR TAPE', 'Empties the tape. The pads stay, they have their own copy.')]),
  (O, 'PADS', [
    ('16 PADS', 'C1 to D#2, C1 at the bottom left like in Ableton and Bitwig. Click or play by MIDI. Drag a pad onto another to swap them.'),
    ('DRUM NAMES', 'Empty pads show the standard MIDI drum of their note. Put your kick on C1 and your snare on D1, and standard MIDI drum files play your sounds.'),
    ('AUTO SELECT', 'The pad you play by MIDI is selected and shown on the right. Switch it off while a pattern runs.'),
    ('DRAG ALL PADS', 'Drag into a Drum Rack: one WAV per pad, with start, end, pitch, level and envelope. Single pads can be dragged out too. The files are saved in Music/KEEPER.')]),
  (O, 'SOUND OF A PAD', [
    ('START, END', 'Drag the two handles in the picture. Pull the end back if the next sound can be heard.'),
    ('ALL PADS / THIS PAD', 'One envelope for all pads, or an own one for the selected pad. Pads with their own envelope show OWN ENV.'),
    ('ENVELOPE', 'ATTACK, DECAY, SUSTAIN, RELEASE. The white line shows it over the sound.'),
    ('PITCH, LEVEL', 'Per pad, +-24 semitones.'),
    ('HOLD / TRIGGER', 'HOLD plays while you hold the pad or note. TRIGGER plays the whole slice with one hit.'),
    ('MONO / POLY', 'MONO: every new pad cuts off the last one. POLY: pads ring together. Themes are in the menu, top right.'),
    ('VELOCITY, OUTPUT', 'How much the velocity changes the level, and the overall level.')])],
 'recipes': [
    ('Chord stabs', 'Play long chords with delay, KEEP the good ones, TRIGGER off, SUSTAIN 0 and DECAY around 200 ms. Play them as a new rhythm.'),
    ('Kit from hardware', 'Record a drum machine through an audio track, one hit after the other, KEEP ALL, DRAG ALL PADS.'),
    ('Hands stay on the keys', 'Send only the sustain pedal to the KEEPER track. Press it after every chord you like.'),
    ('Voice or vinyl', 'Drop a file on the window, mark single words or hits in the strip above the tape.')],
 'tips': ['The pads are stored with the project (the sounds in your user Library), the tape is not.',
          'Do not route the output of KEEPER back into its own input.',
          'Files you dragged into a DAW stay in Music/KEEPER. Delete them only if no project uses them, or use Collect All and Save in Ableton first.',
          ], 'install': ''}
CONTENT['de'] = {
 'subtitle': 'Frei spielen, die Guten behalten',
 'kind': 'Instrument für macOS (Apple Silicon)  ·  VST3, Audio Unit und CLAP', 'by': 'von Dani Koenig',
 'intro': 'KEEPER hört einer anderen Spur zu, während du spielst. Jeder Sound wird eine Slice: Akkorde, Drums, egal was. Die guten legst du auf 16 Pads, formst sie und spielst sie als neues Instrument, oder du ziehst sie ins Drum Rack.',
 'note': 'Kein Bouncen, kein Schneiden von Hand. Was nicht gut war, bleibt einfach auf dem Band.', 'blocks': [],
 'quick_title': 'Schnellstart',
 'quick': [('1. Laden', '<b>KEEPER</b> auf eine Instrumentenspur legen und deine Synth- oder Drum-Spur als <b>Sidechain-Eingang</b> wählen (siehe unten).'),
           ('2. Spielen', 'Jeder Sound erscheint auf dem <b>TAPE</b>. Lass zwischen den Sounds etwas Abstand.'),
           ('3. Behalten', 'Doppelklick auf eine Slice, auf ein Pad ziehen, oder gleich nach einem guten Sound <b>KEEP</b> drücken.'),
           ('4. Benutzen', 'Die Pads ab C1 spielen, oder mit <b>DRAG ALL PADS</b> in die DAW ziehen.')],
 'first': 'Erstes Kit: acht Drum-Sounds mit etwas Abstand spielen, KEEP ALL drücken, dann DRAG ALL PADS in ein leeres Drum Rack ziehen.',
 'sections': [
  (B, 'SIDECHAIN-EINGANG', [
    ('ABLETON LIVE', 'Am KEEPER-Gerät den Sidechain-Bereich öffnen und die Spur wählen, die du aufnehmen willst.'),
    ('BITWIG', 'Am KEEPER-Gerät auf das Sidechain-Symbol klicken und die Spur wählen. Der Modulator Audio Sidechain geht dafür nicht: Er schickt nur ein Steuersignal, keinen Ton.'),
    ('ANDERE DAWS', 'Das Sidechain-Menü ist meist im Plugin-Fenster oder im Kanal.'),
    ('OHNE SIDECHAIN', 'Eine Audiodatei ins Fenster ziehen. Sie landet auf dem Band und wird genauso geschnitten.')]),
  (B, 'TAPE (BAND)', [
    ('LISTEN / OFF', 'Das Band läuft, solange Ton kommt, und hält bei Stille an. Es behält die letzten zwei Minuten Ton.'),
    ('SENSITIVITY', 'Zu wenige Slices: aufdrehen. Zu viele: zudrehen. Weiche Flächen brauchen mehr, Drums weniger.'),
    ('SLICES', 'Maus halten zum Anhören. Doppelklick zum Behalten, oder auf ein Pad ziehen. Behaltene Slices bekommen Farbe und Nummer ihres Pads.'),
    ('EIGENE SLICE', 'Im Streifen über dem Band ziehen, um einen Teil selbst zu markieren. Rechtsklick entfernt die Markierung.'),
    ('ZOOM', 'Mausrad zoomt, Shift + Rad scrollt zurück. Doppelklick auf den Streifen springt zum Ende.'),
    ('KEEP', 'Legt den letzten Sound aufs nächste freie Pad. Geht auch mit dem <b>Fusspedal</b> (Sustain) oder der MIDI-Note <b>B0</b> auf der KEEPER-Spur. Klingt der Sound noch, wartet KEEPER, bis er zu Ende ist.'),
    ('KEEP ALL', 'Legt alle neuen Sounds auf die freien Pads, in der gespielten Reihenfolge.'),
    ('CLEAR TAPE', 'Leert das Band. Die Pads bleiben, sie haben ihre eigene Kopie.')]),
  (O, 'PADS', [
    ('16 PADS', 'C1 bis D#2, C1 unten links wie in Ableton und Bitwig. Klicken oder per MIDI spielen. Ein Pad auf ein anderes ziehen tauscht die beiden.'),
    ('DRUM-NAMEN', 'Leere Pads zeigen die Standard-MIDI-Drum ihrer Note. Mit der Kick auf C1 und der Snare auf D1 spielen Standard-MIDI-Files deine Sounds.'),
    ('AUTO SELECT', 'Das Pad, das du per MIDI spielst, wird gewählt und rechts angezeigt. Ausschalten, wenn ein Pattern läuft.'),
    ('DRAG ALL PADS', 'Ins Drum Rack ziehen: ein WAV pro Pad, mit Start, Ende, Pitch, Level und Hüllkurve. Einzelne Pads gehen auch. Die Dateien liegen in Musik/KEEPER.')]),
  (O, 'KLANG EINES PADS', [
    ('START, ENDE', 'Die zwei Griffe im Bild ziehen. Hörst du schon den nächsten Sound, zieh das Ende zurück.'),
    ('ALL PADS / THIS PAD', 'Eine Hüllkurve für alle Pads oder eine eigene für das gewählte Pad. Pads mit eigener Hüllkurve zeigen OWN ENV.'),
    ('HÜLLKURVE', 'ATTACK, DECAY, SUSTAIN, RELEASE. Die weisse Linie zeigt sie über dem Sound.'),
    ('PITCH, LEVEL', 'Pro Pad, ±24 Halbtöne.'),
    ('HOLD / TRIGGER', 'HOLD spielt, solange du Pad oder Note hältst. TRIGGER spielt mit einem Schlag die ganze Slice.'),
    ('MONO / POLY', 'MONO: Jedes neue Pad schneidet das vorige ab. POLY: Die Pads klingen zusammen. Themes: Menü oben rechts.'),
    ('VELOCITY, OUTPUT', 'Wie stark die Anschlagstärke wirkt, und die Gesamtlautstärke.')])],
 'recipes': [
    ('Chord-Stabs', 'Lange Akkorde mit Delay spielen, die guten mit KEEP behalten, HOLD an, SUSTAIN 0 und DECAY um 200 ms. Dann als neuen Rhythmus spielen.'),
    ('Kit aus Hardware', 'Eine Drum Machine über eine Audiospur aufnehmen, ein Schlag nach dem anderen, KEEP ALL, DRAG ALL PADS.'),
    ('Hände auf den Tasten', 'Nur das Sustain-Pedal auf die KEEPER-Spur schicken. Nach jedem guten Akkord drücken.'),
    ('Stimme oder Vinyl', 'Eine Datei ins Fenster ziehen und einzelne Wörter oder Schläge im Streifen über dem Band markieren.')],
 'tips': ['Die Pads gehören zum Projekt (die Sounds liegen in deiner Benutzer-Library), das Band nicht.',
          'Den Ausgang von KEEPER nicht zurück in seinen eigenen Eingang schicken.',
          'In die DAW gezogene Dateien bleiben in Musik/KEEPER. Lösche sie nur, wenn kein Projekt sie braucht, oder sichere in Ableton vorher mit «Alles sammeln und sichern».',
          ], 'install': ''}
CONTENT['en']['recipes'][0] = ('Chord stabs', 'Play long chords with delay, KEEP the good ones, set HOLD, SUSTAIN 0 and DECAY around 200 ms. Play them as a new rhythm.')
CONTENT['en']['install'] = ('Download <b>Keeper-Installer.pkg</b> from github.com/danikoenig/Keeper/releases, double-click it, restart the DAW and rescan. '
    'To remove: Keeper-Uninstaller.pkg. Needs an Apple Silicon Mac (M1 or newer) and macOS 11 or newer.')
CONTENT['de']['install'] = ('<b>Keeper-Installer.pkg</b> von github.com/danikoenig/Keeper/releases laden, doppelklicken, DAW neu starten und neu scannen. '
    'Entfernen: Keeper-Uninstaller.pkg. Braucht einen Mac mit Apple Silicon (M1 oder neuer) und macOS 11 oder neuer.')
