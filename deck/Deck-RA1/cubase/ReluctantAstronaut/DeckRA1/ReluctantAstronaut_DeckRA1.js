// Reluctant Astronaut · Deck RA-1 (Artifacts)
// Cubase MIDI Remote script (Cubase 12 and later).
// Install to: ~/Documents/Steinberg/Cubase/MIDI Remote/Driver Scripts/Local/ReluctantAstronaut/DeckRA1/
//
// The Mac bridge creates two virtual ports:
//   "RA Deck"          -> Cubase input  (iPad / iPhone key presses, CC on channel 1)
//   "RA Deck Feedback" <- Cubase output (lamp states, time display, heartbeat)
//
// Every button can be remapped later in Cubase's Mapping Assistant without touching this file.

var midiremote_api = require('midiremote_api_v1')
var SCRIPT_VERSION = '2026-12-29a'   // shown in the iPad's meter check, to see which script Cubase runs

var deviceDriver = midiremote_api.makeDeviceDriver('ReluctantAstronaut', 'DeckRA1', 'One Bright Pearl')

var midiInput = deviceDriver.mPorts.makeMidiInput()
var midiOutput = deviceDriver.mPorts.makeMidiOutput()

deviceDriver.makeDetectionUnit().detectPortPair(midiInput, midiOutput)
    .expectInputNameEquals('RA Deck')
    .expectOutputNameEquals('RA Deck Feedback')

var surface = deviceDriver.mSurface

// ---------------------------------------------------------------------------
// Surface: the on-screen controller in Cubase's MIDI Remote (units are grid cells, purely visual).
// The iPad shows the channel strip (fader, pan, solo, mute, arm, monitor), the display and the transport;
// the iPhone shows the transport and Mixer. Keys the iPad no longer shows stay mapped here, ready to be used.
// ---------------------------------------------------------------------------
function key(cc, x, y, w, h) {
    var b = surface.makeButton(x, y, w, h)
    b.mSurfaceValue.mMidiBinding
        .setInputPort(midiInput)
        .setOutputPort(midiOutput)
        .bindToControlChange(0, cc)
    return b
}


var k = {}
// TRANSPORT
k.rew    = key(20, 0, 2, 2, 2)
k.ffw    = key(21, 2, 2, 2, 2)
k.stop   = key(22, 4, 2, 2, 2)
k.play   = key(23, 6, 2, 2, 2)
k.rec    = key(24, 8, 2, 2, 2)
// MODES
k.cycle  = key(25, 11, 2, 2, 2)
k.click  = key(26, 13, 2, 2, 2)
// LOCATE
k.zero   = key(30, 0, 5, 2, 1)
k.prevM  = key(31, 2, 5, 2, 1)
k.nextM  = key(32, 4, 5, 2, 1)
k.addM   = key(33, 6, 5, 2, 1)
// EDIT
k.undo   = key(50, 11, 5, 1, 1)
k.redo   = key(51, 12, 5, 1, 1)
k.save   = key(52, 13, 5, 1, 1)
// WINDOWS
k.mixer  = key(40, 0, 7, 2, 1)
k.chan   = key(41, 2, 7, 2, 1)   // channel settings of the selected track
k.conn   = key(42, 4, 7, 2, 1)   // Studio > Audio Connections
k.marks  = key(43, 6, 7, 2, 1)   // the Markers window
k.zoneL  = key(44, 8, 7, 2, 1)
k.zoneB  = key(45, 10, 7, 2, 1)
k.zoneR  = key(46, 12, 7, 2, 1)
k.vsti   = key(47, 14, 7, 2, 1)
// ARRANGE
k.newVer = key(53, 0, 8, 2, 1)   // File > Save New Version
k.dup    = key(54, 2, 8, 2, 1)
k.zFull  = key(55, 4, 8, 2, 1)
k.zIn    = key(56, 6, 8, 2, 1)
k.zOut   = key(57, 8, 8, 2, 1)
k.arm    = key(58, 10, 8, 2, 1)   // record-enable the selected track
k.mon    = key(59, 12, 8, 2, 1)   // monitor the selected track
k.user   = key(60, 14, 8, 2, 1)   // left free: assign it in the Mapping Assistant
k.timeFmt = key(65, 16, 5, 2, 1)  // the iPad's counter, tapped: swap the Transport's primary and secondary time formats
// TRACK SELECT: step the track selection up and down the project
k.trkUp   = key(61, 16, 2, 2, 1)
k.trkDown = key(62, 16, 3, 2, 1)
// CHANNEL STRIP: solo / mute of the selected track, its fader, pan and send 1.
// The fader and pan travel as 14-bit pitch bend, the way Mackie-style faders do: fader on MIDI channel 1, pan on channel 2.
k.solo    = key(63, 18, 2, 2, 1)
k.mute    = key(64, 18, 3, 2, 1)
var fader = surface.makeFader(20, 0, 1, 6)
fader.mSurfaceValue.mMidiBinding.setInputPort(midiInput).setOutputPort(midiOutput).bindToPitchBend(0)
var panKnob = surface.makeKnob(18, 0, 2, 2)
panKnob.mSurfaceValue.mMidiBinding.setInputPort(midiInput).setOutputPort(midiOutput).bindToPitchBend(1)


