# Deck RA-1
Reluctant Astronaut · Artifacts. A transport remote for Cubase 14 Pro on the Mac: on the studio iPad, with the iPhone as a backup.

```
iPad / iPhone (Home Screen app) --Wi-Fi--> Mac bridge --virtual MIDI "RA Deck"--> Cubase MIDI Remote script
                         <--lamps--            <--"RA Deck Feedback"------
```

No App Store and no developer account: the app is a web app the Mac serves, added to the Home Screen so it runs full screen
with its own icon. The Mac side needs nothing installed (Node.js is included for Apple Silicon Macs).

## Setup, once (about 5 minutes)

1. **Unzip** this folder somewhere it can stay, e.g. `~/Music/Deck-RA1`.
2. **Start the bridge**: double-click `Start Deck.command`.
   macOS will refuse the first time ("cannot be opened..."): click **Done**, open **System Settings > Privacy & Security**,
   scroll down and click **Open Anyway** next to "Start Deck.command". Do the same for `Install Cubase Script.command`.
   (Or, in Terminal, once: `xattr -dr com.apple.quarantine ~/Music/Deck-RA1`, then double-click works straight away.)
   If macOS asks whether `node` may accept incoming network connections, click **Allow**: that is how the iPhone reaches it.
   The window shows the address for the iPhone, and a QR code.
3. **Install the Cubase script**: double-click `Install Cubase Script.command`.
4. **Start Cubase** (with the bridge already running). The MIDI Remote finds *ReluctantAstronaut DeckRA1* by itself:
   Lower Zone > MIDI Remote shows it. If it does not, click **+ Add MIDI Controller Surface**, choose ReluctantAstronaut / DeckRA1,
   input **RA Deck**, output **RA Deck Feedback**.
5. **On the iPad** (same Wi-Fi as the Mac): point the Camera at the QR code in the bridge window, or type the first address into Safari.
   It uses the Mac's own name (…\.local), so the icon keeps working if the router gives the Mac a new IP address.
   Then tap **Share > Add to Home Screen > Add**. Open **Deck RA-1** from the Home Screen: full screen, no Safari bars.
   The iPad gets its own panel, in the spirit of SSL's UF1: a channel strip with fader and pan, a live display, and the transport. Stand it sideways.
6. **For a Deck that stays in the studio:** Settings > Display & Brightness > **Auto-Lock: Never**, and keep it on its charger.
   Optional: Settings > Accessibility > **Guided Access**, so a triple-click of the Home button locks the iPad to the Deck.
7. **The iPhone** works the same way (step 5), as the backup: it has its own panel with the same six keys.
   Both can be connected at once; the lamps show the same on both.
   (Held upright, either panel is shown turned, ready for when you turn it, so it works with rotation lock on too.)

## Every day
**With autostart (recommended):** double-click `Install Autostart.command` once. The bridge then runs in the background,
with no window, starts by itself when you log in, and restarts itself if it ever stops. Every day: open Cubase, tap Deck RA-1.
Need the address or QR code again? Double-click `Start Deck.command`: it shows them (and restarts the bridge).
To turn it off: `Remove Autostart.command`.

**Without autostart:** double-click `Start Deck.command` and leave its window open; then open Cubase, tap Deck RA-1.

Either way, start the bridge before Cubase. If Wi-Fi drops or the iPad sleeps, the Deck reconnects by itself.

**SLEEP (iPad):** the small key left of LINK turns the Deck black, with a faint Reluctant Astronaut mark that moves
every 30 seconds so nothing stays in one place. Tap anywhere to wake it; that tap does nothing else. Pressing Play or
Record in Cubase wakes it too. It also goes to sleep by itself after 15 minutes untouched while Cubase is stopped.
While asleep, the Deck lets go of its keep-awake lock, so the iPad's own Auto-Lock (Settings > Display & Brightness)
can switch the screen fully off. If you can't reach the iPad's top button in its case, set Auto-Lock to Never: the
screen then stays black until you tap it.

