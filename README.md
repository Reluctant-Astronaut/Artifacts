# Reluctant Astronaut Acoustics

Room correction for One Bright Pearl Studio, in the spirit of Sonarworks and Trinnov.
Lives on the `acoustics` branch of the Artifacts repository and is built by GitHub Actions.

**Install / update:** press the **Acoustics Button**. It waits for GitHub's build, installs the plug-in
(VST3 + AU), the *Acoustics Measure* app and the *RA Acoustics Hi-Fi* sound device, and opens the app.
The first time, get the button from the `acoustics-latest` release (Acoustics-Button.zip), open it once with
right-click > Open (it isn't Apple-signed).

## What's in it
- **Acoustics Measure** (app): setup (SSL 18, ECM8000 on a mic input with 48V, placement in cm, bass
  predictions), guided measurement (9 positions for the KRK mixing spot, 12 for the Philips listening area),
  results, and the **Hi-Fi player** for Tidal with a menu-bar switch (Hi-Fi / Studio / Headphones / Bypass).
- **Reluctant Astronaut Acoustics** (plug-in): put it on Cubase's Control Room insert. Room profile or
  NDH 30 headphone mode (Harman over-ear 2018), targets Flat / House / Harman in-room / Translation /
  Hi-Fi Warm, bass + tilt, five draggable tweak points, linear phase (mixing) or low latency (tracking),
  bass phase correction, max boost, level-matched A/B.

## Measuring (short version)
1. ECM8000 into an SSL 18 mic input, 48V on, on a stand, pointing forward at the screen at ear height.
2. Monitor controller at your usual mixing level (mark it).
3. Setup page: choose the SSL 18, the speaker outputs and the mic input. Check the placement numbers.
4. Measure page: test noise, set the SSL input gain until the meter is green, then measure each position.
5. Results page: save. In the plug-in press Refresh and choose the profile.

## Code
- `core/` - DSP without JUCE (sweeps, deconvolution, averaging, targets, correction design, FIR), with
  `core/tests` simulating the studio room and checking that the correction helps.
- `shared/` - profile files, real-time correction engine, response plot.
- `plugin/`, `app/` - JUCE plug-in and app. `tools/` - the Acoustics Button and the Hi-Fi device build.

NDH 30 measurement (oratory1990) and the Harman target come from AutoEq (MIT, `data/AUTOEQ_LICENSE.txt`).
The Hi-Fi sound device is BlackHole by Existential Audio (GPL-3.0), built from its source with a new name.