// Heartbeat: the bridge pings CC 119 every two seconds, we answer with a sysex hello.
var ping = surface.makeCustomValueVariable('BridgePing')
ping.mMidiBinding.setInputPort(midiInput).bindToControlChange(0, 119)

// ---------------------------------------------------------------------------
// Helpers for the private sysex used by the bridge: F0 7D 'R' 'A' <type> <ascii> F7
// ---------------------------------------------------------------------------
// Plain ASCII on the wire: Norwegian and other accented letters are spelt out (Ø -> O, æ -> ae, é -> e)
var ASCII = { 'æ': 'ae', 'Æ': 'AE', 'ø': 'o', 'Ø': 'O', 'å': 'a', 'Å': 'A', 'ä': 'a', 'Ä': 'A', 'ö': 'o', 'Ö': 'O', 'ü': 'u', 'Ü': 'U',
    'é': 'e', 'è': 'e', 'ê': 'e', 'É': 'E', 'á': 'a', 'à': 'a', 'ó': 'o', 'ò': 'o', 'í': 'i', 'ú': 'u', 'ñ': 'n', 'ç': 'c', 'ß': 'ss', '∞': 'oo' }
function sendText(activeDevice, type, text) {
    text = String(text === undefined || text === null ? '' : text)
    var plain = ''
    for (var j = 0; j < text.length; j++) plain += ASCII[text.charAt(j)] !== undefined ? ASCII[text.charAt(j)] : text.charAt(j)
    text = plain
    var bytes = [0xF0, 0x7D, 0x52, 0x41, type]
    for (var i = 0; i < text.length && i < 32; i++) {
        var c = text.charCodeAt(i)
        bytes.push(c < 0x20 || c > 0x7E ? 0x20 : c)
    }
    bytes.push(0xF7)
    midiOutput.sendMidi(activeDevice, bytes)
}

ping.mOnProcessValueChange = function (activeDevice, value) {
    sendText(activeDevice, 0x02, 'hello ' + SCRIPT_VERSION)
}

deviceDriver.mOnActivate = function (activeDevice) {
    lastText = {}                          // send the display's texts afresh
    lastSent = ''; lastSent2 = ''
    sendText(activeDevice, 0x02, 'hello ' + SCRIPT_VERSION)
    showSends(activeDevice)
    sendText(activeDevice, 0x39, report.join(' '))   // what the channel screen's part of this script found (the iPad's check line)
}

// ---------------------------------------------------------------------------
// Mapping
// ---------------------------------------------------------------------------
var page = deviceDriver.mMapping.makePage('Deck')
var host = page.mHostAccess
var tr = host.mTransport.mValue

// Transport values: Cubase sends their state back, which lights the keys and lamps on the iPad and iPhone
page.makeValueBinding(k.rew.mSurfaceValue, tr.mRewind)
page.makeValueBinding(k.ffw.mSurfaceValue, tr.mForward)
page.makeValueBinding(k.stop.mSurfaceValue, tr.mStop).setTypeToggle()
page.makeValueBinding(k.play.mSurfaceValue, tr.mStart).setTypeToggle()
page.makeValueBinding(k.rec.mSurfaceValue, tr.mRecord).setTypeToggle()
page.makeValueBinding(k.cycle.mSurfaceValue, tr.mCycleActive).setTypeToggle()
page.makeValueBinding(k.click.mSurfaceValue, tr.mMetronomeActive).setTypeToggle()

