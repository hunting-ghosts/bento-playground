# User Guide

This guide covers **Bento Playground 1.0** on the official Bento **1.7.1** firmware (see [Status](STATUS.md) for what's
still experimental). It describes what Playground adds or changes; everything else works
as in the manufacturer's manual. Installation and going back: [Quickstart](QUICKSTART.md).

The pictures are renders of the Playground firmware made in its emulator, not photographs. They show a small demo
project (Kit, Bass, Keys, Pad, Lead, Perc at 120 BPM in a minor key); names and values are examples. The emulator has
no audio engine, so sample and wavetable waveforms stay empty and nothing moves with the playhead.

## The basics

If you know the Bento, this is most of what you need; the rest of the guide is detail.

- **Pages and views.** A page button opens the first view of its page; pressing it again goes to the next view. The
  footer shows the views of the page, and a tap on one jumps there.
- **The header** shows what the eight encoders do on this view. Where a value has dots under it, a tap switches the
  encoder to a second parameter.
- **Arrows.** Left/Right move between tracks, steps or notes. Up/Down move between rows, change pitch or page through
  a long clip.
- **The pads** have a main job on each page and a second one. Hold the page button and the pads do the second job while
  you hold it; hold it and press Right to keep it on, hold it and press Left to go back.
- **Bottom left** is the selected track and its clip.
- **The burger** (☰, bottom right) holds the actions for the view you are on.
- **Locks, lanes and macros** are mapped the same way: tap the slot, then touch or turn the parameter it should control.
- **Colours.** A track's colour means something belongs to that track. White lines mark what is selected.

The rest is easiest to find by trying it, and looking things up here when something surprises you.

## Contents

