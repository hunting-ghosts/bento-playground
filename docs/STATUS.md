# Status

Bento Playground is ready to try. The [patcher](https://hunting-ghosts.github.io/bento-playground/patcher/) builds it in your browser from your own copy of the official 1.7.1 firmware (from the bento firmware channel of the 1010music Discord); nothing is uploaded.

Playground now runs on the official **1.7.1** firmware (it used to run on 1.6.8). The source here is the state of 12 December 2026.

To make room for its own code on 1.7.1, Playground switches off 1010music’s plugin system: the Plugins page is gone, and the FX browser and DJ FX pads stay as on the official firmware but list no plugins. The XY Pads page is the official 1.7.1 one.

Every change runs through the test suites in an emulator before it goes anywhere near a device. That doesn’t prove much on real hardware, though. Only the Bento itself does.

## Still experimental

- **Drummer** works, but not every groove is guaranteed to be musically useful.
- **Macro overlay** doesn’t work equally well on every page.
- **Halve** can occasionally leave a clip playing from a different beat.

## Good to know

- Playground extends the original firmware, so busy projects reach the Bento’s limits sooner. See [Performance](USER_GUIDE.md#performance) for what helps.
- The **Safe** audio buffer lasts until the Bento is switched off; after a cold start, switch it on again in Settings.
- Projects saved with Playground also open on the original firmware, but the Playground data is ignored there. **Saving such a project on the original firmware loses that data.**