// The selected track: arm, monitor and its channel settings window follow Cubase, so the keys light when they are on
var sel = host.mTrackSelection.mMixerChannel.mValue
page.makeValueBinding(k.arm.mSurfaceValue, sel.mRecordEnable).setTypeToggle()
page.makeValueBinding(k.mon.mSurfaceValue, sel.mMonitorEnable).setTypeToggle()
page.makeValueBinding(k.chan.mSurfaceValue, sel.mEditorOpen).setTypeToggle()
page.makeValueBinding(k.solo.mSurfaceValue, sel.mSolo).setTypeToggle()
page.makeValueBinding(k.mute.mSurfaceValue, sel.mMute).setTypeToggle()
page.makeValueBinding(fader.mSurfaceValue, sel.mVolume)
page.makeValueBinding(panKnob.mSurfaceValue, sel.mPan)

// ---------------------------------------------------------------------------
// The iPad's display: the selected track's name, volume, pan, sends, meters (and from them, mono or stereo).
// Cubase's callbacks pass (activeDevice, ..., text, ...): the texts are picked out by type, so small API differences don't matter.
// ---------------------------------------------------------------------------
function strings(args) { var s = []; for (var i = 1; i < args.length; i++) if (typeof args[i] === 'string') s.push(args[i]); return s }
var lastText = {}
function show(activeDevice, type, text) {
    if (lastText[type] === text) return
    lastText[type] = text
    sendText(activeDevice, type, text)
}
function valueText(type) {
    return function (activeDevice) {
        var s = strings(arguments)            // [value, units]
        show(activeDevice, type, (s[0] || '') + (s[1] ? ' ' + s[1] : ''))
    }
}
sel.mVolume.mOnDisplayValueChange = valueText(0x04)
sel.mPan.mOnDisplayValueChange = valueText(0x05)
// The selected channel's kind (audio, instrument, group, FX...), as Cubase names it: sysex 0A.
// The iPad uses it to grey out Arm and Monitor where a channel has neither.
var selChannel = host.mTrackSelection.mMixerChannel
var direct = null
try { direct = host.makeDirectAccess(selChannel) } catch (e) {}
host.mTrackSelection.mMixerChannel.mOnTitleChange = function (activeDevice, activeMapping) {
    var s = strings(arguments)                // the track's name is the last text given
    show(activeDevice, 0x03, s.length ? s[s.length - 1] : '')
    monoReset(activeDevice)
    try {
        if (direct && typeof activeMapping === 'object') {
            var id = direct.getBaseObjectID(activeMapping)
            show(activeDevice, 0x0A, String(direct.getObjectTypeName(activeMapping, id) || ''))
        }
    } catch (e) {}
}
// Which of the selected track's sends are on: sysex 07, one character per send slot ('1' on, '0' off)
var sendOn = [0, 0, 0, 0, 0, 0, 0, 0]
var sendDev = null
function showSends(activeDevice) { show(activeDevice, 0x07, sendOn.join('')) }
for (var si = 3; si < 8; si++) {   // sends 1-3 report from their ON keys on the channel screen (below)
    (function (i) {
        try {
            var v = surface.makeCustomValueVariable('Send' + (i + 1) + 'On')
            page.makeValueBinding(v, selChannel.mSends.getByIndex(i).mOn)
            v.mOnProcessValueChange = function (activeDevice, value) {
                var on = value > 0.5 ? 1 : 0
                if (sendOn[i] === on) return
                sendOn[i] = on
                showSends(activeDevice)
            }
        } catch (e) {}
    })(si)
}