**The channel screen (iPad):** CHANNEL opens it, CLOSE goes back. It always shows the track selected in Cubase.
- **EQ:** Cubase's four channel-EQ bands, from 20 Hz to 20 kHz across the whole width, ±12 dB up and down.
  Put a finger on a band's numbered point and drag: sideways is frequency, up and down is gain. **Hold the point still for
  half a second** and FINE lights: from then on it moves slowly, for finding an exact frequency, until you lift the finger.
  While one finger holds a point, a **second finger** spreads (wider band, lower Q) or pinches (narrower) its Q.
  Touching a band's point switches the band on (as in Cubase's own EQ), so a fresh channel, whose four bands are all off,
  can be shaped straight from the Deck. Tap a band's box along the bottom for its menu: switch it on or off, or choose its type. Tap **EQ ON** for a real bypass of the whole EQ
  (Cubase's own "Toggle EQ Bypass of Selected Tracks"). Cubase doesn't report this bypass back, so the Deck remembers it per
  track: if you bypass the EQ in Cubase with the mouse, the Deck's EQ ON won't know.
- **Inserts 1-3:** the plugin's name, BYPASS lit when bypassed (its name dims).
- **Sends 1-3:** the send's name, its level (drag sideways on the window), ON lit when the send is on.
- **Fader, pan, SOLO, MUTE:** the same as on the main screen.
- **The check line:** tap the track name. It shows what the script found and the names Cubase reports for the inserts and sends.
- The first time you move a band, the Deck learns Cubase's exact scales from Cubase's own readouts (like the fader's scale),
  so the points land exactly where Cubase puts them.

**Updating the Deck:** the Artifacts Button does it. Each press also brings the newest Deck: it replaces this folder
in place, installs its Cubase script, and keeps the bridge running in the background (starting by itself when you log in).
Then close and reopen Deck RA-1 on the iPad. If the button says the Cubase script changed and Cubase is open:
Lower Zone > MIDI Remote > Reload Scripts.

**LINK lamp:** off = the bridge can't be reached; amber = the bridge is there, Cubase isn't answering; green = all talking.

## KEYS: the Deck's own Stream Deck (iPad)
**KEYS** (beside SLEEP) opens three pages of 15 keys you set up yourself; **1 2 3** switch pages, **CLOSE** goes back.
A key runs at once when you touch it. It can do one thing or several in a row (a small ×2, ×3 in its corner):
- **a Cubase command**, from the list in the Cubase script (Studio > Key Commands' own names);
- **open an app** on the Mac (TIDAL, for instance);
- **the Hue lights**: a room's scene, or the room on or off, straight from the Hue Bridge (see below);
- **run a shortcut** from the Mac's Shortcuts app.

The pages it starts with: **Session** (Instr Track, Group Track, Duplicate, TIDAL, Unsolo All, Unmute All, Master,
Bounce: select all, locators to the selection, Export Audio Mixdown), **Edit** (Split, Mute Event, Reverse, Render)
and **Lights** (Bright, Record, Mix, Evening, Lights Off).

**EDIT** turns the page into its own setup. Tap a key (or an empty place, then MAKE A KEY HERE): a panel opens with its
label, colour (red or cream) and symbol, and its steps. Tap a step, or + ADD STEP, then choose what it does on the right:
CUBASE, OPEN APP or SHORTCUT, searched by typing. Tap the page's name to rename it. DONE, then EDIT again, to finish.
The setup is kept on the Mac (`~/Library/Application Support/Deck RA-1/keys.json`), so every Deck shows the same.

If a step can't run (a shortcut or app that isn't there), the Deck says so where the page's name is, for a few seconds.
Not every command in Cubase's list can be run by a controller: if a Cubase key does nothing, tell Claude which one.

### The Lights page: straight to the Hue Bridge (once, a minute)
The Deck talks to the Hue Bridge on the home network itself (no Home app, no Shortcuts). Link it once:
**KEYS > 3 > EDIT**, tap any key, **+ ADD STEP**, the **HUE** tab; press the round button on top of the Hue Bridge,
then **LINK** within 30 seconds. If the studio's room in the Hue app is called something with Studio or One Bright Pearl,
the Lights page fills itself with that room's scenes, then LIGHTS ON and LIGHTS OFF. Otherwise point each key at a
scene in EDIT (HUE tab: every room's scenes, and each room On and Off). A new scene made in the Hue app shows up there
within two minutes.

### When a Cubase key does nothing
Cubase knows its commands by names that differ here and there from what its Key Commands window shows. The bridge reads
Cubase's own list (Key Commands.xml) when it starts and puts right the copy of the script Cubase runs; the Deck then says
**CUBASE: RELOAD SCRIPTS ONCE**: Lower Zone > MIDI Remote > Reload Scripts (or restart Cubase).

## The iPad panel
- **Channel** (always the track selected in Cubase): **Pan** knob, **Volume** fader, **Solo**, **Mute**, **Arm**, **Monitor**,
  **Channel** (opens the Deck's own channel screen, below), **Track ◀ ▶** (select the previous / next track), and the brass **Connections** button
  (Studio > Audio Connections).
- **The fader and the pan knob:** put a finger on them and drag up or down. The fader follows your finger one to one; the pan knob
  goes from hard left to hard right in about 3 cm. **Double-tap** the pan knob for centre, the fader for 0 dB.
  While you touch one, its cell in the display lights up and shows the exact value from Cubase. When you move them in Cubase, they follow.
- **Display:** the selected track's name, the song position (as Cubase's Transport time display shows it, its format named
  beside it; every digit keeps its place). **Tap the counter** to swap Cubase's primary and secondary time formats
  (Transport > Exchange Time Formats, CC 65): set the secondary display on Cubase's Transport bar to the format you want next.
  the track's meters (left and right), and Volume, Pan, **Sends** (1-8, bright when that send is on), **Channel** (MONO or STEREO)
  and Arm · Mon. The meters run from -60 to 0 dB: amber, yellow from -12 dB, red from -3 dB.
  Cubase doesn't tell scripts whether a channel is mono or stereo, so the script works it out from the channel's two meters
  (a mono channel's second meter copies the first exactly; a stereo channel's sides always differ a little). It shows "—"
  until the track has played for a moment. A stereo track holding the same audio on both sides reads MONO.
- **Check line:** tap the meter and a line under it shows which Cubase script is running (its version) and what Cubase sends
  for the meter: the raw value and, where Cubase gives one, its own dB figure. Tap again to hide it.
- **Arm and Monitor** are greyed out on channels that have neither (groups, FX, VCA, outputs). It reads NO LINK / WAITING FOR CUBASE when it has nothing to show.
- **Transport:** Start, Prev, Next, Add (markers), Cycle, Click, Undo, Redo, VST Instr; Rew, Fwd, Record, Mixer;
  and along the bottom **Zoom In**, **Zoom Out** and the long **Play · Stop** bar (press to play, press again to stop: it sends Play, or Stop while playing).

## The keys (MIDI channel 1, CC; 127 on press, 0 on release)
Everything the script maps; the **iPhone** has the six large keys marked *, the **iPad** the keys described above.
Keys light amber while held; the ones marked "follows Cubase" stay lit for as long as it is on in Cubase.

| Section | Key | CC | Cubase |
|---|---|---|---|
| Transport | Rewind* / Forward* | 20 / 21 | winds while held (follows Cubase) |
| | Stop* | 22 | stop |
| | Play* | 23 | play (follows Cubase, green lamp) |
| | Record* | 24 | record (follows Cubase, red lamp) |
| Mode & Mix | Cycle | 25 | cycle on/off (follows Cubase, amber lamp) |
| | Mixer* | 40 | Devices > MixConsole |
| Track & Arrange | Channel | 41 | channel settings of the selected track (follows Cubase) |
| | Zoom In / Out | 56 / 57 | (Zoom Full, 55, is mapped but not on the panel) |
| | Arm | 58 | record-enable the selected track (follows Cubase) |
| | Monitor | 59 | monitor the selected track (follows Cubase) |
| Track Select | ◀ / ▶ | 61 / 62 | select the previous / next track (everything in the channel strip follows it) |
| Channel | Solo / Mute | 63 / 64 | the selected track (follows Cubase) |
| | Volume fader | pitch bend, ch. 1 | the selected track's volume, 14-bit, both ways |
| | Pan knob | pitch bend, ch. 2 | the selected track's pan, 14-bit, both ways |
| Locate | Start / Prev / Next / Add | 30-33 | Return to Zero, previous / next marker, insert marker |
| | Click | 26 | metronome on/off (follows Cubase) |
| Edit | Undo / Redo / Save | 50-52 | |
| | New Version | 53 | File > Save New Version |
| Windows (cream keys) | Duplicate | 54 | Edit > Duplicate |
| | Connections | 42 | Studio > Audio Connections (F4) |
| | VST Instr | 47 | VST Instruments |
| | Left / Lower / Right | 44-46 | show/hide the zones |

Also mapped in the Cubase script but no longer on the iPad: Stop (22, on the iPhone), Markers (43), Zones (44-46), Save (52), New Version (53), Duplicate (54), Zoom Full (55), and User (60), free to assign as below. Cubase sends the selected track's meters back on CC 80 (left) and 81 (right) and the display's texts as sysex. CC 119 is the bridge's heartbeat: don't map it.

## Changing what a key does
In Cubase: Lower Zone > **MIDI Remote** tab > **Mapping Assistant** (the pencil). Click a key on the on-screen Deck
(or press it on the iPad), pick any command in the list (a macro, Export Audio Mixdown, a track preset...), **Apply Mapping**.
Cubase remembers it. Any key that does nothing in your Cubase can be fixed the same way.

In code: `cubase/.../ReluctantAstronaut_DeckRA1.js`.

## Troubleshooting
- **iPad or iPhone can't open the page:** both on the same Wi-Fi; the bridge window open; `node` allowed in the macOS firewall
  (System Settings > Network > Firewall > Options).
- **LINK stays amber:** start the bridge before Cubase, or reload the MIDI Remote scripts in Cubase.
- **Keys reach Cubase but also the record-armed track:** Studio > Studio Setup > MIDI Port Setup, untick
  "In 'All MIDI Inputs'" for **RA Deck**.
- **The display shows the time but no track name, or no meter:** the name and the meter depend on what this Cubase version's MIDI
  Remote offers. Reload the MIDI Remote scripts and select another track once; if the meter stays dark, your Cubase does not give it out.
- **The fader's dB marks learn Cubase's curve.** Cubase doesn't publish how its fader positions map to dB, but it reports the dB
  of every position. The bridge keeps those (in `~/Library/Application Support/Deck RA-1/fader-scale.json`) and the marks move to
  where Cubase really puts each level. Once, after installing: push the fader slowly from the bottom to the top. Until then the marks
  are a first guess. To start the learning over, delete that file and restart the bridge.
- **Another port:** `DECK_PORT=9000` before starting the bridge. **Try it without Cubase:** `DECK_DEMO=1` (the bridge answers as Cubase would).

## What's in the folder
- `bridge/` the Mac bridge (`server.js`), the iPad and iPhone app (`public/`), Node.js for Apple Silicon (`runtime/node`, Node.js licence beside it)
  and its two packages (`ws`, `@julusian/midi`, plus `qrcode-terminal` for the QR code)
- `cubase/` the MIDI Remote script
- Every picture in the app is drawn by the Artifacts suite's own code (`tools/Deck/render/DeckRender.cpp` in the Artifacts repository).