- [The basics](#the-basics)
- [Getting around](#getting-around)
- [Tracks and Track FX](#tracks-and-track-fx)
- [Launch](#launch)
- [Song: Arranger and Scenes](#song-arranger-and-scenes)
- [Mixer](#mixer)
- [FX: Mod FX, Send FX, XY Pads](#fx-mod-fx-send-fx-xy-pads)
- [PROJ: Perform, Macro, Settings, Projects](#proj-perform-macro-settings-projects)
- [Instruments](#instruments)
- [Sequencing a one-shot (drum) track](#sequencing-a-one-shot-drum-track)
- [Trigger conditions](#trigger-conditions)
- [Sequencing a melodic track](#sequencing-a-melodic-track)
- [Burger menus](#burger-menus)
- [Motion recording](#motion-recording)
- [Performance](#performance)
- [Files on the SD card](#files-on-the-sd-card)

## Getting around

Pads are numbered **1–8 across the top row** and **9–16 across the bottom row**, left to right.

- **Page buttons cycle views.** Press a page button again to step through its views; the footer shows them as tabs,
  and a tap on a tab jumps there. TRACKS: Tracks ⇄ Track FX. SONG: Arranger ⇄ Scenes. MIXER: Track → Level → Pan →
  Delay Send → Reverb Send. FX: Mod FX → Send FX → XY Pads. PROJ: Perform → Macro → Settings → Projects.
  INST on a kit: Kit ⇄ Pad. SEQ walks through the sequencer views of the track.
- **Bottom left** shows the selected track and its clip (for example "Kit · Beat") in the track colour.
- **Arrows** do what the table says. A dash means the arrows do nothing there.

| Page | Left / Right | Up / Down |
| --- | --- | --- |
| Tracks | track | – |
| Track FX | Ladder / EQ / Compressor / Saturator | – |
| Launch | track (column) | clip row |
| Arranger | cursor (and loop) by the loop length | track |
| Scenes | scene | the other eight scenes |
| Mixer | track | – |
| Mod FX | track | effect type |
| Send FX | track | Delay row / Reverb row |
| Perform | track | upper / lower row |
| Macro | neighbouring macro | Up = back to the macro row, Down = next target |
| Settings, Projects | – | row / list |
| INST Kit | pad | upper / lower pad row |
| INST synth | track | – |
| Drum synth pad | – | Mix row / control row |
| Multisample | – | header row |
| SEQ Steps (one-shot), Euclid (one-shot) | next / previous step that is set | page of a long clip |
| SEQ Steps (melodic) | next / previous step that is set | 32-step page |
| SEQ Seq (piano roll) | previous / next note | pitch of the selected notes |
| SEQ Euclid (melodic) | – | row |
| SEQ Chord | chord | octave of the chord |
| Stepper | stage | pitch of that stage |
| Drummer | groove | upper / lower header row |

- **Burger menu** (☰, bottom right) opens a grid of the page's actions (see [Burger menus](#burger-menus)).
- **Dots under a value** mean a tap on it switches to a second parameter on the same encoder (for example BPM ⇄ Swing).
  Values with a small switch are toggled by a tap.

**The pads' second job.** On most pages the 16 pads have a second layer. Hold the page button of the page you are on
and the pads do the other job while you hold it; hold it and press **Right** to keep it, hold it and press **Left** to
go back. A short press still steps to the next view. When the layer changes, the new job flashes for a moment at the
bottom left.

| Page | Pads (second layer) |
| --- | --- |
| SEQ, one-shot track | steps 1–16 of the selected sound, with a running light |
| SEQ, melodic track | the clip's steps; Up/Down page through 1–16, 17–32 … |
| Stepper | a pitch keyboard for the selected stage |
| MIXER | top row solo, bottom row mute |
| INST, kit | mute per sound (muted pads go dark) |
| TRACKS | top row opens that track's instrument, bottom row its sequencer |
| FX | top row Mod FX per track on/off, bottom row XY routing per track |
| LAUNCH | top row stops the track's clip, bottom row starts the clip in the cursor row |

## Tracks and Track FX

![Tracks](assets/screens/tracks.png)

**Tracks** shows the eight tracks with number, name, type icon and their colour; Playground uses each track's colour
for its screen elements and its pads. Left/Right or a tap on a column select a track; the pads play the selected
track. A tap on **BPM** switches that encoder to **Swing** (tap again for BPM).

The **small square** at the bottom of each column decides whether the track goes through the XY pad effects (filled =
through). A tap toggles it; it is saved with the project. The official firmware ignores it.

![Track FX](assets/screens/trackfx.png)

**Track FX** (press TRACKS again) gives every track its own **Ladder** filter, **EQ**, **Compressor** and
**Saturator**, each drawn in the track colour. Left/Right choose which one the encoders control; a tap on the left or
right half of the Ladder/EQ picture picks the Ladder or the EQ. The processing is per track, not per drum pad.

- **Ladder:** On/Off · Cutoff · Resonance · Drive · Env (±) · Decay · Key Trk · Mix. The envelope opens the filter on
  every note of the track, including notes from the arpeggiator. Resonance, Drive, Env and Key Trk move in 0.1 % steps.
  Cutoff, Env and Decay can be parameter-lock targets.
- The burger on Track FX is the Tracks menu of the selected track.

## Launch

![Launch](assets/screens/launch.png)

The clip launcher in the Playground look: a clip shows its state by fill and text. Left/Right move between tracks,
Up/Down between clip rows. New in the footer:

- **Select**: while it is white, a tap on a clip adds it to a group (one per track).
- **Play / Stop**: start or stop the clip under the cursor, or the whole group.

The burger acts on the clip under the cursor: the official actions plus **Duplicate Seq**, which copies the clip (notes,
length and automation lanes) into the track's next free clip row and moves the cursor there.

## Song: Arranger and Scenes

![Arranger](assets/screens/arranger.png)

The **Arranger** turns the Song page into a timeline: tracks are lanes, clips are blocks over bars. SONG opens it; the
footer tabs **Arranger | Scenes** switch to the official scene song and back.

**Encoders:** 1 Track · 2 Clip (turning below the first clip deletes the block; on an empty bar it adds one) · 3 Length ·
4 Gain (saved with the block; not audible yet) · 5 Zoom (right = closer) · 6 Loop Start · 7 Loop length (a tap on the
Loop value switches the loop on/off) · 8 Position (where PLAY starts; while playing it jumps).

**Footer buttons:**
- **Arranger: Off / On**: with On, PLAY plays the arrangement, whichever page you are on.
- **Rec**: records the clips you launch into blocks.

**Pads:** the top row selects tracks 1–8. The bottom row is Seq 1–8 of the cursor's track (only existing clips light);
a tap replaces the clip of the block at the cursor, so you can step through clips without adding blocks. On an empty
bar it adds a block. The first block in an empty arrangement sets the loop to its length.

**Hold a block** for its menu: Split at Cursor, Make Unique (makes the block's clip a real copy you can edit on its
own), Duplicate, Delete, Clear All.

Going to INST or SEQ from the Arranger opens the track and clip under the cursor. The arrangement is saved with the
project. The clips themselves stay normal clips.

**Scenes** is the official scene song (play counts, Song) in the Playground look. Left/Right pick a scene, Up/Down show
the other eight scenes.

## Mixer

![Mixer](assets/screens/mixer_track.png)

MIXER opens on the **Track** view: the selected track's Level, Pan, Delay Send and Reverb Send, plus Met Gain and Main
on encoders 7 and 8. The strips below show all tracks with fader, meters, pan and both sends. Press MIXER again for
Level, Pan, Delay Send and Reverb Send of all tracks. Solo / Mute is in the footer and is never pre-selected when the
Mixer opens. Settings → Mixer Opens can make the Mixer open on Level instead.

## FX: Mod FX, Send FX, XY Pads

![Mod FX](assets/screens/modfx.png)

**Mod FX** shows one curve of what the effect does to the sound right now: low to high frequencies from left to right,
level upwards. The flanger's notches glide, the phaser's four dips sweep, and Chorus shows its three voices swaying
against each other. Dist Depth makes the flanger curve squarer. Up/Down change the type (Chorus, Flanger+Dist,
Phaser).

The **eight squares** at the bottom route the tracks through the Mod FX: a tap toggles a track (filled = through).

![Send FX](assets/screens/sendfx.png)

**Send FX**: the delay row on top, the reverb row below, each with a picture (delay taps, reverb tail). Up/Down choose
the row.

**XY Pads** is the official 1.7.1 page. The FX browser and the DJ FX pads work as on the official firmware, but list
no plugins: Playground switches off the 1.7 plugin system to make room for its own code.

## PROJ: Perform, Macro, Settings, Projects

![Perform](assets/screens/perform.png)

**Perform** has two encoder rows; Up/Down (or a tap) picks the row, Left/Right the track:

- **Upper row:** Arp · Mode · Rate (tap: Gate) · Octaves · Chord · Type · Voicing · Inversion.
- **Lower row:** Pad Octave · Velocity · Fixed Vel · Root Note · Scale · BPM (tap: Swing) · Transpose · Mode.

Below are the project key, the chord you play and a keyboard that lights the keys you hold.
- **Chord** makes every pad play a chord in the project key.
- **Arp** is Off, On, Latch or **Hold**; a tap on the Arp value switches it off and on again with the same mode. On plays the held notes as an arpeggio; Latch keeps them going after you let
  go. **Hold** plays everything you press at once, without steps, and keeps it sounding after you let go; the next
  press after letting go of everything starts a new group. Choosing another Arp value or another track ends it, and
  STOP stops the arpeggiator in every mode. Arp settings are per track.
- **Transpose** shifts the playing clips by the key you press, Chromatic or Diatonic.

![Macro](assets/screens/macro.png)

**Macro**: eight macros, each moving up to three parameters at once, each with its own range.
- **Macro row (header):** the encoders turn M1–M8. Selected = white lines above and below the row.
- **Targets:** below each macro its targets: track and parameter in the track colour, Min/Max, and a bar for the range
  with a mark for the current value.
- **Edit a target:** tap it (it gets lines in its track colour). The header then shows only that target: its Min, its
  Max and the macro value, so you can hear the range while you set it. Up goes back to the macro row, Down to the next
  target, Left/Right to the neighbouring macro.
- **Mapping:** tap a macro, then turn the parameter you want on any page: it is mapped. A double tap on a macro clears
  its mappings. Reversed Min/Max move a target the other way.
- **From any page:** a two-finger swipe down from the top shows M1–M8 as the header on any page, and a two-finger swipe
  up from the middle hides them.

**Settings** adds to the official settings:
- **Enc Speed:** encoder speed.
- **Font:** Rajdhani, Inter, Barlow or Geist. Fonts load only while no clip is playing.
- **Mixer Opens:** Track or Level.
- **New Clip:** the length of new clips.
- **Colours:** the track colour set.
- **Pad Velocity:** As saved / 100.
- **CPU Log:** writes a line about the CPU load to `BENTO_DIAG.log` on the card every minute – useful when you report
  crackles. Off after every power-on.
- **Audio Buffer:** Normal or Safe (+2.7 ms). Safe gives the audio one more buffer, which helps against crackles
  in very busy projects. To switch it on, choose **Restart now** and wait about 1.5 s: the Bento restarts (unsaved
  changes are lost) and shows "Safe +2.7ms". Switching the Bento off and on goes back to Normal.

Root, Scale, Swing and BPM live on Perform (and Tracks). The firmware name is at the bottom left of Settings.

**Projects** is the project browser. The footer has Load and Save; Save As, New, Delete and Pack are in the burger.
SD-card mode asks before it restarts into file management.

## Instruments

![Kit](assets/screens/kit.png)

**Kit** (INST on a one-shot track) shows the 16 pads. Pads, Left/Right or a tap select a pad, Up/Down switch between
the pad rows, and encoders 1–8 set the levels of that row. The footer is **Kit | Pad | Recording | Mute**; INST again
opens the selected pad.

**Drum synths** (Kick, Snare, Hats, Clap, Tom, Metal) have their own page: the Mix row on top, the engine's controls
below, with pictures in the track colour. Up/Down choose the row the encoders control. A drum synth sits on a one-shot
pad: load one of the silent marker files from the `Drum Synths` folder into the pad, as you would a sample; the
engine buttons on its page switch between the six engines. Sample pads show the official sample page.

![Wavetable](assets/screens/wavetable.png)

**Synth pages** (Wavetable, Granular and the other melodic engines) keep the official tiles. New in the footer:

- **Mod:** quick modulation. Tap Mod, tap one or more sources (LFO 1/2, Envelope 1/2, Mod Seq), then turn the encoder
  of the parameter you want to move: in this mode it sets the amount (−100 % to +100 %), not the value. Modulated
  parameters show their name in bold. Tap Mod again when done.
- **Matrix:** every routing with its sources and amounts (the official Mod Matrix). The lines you made with Mod show up
  here.
- **Motion:** while it is on, encoder moves are recorded into the automation lanes A–D as the clip plays (see
  [Motion recording](#motion-recording)).

**Wavetable:** the first encoder of the Wavetable 1, Wavetable 2 and Sub rows is an on/off switch (tap or turn).
New Wavetable tracks start with wavetable 1 on and loaded with Playground's init wavetable, which morphs from sine
over saw and square to pulse; wavetable 2 and the sub are off at full level. The picture follows every Position
value while you turn it.

![Multisample](assets/screens/multisample.png)

**Multisample**: the official tiles in the Playground look; **Beat Sync** and **Restart** are switches that a tap
toggles.

## Sequencing a one-shot (drum) track

SEQ on a one-shot track: **Steps → Seq → Euclid → Drummer**. The first time, SEQ opens on Steps; after that each track
remembers its view.

![Steps](assets/screens/steps.png)

**Steps**: the steps of the selected pad; the fill shows velocity, and locks and probability are marked on the step.

- **Pads:** a pad selects its sound and plays it. On the pads' second layer (hold SEQ) they are steps 1–16.
- **Writing:** a tap adds or deletes a step; a swipe that starts on a set step clears, one that starts on an empty step
  sets. Hold a step to edit it on the encoders without deleting it: Event, Velocity, Prob, Offset, –, Ratchet, Lock 1,
  Lock 2.
- **Select** (footer): taps select steps instead of deleting them, and the encoders change all selected steps.
- **Locks:** tap a Lock value, then tap the parameter it should control (it shows MAP until you do). A double tap
  clears it. A lock sets a value for that note; it isn't an automation curve.
- **Prob** includes percentages and the [trigger conditions](#trigger-conditions).
- **Ratchets** repeat a note several times inside its own length (3 hits on a 1/16 step = three even hits within that
  1/16). They have their own count (2–8), shape (Flat, Fade, Swell) with depth, and probability. Perform has a
  per-track Ratchet amount that scales the probability-based ones.

![Seq](assets/screens/seq.png)

**Seq** is the piano roll of the whole kit, one row per pad, with the automation lanes in the same view. Its encoder
row keeps the same places in every state:

| | 1 | 2 | 3–4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|
| Lane Off | Event | | Follow · Step Len | Seq Len | Quant | | Lane |
| Lane A–D | Step | Amount | Targets | Seq Len | Quant | Slide | Lane |
| Step held | Event | Velocity | Prob · Offset | – | Ratchet | Lock 1 | Lock 2 |

**Lane** (encoder 8) shows Off or lane A–D over the piano roll. **Seq Len**: turn for bars, tap for single steps.

![Euclid](assets/screens/euclid.png)

**Euclid**: euclidean rhythms per pad – Length, Hits, Rotate, velocity shapes (Vel Mode, Vel Depth) and two locks. The
pads (or encoder 1, Pad) choose the pad. The pattern is written as normal notes and stays editable; each pad's cycle
can have its own length. Steps that are already there stay until you turn a Euclid encoder; one Undo brings them back.
A second tap on the Euclid tab shows the same clip as a piano roll.

![Drummer](assets/screens/drummer.png)

**Drummer** writes the clip from real drum grooves (Rock, Funk, Pop, Hip-hop, Soul).
- **Upper row:** Style · Groove · Swing (tap: Tempo) · Humanize (tap: Dynamics) · Half/Dbl · Ghosts · Length.
- **Lower row:** Complex · Loud · Fill · Fill Amount · Variation · Kick/Snare · Hats (tap: Hat Open) · Perc.

Up/Down pick the row. Turning a knob on a clip that is not a Drummer clip yet asks before it takes the clip over.
- **Burger:** Reroll, Hand (Hat / Ride), Cross stick, Crash after a fill, Follow, plus copy and paste.
- **Store / Back** (footer): tap Store to remember the current settings, try something else, tap Back to return to
  them. Holding Store for about a second overwrites the stored settings with the current ones.
- **Save as Groove** (burger of the Seq view) saves your edited clip as your own groove style, User.

## Trigger conditions

A trigger condition decides on each pass whether something happens. The same list is used for a note's own
probability, for its locks and for a ratchet's probability.

| Choice | Meaning |
|---|---|
| 1–99 % | Plays with that chance each pass |
| Always | Plays every pass |
| A:B (1:2 to 4:4) | Plays on pass A of every B passes, e.g. 2:4 on the second of every four |
| 1ST | Plays only on the first pass after the clip starts or restarts |
| !1ST | Plays on every pass except the first |
| PRE | Plays only if the most recent A:B, 1ST or !1ST decision in the same sequence played |
| !PRE | Plays only if that decision did not play |

## Sequencing a melodic track

SEQ on a melodic track: **Steps → Seq → Chord → Euclid → Stepper**.

![Melodic Steps](assets/screens/mel_steps.png)

**Steps**: the step look for melodic tracks. Each step shows its note or chord name, and the fill shows velocity.
- **Writing:** hold a pad (or play a chord), then tap an empty step to write it (without a pad: C3); a tap on a filled
  step deletes it, holding a step selects it.
- **Encoders:** Note, Velocity, Prob, Start, Length, Ratchet, Lock 1, Lock 2.
- **Select** works as on one-shot tracks.

**Seq** is the piano roll with the automation lanes, with the same fixed encoder places as on one-shot tracks; with a
note selected the encoders are Note, Velocity, Prob, Start, Length, Ratchet, Lock 1, Lock 2.

![Chord](assets/screens/chord.png)

**Chord**: chords as names, each with a line in the track colour as long as the chord.
- **Writing:** a pad inserts the first chord, and pads change the selected chord. Left/Right walk through the chords; a
  tap on empty space adds a new one.
- **Encoders:** Chord type · Voicing · Inversion · Rhythm · Position · Length · Velocity · Bars.
- **Progression mode:** a tap on Chord type (two dots) switches to progression presets: Progression · Voicing ·
  Inversion · Rhythm · Start · Prog Len · Velocity · Bars. A tap on a chord edits only that chord; a tap on Chord type
  goes back.
- **Bars:** a longer setting repeats the melody and stretches the chords.
- **Up/Down** move the selected chord an octave; the keyboard stays put, so you see the keys move.

![Melodic Euclid](assets/screens/mel_euclid.png)

**Euclid**: four euclidean rows, each with its own note, length up to 32, gate and velocity shape. Up/Down (or encoder
1, Row) pick the row. Notes already in the clip stay until you turn a Euclid encoder; one Undo brings them back.

![Stepper](assets/screens/stepper.png)

**Stepper**: a Berlin-School step sequencer with 16 stages. Each parameter is a lane with its own length and
direction, so lanes of different length drift against each other.

- **Stages:** Left/Right move the stage cursor, Up/Down change its pitch (in the scale or chromatic, see the burger).
  The encoders set the cursor stage's values: Pitch · Velocity · Prob · Octave · Gate (below 10 % = off; last value
  Slide) · Ratchet · P-Lock 1 · P-Lock 2. A pad selects a stage; on the second layer the pads are a pitch keyboard.
- **Lanes:** hold SEQ to see each lane's length on the encoders; a tap on a lane's header entry steps its direction
  (Fwd, Rev, Pend, Rand, Walk). The dice next to a lane randomize that lane.
- **Prob and Ratchet:** a tap on their values switches to their own probabilities.
- **Burger:** Dir, Rate (1/16 ⇄ 1/8), Up/Down: Scale or Chromatic, Auto Next, Clear, Undo.
- **Clips:** the first knob turn takes over a clip (it asks first if the clip has other notes, and creates one if the
  track has none). If you edit the clip elsewhere, Stepper asks how long the clip should be (16, 32, the full cycle) or
  lets you cancel.

## Burger menus

The sequencer views keep their menus short; actions that don't apply in a situation stay in their place but do nothing.

| View | Menu |
|---|---|
| Steps | Double, Halve, Copy, Paste, Duplicate, Clear, Select All / Deselect, Delete, Undo |
| Seq, page Notes | Double, Duplicate, Copy, Paste, Clear, Select All / Deselect, Delete, Undo, More › |
| Seq, page More | Halve, Clear Lane, Clear All Auto, Copy Lane, Paste Lane, Undo, ‹ Notes (one-shot: + Save as Groove) |
| Chord | like Seq, page More: Halve, View (Chords / Piano roll) |
| Euclid | Clear, Undo |

- **Clear** empties the whole clip, **Delete** only what is selected. **Select All** turns into **Deselect** when
  something is selected.
- **Duplicate** copies the clip (notes, length and lanes) into the track's next free clip and switches to it.
- The Seq menu opens on More when a lane is on.
- **Shift:** hold **Select** (footer) and press Left or Right to move the whole pattern one step, wrapping around. Notes
  keep their velocity, length, locks, conditions and ratchets; automation stays where it is. Undo takes it back.

## Motion recording

Motion records supported **instrument encoder movements** into the playing clip's automation lanes A–D. It is
separate from locks, audio recording and macros; RECORD is not needed.

1. Start a finite clip (1–256 steps) playing.
2. Switch **Motion** on (footer of the synth page or of Perform/Macro).
3. Turn a supported encoder on the instrument page.
4. Switch Motion off and listen: the movements play back through the normal automation lanes.

| Instrument section | Motion-enabled encoders |
|---|---|
| Wavetable 1/2 | Level, Position |
| Native oscillator | Level, Pulse Width |
| Synth filters 1/2 | Cutoff, Resonance |
| Synth envelopes 1/2 | Attack, Decay, Release |
| Synth LFOs 1/2 | Rate, Depth |
| Granular 1/2 | Level, Density, Grain Size, Window, Jitter, Play Pos |
| Sampler slots | Attack, Decay, Release, Resonance, LFO Rate, LFO Depth |

There are four lanes per clip, tied to the clip's length; only moved steps are written. If no lane is free, the
readout says so instead of overwriting one. Recording adds CPU load, so turn Motion off once you have what you want.

## Performance

It is easy to max out the CPU, as it already was with the stock firmware. Depending on the project, audio artefacts
can appear sooner than I’d like. For now, it helps to keep the music focused and work within the hardware’s limits:

- Keep polyphony and unison to what the part actually needs.
- Use drum synths, dense parameter locks, ratchets and multiple Euclidean rows selectively.
- Keep granular density and grain size moderate when the rest of the project is busy.
- Disable processing you don’t need.
- Resample a demanding part when you want to free resources for something else.
- If a busy project still crackles, set **Audio Buffer** to **Safe** in Settings (+2.7 ms latency, after a restart).

## Files on the SD card

Playground keeps its files in the folder **Playground** on the card. It must be there for the Playground features to
work:

- `ext.bin`, `ext_ovl.bin`, `m7core.bin`: the Playground code from your build
- `Init/Wavetable.wav`: the wavetable new tracks start with
- `Drummer/`: the groove library (from the Groove MIDI Dataset, CC BY 4.0, see its CREDITS.txt)
- `fonts/`: the extra fonts (SIL Open Font License)

`BENTO_DIAG.log` and `BENTO_CRASHES.log` in the card's root help to find problems. `BENTO_CRASHES.log` gets one line
each time the Bento starts (with the firmware name) and one for each crash; it holds only technical numbers. Please
attach both to a [bug report](https://github.com/hunting-ghosts/bento-playground/issues/new?template=bug_report.md).