// The meters of the selected track: left on CC 80, right on CC 81, scaled -60 .. 0 dB over 0 .. 127.
// Mono or stereo (sysex 09): Cubase doesn't say, but a mono channel's second meter is an exact copy of the first (or dark),
// while a stereo channel's two sides differ, if only slightly, even when they sound alike.
var lvl = [0, 0], same = 0, apart = 0, monoSent = ''
function monoReset(activeDevice) { same = 0; apart = 0; monoSent = ''; show(activeDevice, 0x09, '') }
function monoCheck(activeDevice) {
    if (lvl[0] < 0.001 && lvl[1] < 0.001) return              // silence says nothing
    if (lvl[1] < 0.00001 || Math.abs(lvl[0] - lvl[1]) < 0.000001) same++; else apart++
    if (same + apart < 40) return
    var verdict = same >= (same + apart) * 0.3 ? 'MONO' : 'STEREO'
    if (same + apart > 400) { same = Math.round(same / 2); apart = Math.round(apart / 2) }   // keep listening
    if (verdict !== monoSent) { monoSent = verdict; show(activeDevice, 0x09, verdict) }
}
// The level: Cubase's own dB figure for the meter where it gives one (its display value), which is exact;
// otherwise the raw value, read as amplitude. Sysex 0D carries both now and then, for the iPad's meter check (tap the meter).
var meterDb = [null, null], diagCount = 0
function sendMeter(activeDevice, cc, db, state) {
    var v = Math.max(0, Math.min(127, Math.round((db + 60) / 60 * 127)))
    if (v === state.last) return
    state.last = v
    midiOutput.sendMidi(activeDevice, [0xB0, cc, v])
}
function meterTo(cc, hostValue, name, side) {
    var m = surface.makeCustomValueVariable(name)
    page.makeValueBinding(m, hostValue)
    var state = { last: -1, disp: false, raw: 0, dispText: '' }
    try {
        hostValue.mOnDisplayValueChange = function (activeDevice) {
            var t = strings(arguments), txt = (t[0] || '').replace(',', '.')
            state.dispText = (t[0] || '') + (t[1] ? ' ' + t[1] : '')
            var db = /inf|oo/i.test(txt) ? -100 : parseFloat(txt)
            if (isNaN(db)) return
            state.disp = true
            sendMeter(activeDevice, cc, db, state)
        }
    } catch (e) {}
    m.mOnProcessValueChange = function (activeDevice, value) {
        state.raw = value
        if (side !== undefined) { lvl[side] = value; monoCheck(activeDevice) }
        if (cc === 80 && ++diagCount % 8 === 0)
            sendText(activeDevice, 0x0D, (side === undefined ? '1 METER' : 'L/R') + '  RAW ' + value.toFixed(3) + '  DB ' + (state.dispText || '-'))
        if (state.disp) return
        var db = value > 0.000001 ? 20 * Math.log(value) / Math.LN10 : -100
        sendMeter(activeDevice, cc, db, state)
    }
}
try {
    if (sel.getVUChannelMeterByChannelIndex) {
        meterTo(80, sel.getVUChannelMeterByChannelIndex(0), 'MeterL', 0)
        meterTo(81, sel.getVUChannelMeterByChannelIndex(1), 'MeterR', 1)
    } else if (sel.mVUMeter) {
        meterTo(80, sel.mVUMeter, 'Meter')
    }
} catch (e) {
    try { if (sel.mVUMeter) meterTo(80, sel.mVUMeter, 'Meter') } catch (e2) {}
}

