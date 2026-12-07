# Artifacts

A Reluctant Astronaut plugin suite, made with AI and GitHub.

| Plugin | What it is |
|---|---|
| Console 1073 | Desk channel: drive, transformer (Nickel/Steel/Iron), channel tolerance, compression, VU meters |
| Kintsugi | Valve, tape (wow, flutter, hum, wear) and a living Instability knob |
| Duality | The EMT-140 plate, and (as an ARA extension) effects on single words of a vocal: Space, Echo, Double, EQ; Perspective: Object (plate), Kensho (both) or Subject (words) |
| Equanimity | A Pultec EQP-1A program equalizer: coupled low boost and atten, high boost with bandwidth, midrange peaks and dip (MEQ-5 style), high atten, auto gain, tube makeup stage, Path (L/R, M/S, solo) |
| Samadhi | A two-stage vocal compressor: a FET stage (1176-style Input, Output, Attack, Release, Ratio incl. all-buttons) into a valve and transformer Saturation stage into an opto stage (LA-2A-style Peak Reduction, Gain, Comp/Limit, Emphasis); sidechain low cut, Mix, auto gain, and Effort, one dial that sets the whole chain |
| Mettā (Metta) | A de-harsher for voices and acoustic instruments: it compares each narrow band with the sound's own smooth shape and gently turns down what sticks out (harsh rings, honk, whistle), only while it does; the focus marked on its spectrum display with the mouse, Sharpness, Speed, a de-esser (Amount, Frequency, Range), Source (Voice / Guitar / Strings / Reed), Learn, Delta, Mix, and Love, one dial with a sweet spot |

*Anemoia (echoes and a granular cloud, with the Nostalgia knob) is shelved: its code stays in `Plugins/Anemoia` and on the git branch `shelf/anemoia`.*

## Build
`cmake -B build && cmake --build build --config Release` (JUCE 8.0.9 is fetched automatically; pass `-DJUCE_DIR=/path/to/JUCE` to use a local copy).
Push to GitHub: the workflow in `.github/workflows/build.yml` builds universal (Apple Silicon + Intel) VST3 and AU, signs them ad hoc, runs pluginval, and makes a single Mac installer (`Artifacts-Mac-Installer.zip`) plus a Windows VST3 zip.

## Test
`tools/run-tests.sh` builds the offline test rigs, runs pluginval (strictness 10) and the sonic tests: latency, null, response and phase, harmonics, aliasing, tone balance, mono compatibility, reverb quality, echo timing, stability and click checks. Results are tab-separated rows (`plugin test metric value verdict`) in `reports/data`.
See `reports/Artifacts-test-report.md`.

## The Artifacts Button (one-press install on a Mac)
`tools/ArtifactsButton` holds a small Mac app with a big red button as its icon. Click it and it:
fetches the latest build from this repository's `latest-build` release (published by the GitHub workflow on every push to main),
checks every plug-in, asks Cubase to quit if it is open, installs or updates the VST3s and Audio Units (in your own plug-in
folders, or where the Mac installer put them earlier, so there is never a second copy), clears an Artifacts entry from
Cubase's VST3 blocklist if there is one, and offers to open Cubase.

- First press: it asks for the repository name (owner/name). Change it later by deleting `~/Library/Application Support/Artifacts Button/repo`.
- Private repository: install the GitHub command-line tool (`brew install gh`) and run `gh auth login` once.
- First launch only: macOS blocks apps from unknown developers. Click Done, then System Settings > Privacy & Security > Open Anyway.
- Log: `~/Library/Logs/Artifacts Button.log`.
- Build the app yourself: `bash tools/ArtifactsButton/build-app.sh <folder>`; the workflow also attaches `Artifacts-Button.zip` to the release.
