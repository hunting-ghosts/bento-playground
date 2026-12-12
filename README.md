# Bento Playground

![Bento Playground: Tracks, Euclidean sequencer, Launcher, Mixer, Track FX and Perform](docs/assets/playground-showcase.gif)

An unofficial community mod for the **1010music Bento**. The idea is to make more of Bento’s lovely hardware without losing the direct, hands-on feel that makes it enjoyable to use.

**Bento Playground** is currently moving to the official **1.7.1** application firmware (until now it ran on 1.6.8). This repository holds its current source and an in-depth guide to how the controls fit together. It’s still in development: it runs on my own Bento, but there’s no release and no download at the moment.

## What it adds

- Six drum synths.
- Quick modulation setup directly on the synth page, inspired by Serum and Pigments.
- **Stepper**: a Berlin-School step sequencer with eight lanes, each with its own length and direction, including two parameter-lock lanes.
- **Drummer**: writes drum clips from real grooves, with controls for feel, fills and variation.
- An **Arranger** on the Song page: tracks as lanes, clips as blocks.
- Editable Euclidean patterns for drums and melodies.
- Per-note parameter locks, ratchets and trigger conditions.
- A Chord view with progression presets, and a step view for melodic tracks that shows note and chord names.
- Record supported instrument knob movements into the clip’s existing automation lanes.
- A Perform page with chord mode, an arpeggiator (now with Hold), live transpose and a live display of the notes and chords you play.
- Eight macros, each controlling up to three parameters with their own ranges.
- Per-track Track FX: a ladder filter with its own envelope, EQ, compression and saturation.
- A Wavetable synth that starts on its own init wavetable (sine → saw → square → pulse), with on/off switches for both wavetables and the sub oscillator.
- Choose which tracks go through the XY performance effects.
- Every page button cycles through its views, and the arrows follow one table.
- A second job for the 16 pads on most pages: hold the page button for steps, mutes, solo, clip start/stop or routing, or latch it with the right arrow.
- Burger menus tidied up per view, with Duplicate to a new clip and Shift for whole patterns.
- A visual overhaul based on some obvious inspirations and my personal preferences.

[**Illustrated user guide**](docs/USER_GUIDE.md) — it starts with [the basics](docs/USER_GUIDE.md#the-basics) on half a page, then page explanations, controls and limitations. [Status](docs/STATUS.md) says what’s still in progress.

## Get involved

Bento Playground is my personal take on what the Bento could be. Bug reports, findings, kicking ideas around and sharing enthusiasm for the Bento and/or the mod are all very welcome, and so is feedback from experienced programmers on performance and code quality.

If you’d like to take it in a different direction, please fork it – that’s what the license is for. Just give your fork its own name and keep the credits. [bento-community-lab](https://github.com/hunting-ghosts/bento-community-lab) is the shared, open-ended space for research anyone can build on.

See [CONTRIBUTING.md](CONTRIBUTING.md) and the [developer guide](docs/DEVELOPER_GUIDE.md) for a starting point. The [porting notes and hook finder](https://github.com/hunting-ghosts/bento-community-lab/tree/main/research/porting) show how Playground moved from 1.6.1 to 1.6.8; the move to 1.7.1 uses the same method.

## Related projects

Other projects exploring custom firmware and modifications for 1010music hardware:

- [romanjeff/bento_enhanced](https://github.com/romanjeff/bento_enhanced): thanks to romanjeff, whose work was a helpful reference for the trigger conditions, the crash log and the Analog oscillator design (no code was taken).
- [viktorakos95/blackbox-mod](https://github.com/viktorakos95/blackbox-mod)
- [pocketrave/blackbox](https://github.com/pocketrave/blackbox)
- [Blindsmyth/custom-blackbox-fw](https://github.com/Blindsmyth/custom-blackbox-fw)

## License

Project additions are GPL-3.0-or-later; vendored code retains its respective licenses. See [LICENSE](LICENSE) and [third-party notices](THIRD_PARTY_NOTICES.md).