// ---------------------------------------------------------------------------
// The iPad's CHANNEL screen: the selected track's EQ, its first three inserts and first three sends.
//   EQ band b (0..3): frequency on pitch bend ch 3+b, gain on pitch bend ch 7+b, Q on CC 90+b, type on CC 85+b (read),
//                     on/off CC 102+b; their texts as sysex 0x20+b, 0x24+b, 0x28+b, 0x2C+b
//   EQ bypass: CC 106 runs Cubase's own "Toggle EQ Bypass of Selected Tracks" (Process Project Logical Editor)
//   inserts 1-3: bypass CC 107-109, names sysex 0x30-0x32
//   sends 1-3: level on pitch bend ch 11-13 (texts 0x36-0x38), on/off CC 110-112, names 0x33-0x35
// Every part is tried on its own: whatever Cubase doesn't offer is reported (sysex 0x39) and the rest still works.
// ---------------------------------------------------------------------------
var report = []
function pbKnob(ch, x, y) {
    var kn = surface.makeKnob(x, y, 1, 1)
    kn.mSurfaceValue.mMidiBinding.setInputPort(midiInput).setOutputPort(midiOutput).bindToPitchBend(ch)
    return kn
}
function ccKnob(cc, x, y) {
    var kn = surface.makeKnob(x, y, 1, 1)
    kn.mSurfaceValue.mMidiBinding.setInputPort(midiInput).setOutputPort(midiOutput).bindToControlChange(0, cc)
    return kn
}
try {
    var eq = selChannel.mChannelEQ
    var bands = [eq.mBand1, eq.mBand2, eq.mBand3, eq.mBand4]
    for (var bi = 0; bi < 4; bi++) {
        (function (b, B) {
            var kf = pbKnob(2 + b, 22 + b, 0); page.makeValueBinding(kf.mSurfaceValue, B.mFreq); B.mFreq.mOnDisplayValueChange = valueText(0x20 + b)
            var kg = pbKnob(6 + b, 22 + b, 1); page.makeValueBinding(kg.mSurfaceValue, B.mGain); B.mGain.mOnDisplayValueChange = valueText(0x24 + b)
            var kq = ccKnob(90 + b, 22 + b, 2); page.makeValueBinding(kq.mSurfaceValue, B.mQ); B.mQ.mOnDisplayValueChange = valueText(0x28 + b)
            try { var kt = ccKnob(85 + b, 22 + b, 3); page.makeValueBinding(kt.mSurfaceValue, B.mFilterType); B.mFilterType.mOnDisplayValueChange = valueText(0x2C + b) } catch (e) {}
            var ko = key(102 + b, 22 + b, 4, 1, 1); page.makeValueBinding(ko.mSurfaceValue, B.mOn)   // (on is 127, off is 0: the Deck says which, so a band switched off in Cubase can be switched on from the Deck)
        })(bi, bands[bi])
    }
    report.push('EQ')
} catch (e) { report.push('EQ-') }
try {
    var eqByp = key(106, 26, 4, 1, 1)
    page.makeCommandBinding(eqByp.mSurfaceValue, 'Process Project Logical Editor', 'Toggle EQ Bypass of Selected Tracks')
    report.push('BYP')
} catch (e) { report.push('BYP-') }
var insOk = 0
for (var ii = 0; ii < 3; ii++) {
    (function (i) {
        try {
            var viewer = selChannel.mInsertAndStripEffects.makeInsertEffectViewer('DeckInsert' + (i + 1))
            var slot = viewer.accessSlotAtIndex ? (viewer.accessSlotAtIndex(i) || viewer) : viewer
            var kb = key(107 + i, 22 + i, 5, 1, 1)
            page.makeValueBinding(kb.mSurfaceValue, slot.mBypass).setTypeToggle()
            // the plugin's name: from its identity (name, vendor, version, format), or failing that the slot's title
            var named = false
            slot.mOnChangePluginIdentity = function (activeDevice) { var s = strings(arguments); named = true; show(activeDevice, 0x30 + i, s[0] || '') }
            slot.mOnTitleChange = function (activeDevice) { var s = strings(arguments); if (!named) show(activeDevice, 0x30 + i, s.length ? s[s.length - 1] : '') }
            insOk++
        } catch (e) {}
    })(ii)
}
report.push('INS' + insOk)
var sndOk = 0
for (var sj = 0; sj < 3; sj++) {
    (function (i) {
        try {
            var sl = selChannel.mSends.getByIndex(i)
            var kl = pbKnob(10 + i, 22 + i, 6); page.makeValueBinding(kl.mSurfaceValue, sl.mLevel); sl.mLevel.mOnDisplayValueChange = valueText(0x36 + i)
            var kon = key(110 + i, 22 + i, 7, 1, 1); page.makeValueBinding(kon.mSurfaceValue, sl.mOn).setTypeToggle()
            kon.mSurfaceValue.mOnProcessValueChange = function (activeDevice, value) {   // the main screen's SENDS cell follows these too
                var on = value > 0.5 ? 1 : 0
                if (sendOn[i] === on) return
                sendOn[i] = on; showSends(activeDevice)
            }
            sl.mOnTitleChange = function (activeDevice) { var s = strings(arguments); show(activeDevice, 0x33 + i, s.length ? s[s.length - 1] : '') }
            sndOk++
        } catch (e) {}
    })(sj)
}
report.push('SND' + sndOk)

// Key commands (category, command) exactly as named in Studio > Key Commands
function cmd(btn, category, command) {
    page.makeCommandBinding(btn.mSurfaceValue, category, command)
}
cmd(k.zero,   'Transport', 'Return to Zero')
cmd(k.prevM,  'Transport', 'Locate Previous Marker')
cmd(k.nextM,  'Transport', 'Locate Next Marker')
cmd(k.addM,   'Transport', 'Insert Marker')

cmd(k.undo,   'Edit', 'Undo')
cmd(k.redo,   'Edit', 'Redo')
cmd(k.save,   'File', 'Save')

