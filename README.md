# Bento Playground

An unofficial mod for the 1010music Bento. Playground hooks into the original firmware to expand its possibilities by adding many new features (listed below) while taking care to reshape design and navigation, so that everything feels cohesive, immediate and fun to use.

[![Bento Playground: Tracks, Euclidean sequencer, Launcher, Mixer, Track FX and Perform. Click to play the tour.](docs/assets/playground-showcase-still.png)](docs/assets/playground-showcase.gif)


## What it adds and changes

**Navigation and Design**
- **Page buttons:** pressing a page button again steps through that page’s views, e.g. MIXER goes Track → Level → Pan → Delay Send → Reverb Send.
- **Arrows:** they follow one table across all pages: Left/Right move between tracks, steps or notes; Up/Down move between rows, change pitch or page through a long clip.
- **Pads with a second job:** on most pages, hold the page button and the pads do their second job (steps, mutes, solo, clip start/stop or routing) while you hold it; hold it and press Right to keep it on, Left to go back.
- **Burger menus:** each view only shows what makes sense there, plus Duplicate to a new clip and Shift (hold SELECT and press Left/Right) to move whole patterns.
- A visual overhaul based on some obvious inspirations and my personal preferences.

**Instruments**
- Six drum synths.
- The Wavetable synth now starts on its own init wavetable (sine → saw → square → pulse), with on/off switches for both wavetables and the sub oscillator.
- Quick modulation setup directly on the synth page, inspired by Serum and Pigments.

**Sequencer**
- A step view for melodic tracks that shows note and chord names, and a Chord view with progression presets.
- Editable Euclidean patterns for drums and melodies.
- Per-note parameter locks, ratchets and trigger conditions.
- Record supported instrument knob movements into the clip’s existing automation lanes.
- **Stepper**: a Berlin-School step sequencer with eight lanes, each with its own length and direction, including two parameter-lock lanes.
- **Drummer**: writes drum clips from real grooves, with controls for feel, fills and variation.

**Track FX**
- Per track: a ladder filter with its own envelope, EQ, compression and saturation.

**Arranger Mode**
- On the Song page: tracks as lanes, clips as blocks.

**Perform**
- A Perform page with chord mode, an arpeggiator (now with Hold), live transpose and a live display of the notes and chords you play.
- Eight macros, each controlling up to three parameters with their own ranges.
- Choose which tracks go through the XY performance effects.

**[Watch the release trailer on YouTube](https://www.youtube.com/watch?v=TX-pNortp8c)**

**[Install with the patcher](https://hunting-ghosts.github.io/bento-playground/patcher/)** – it builds Playground in your browser from your own copy of the official 1.7.1 firmware.

[**Illustrated user guide**](docs/USER_GUIDE.md) — it starts with [the basics](docs/USER_GUIDE.md#the-basics) on half a page, then page explanations, controls and limitations. [Status](docs/STATUS.md) says what’s still in progress.

## Performance

Playground extends the original firmware and works within the same limits. Because it lets you do more at once, busy projects can reach them sooner. If a project starts to crackle, the usual rules for reducing CPU load apply ([guide](docs/USER_GUIDE.md#performance)). **Audio Buffer → Safe** in Settings gives the audio more headroom, at the price of slightly higher latency.

## How it came about

I’m not a programmer. What began as a few shortcuts became a two-month passion project, built together with ChatGPT and Claude: they reverse engineered the firmware and wrote the code, I decided what Playground should be and tested it on my Bento, often several new builds a day. That back and forth, working out how features, design and workflow play together, was actually quite addictive.

## Get involved

Bento Playground is my personal take on what the Bento could be. Bug reports, findings, kicking ideas around and sharing enthusiasm for the Bento and/or the mod are all very welcome, and so is feedback from experienced programmers on performance and code quality.

If you’d like to take it in a different direction, feel free to fork it. Just give your fork its own name and keep the credits. [bento-community-lab](https://github.com/hunting-ghosts/bento-community-lab) is the shared, open-ended space for research anyone can build on.

See the [developer guide](docs/DEVELOPER_GUIDE.md) for a starting point. The [porting notes and hook finder](https://github.com/hunting-ghosts/bento-community-lab/tree/main/research/porting) show how Playground moved from 1.6.1 to 1.6.8; the move to 1.7.1 uses the same method.

## Related projects

Other projects exploring custom firmware and modifications for 1010music hardware:

- [romanjeff/bento_enhanced](https://github.com/romanjeff/bento_enhanced): thanks to romanjeff, whose work was a helpful reference for the trigger conditions and the crash log (no code was taken).
- [viktorakos95/blackbox-mod](https://github.com/viktorakos95/blackbox-mod)
- [pocketrave/blackbox](https://github.com/pocketrave/blackbox)
- [Blindsmyth/custom-blackbox-fw](https://github.com/Blindsmyth/custom-blackbox-fw)

## License

Project additions are GPL-3.0-or-later; vendored code retains its respective licenses. See [LICENSE](LICENSE) and [third-party notices](THIRD_PARTY_NOTICES.md).