cmd(k.mixer,  'Devices', 'MixConsole')
cmd(k.conn,   'Devices', 'Audio Connections')
cmd(k.marks,  'Project', 'Open Markers')
cmd(k.zoneL,  'Window Zones', 'Show/Hide Left Zone')
cmd(k.zoneB,  'Window Zones', 'Show/Hide Lower Zone')
cmd(k.zoneR,  'Window Zones', 'Show/Hide Right Zone')
cmd(k.vsti,   'Devices', 'VST Instruments')

cmd(k.newVer, 'File', 'Save New Version')
cmd(k.dup,    'Edit', 'Duplicate')
cmd(k.zFull,  'Zoom', 'Zoom Full')
cmd(k.zIn,    'Zoom', 'Zoom In')
cmd(k.zOut,   'Zoom', 'Zoom Out')
cmd(k.timeFmt, 'Transport', 'Exchange Time Formats')

// ---------------------------------------------------------------------------
// KEYS: the iPad's own Stream Deck. Every Cubase command a KEYS key can run, each on a note of its own:
// the place in this list is the note, on MIDI channel 15 (the first 128) and 16 (the next). The bridge reads this
// list from this very file, so the two never disagree. To offer another command, add a line here: category and
// command exactly as Studio > Key Commands names them, then what the Deck shows. Then Reload Scripts in Cubase.
// ---------------------------------------------------------------------------
// DECK-CATALOGUE-START
var CATALOGUE = [
    ['Add Track', 'Audio', 'Add Audio Track'],
    ['Add Track', 'Instrument', 'Add Instrument Track'],
    ['Add Track', 'MIDI', 'Add MIDI Track'],
    ['Add Track', 'Group Channel', 'Add Group Track'],
    ['Add Track', 'FX Channel', 'Add FX Track'],
    ['Add Track', 'Folder', 'Add Folder Track'],
    ['Add Track', 'Marker', 'Add Marker Track'],
    ['Project', 'Duplicate Tracks', 'Duplicate Tracks'],
    ['Project', 'Remove Selected Tracks', 'Remove Selected Tracks'],
    ['Edit', 'Select All', 'Select All'],
    ['Edit', 'Select None', 'Select None'],
    ['Edit', 'Split At Cursor', 'Split at Cursor'],
    ['Edit', 'Split Range', 'Split Range'],
    ['Edit', 'Mute/Unmute Objects', 'Mute / Unmute Events'],
    ['Edit', 'Delete', 'Delete'],
    ['Edit', 'Duplicate', 'Duplicate'],
    ['Edit', 'Repeat', 'Repeat'],
    ['Edit', 'Cut', 'Cut'],
    ['Edit', 'Copy', 'Copy'],
    ['Edit', 'Paste', 'Paste'],
    ['Edit', 'Undo', 'Undo'],
    ['Edit', 'Redo', 'Redo'],
    ['Edit', 'Deactivate All Solo States', 'Unsolo All'],
    ['Edit', 'Deactivate All Mute States', 'Unmute All'],
    ['Edit', 'Snap On/Off', 'Snap On / Off'],
    ['Edit', 'Auto-Scroll', 'Auto-Scroll'],
    ['Edit', 'Group', 'Group Events'],
    ['Edit', 'Ungroup', 'Ungroup Events'],
    ['Edit', 'Lock', 'Lock'],
    ['Edit', 'Unlock', 'Unlock'],
    ['Audio', 'Crossfade', 'Crossfade'],
    ['Audio', 'Adjust Fades to Range', 'Fades to Range'],
    ['Process', 'Reverse', 'Reverse'],
    ['Process', 'Normalize', 'Normalize'],
    ['Process', 'Fade In', 'Fade In'],
    ['Process', 'Fade Out', 'Fade Out'],
    ['Render in Place', 'Render (with Current Settings)', 'Render in Place'],
    ['Render in Place', 'Render Settings...', 'Render in Place Settings'],
    ['Quantize Category', 'Quantize', 'Quantize'],
    ['Transport', 'Locators to Selection', 'Locators to Selection'],
    ['Transport', 'Locate Selection', 'Locate Selection'],
    ['Transport', 'Return to Zero', 'Go to Start'],
    ['Transport', 'Goto End', 'Go to End'],
    ['Transport', 'Locate Previous Marker', 'Previous Marker'],
    ['Transport', 'Locate Next Marker', 'Next Marker'],
    ['Transport', 'Insert Marker', 'Add Marker'],
    ['Transport', 'Set Left Locator', 'Set Left Locator'],
    ['Transport', 'Set Right Locator', 'Set Right Locator'],
    ['Transport', 'Pre-roll on/off', 'Pre-roll On / Off'],
    ['Transport', 'Post-roll on/off', 'Post-roll On / Off'],
    ['Transport', 'Precount On/Off', 'Count-in On / Off'],
    ['Transport', 'Auto Punch In', 'Punch In'],
    ['Transport', 'Auto Punch Out', 'Punch Out'],
    ['Transport', 'Exchange Time Formats', 'Swap Time Formats'],
    ['Zoom', 'Zoom Full', 'Zoom Full'],
    ['Zoom', 'Zoom In', 'Zoom In'],
    ['Zoom', 'Zoom Out', 'Zoom Out'],
    ['Zoom', 'Zoom to Selection', 'Zoom to Selection'],
    ['Devices', 'MixConsole', 'MixConsole'],
    ['Devices', 'MixConsole 2', 'MixConsole 2'],
    ['Devices', 'VST Instruments', 'VST Instruments'],
    ['Devices', 'Audio Connections', 'Audio Connections'],
    ['Window Zones', 'Show/Hide Left Zone', 'Left Zone'],
    ['Window Zones', 'Show/Hide Lower Zone', 'Lower Zone'],
    ['Window Zones', 'Show/Hide Right Zone', 'Right Zone'],
    ['File', 'Save', 'Save'],
    ['File', 'Save New Version', 'Save New Version'],
    ['File', 'Export Audio Mixdown', 'Export Audio Mixdown'],
    ['File', 'Back up Project', 'Back Up Project'],
    ['Project', 'Open Markers', 'Markers Window'],
    ['Project', 'Pool', 'Pool'],
    ['Tool', 'Object Selection Tool', 'Object Tool'],
    ['Tool', 'Range Tool', 'Range Tool'],
    ['Tool', 'Split Tool', 'Split Tool'],
    ['Tool', 'Comp Tool', 'Comp Tool'],
    ['Deck', 'Master Channel Settings', 'Master Bus Channel']
]
// DECK-CATALOGUE-END
// the master bus: the first output channel, its channel settings window opened and closed
var masterCh = null
try {
    var outZone = host.mMixConsole.makeMixerBankZone('Deck Master')
    var ex = ['excludeAudioChannels', 'excludeInstrumentChannels', 'excludeSamplerChannels', 'excludeMIDIChannels', 'excludeFXChannels',
              'excludeGroupChannels', 'excludeVCAChannels', 'excludeInputChannels', 'excludeWindowZoneLeftChannels', 'excludeWindowZoneRightChannels']
    for (var xi = 0; xi < ex.length; xi++) if (typeof outZone[ex[xi]] === 'function') outZone = outZone[ex[xi]]() || outZone
    masterCh = outZone.makeMixerBankChannel()
} catch (e) {}
var catOk = 0
for (var ci = 0; ci < CATALOGUE.length; ci++) {
    (function (i) {
        var c = CATALOGUE[i]
        var b = surface.makeButton(24 + (i % 16), 12 + Math.floor(i / 16), 1, 1)
        b.mSurfaceValue.mMidiBinding.setInputPort(midiInput).bindToNote(14 + (i >> 7), i & 127)
        try {
            if (c[0] === 'Deck') {
                if (c[1] === 'Master Channel Settings' && masterCh) { page.makeValueBinding(b.mSurfaceValue, masterCh.mValue.mEditorOpen).setTypeToggle(); catOk++ }
            } else { page.makeCommandBinding(b.mSurfaceValue, c[0], c[1]); catOk++ }
        } catch (e) {}
    })(ci)
}
report.push('KEYS' + catOk)

// Time display: the song position as the Transport's primary time display shows it (sysex 01), and its format (sysex 08).
// Tapping the counter on the iPad sends CC 65: Exchange Time Formats, so the secondary format becomes the primary one.
// (Cubase's secondary display can't be read directly: it repeats the primary's value, a known MIDI Remote bug.)
var lastSent = '', lastSent2 = ''
host.mTransport.mTimeDisplay.mPrimary.mTransportLocator.mOnChange =
    function (activeDevice) {
        var s = strings(arguments)             // [time, its format], e.g. '12. 3. 2. 480', 'Bars+Beats'
        var formattedTime = s[0] || ''
        if (s[1]) show(activeDevice, 0x08, s[1])
        if (formattedTime === lastSent) return
        lastSent = formattedTime
        sendText(activeDevice, 0x01, formattedTime)
    }
