# Opens Tape-244 in Chrome at iPhone 15 size, takes pictures of both pages, and plays and records a little.
import asyncio, sys, subprocess, time, os
from playwright.async_api import async_playwright
web, out = sys.argv[1], sys.argv[2]
srv = subprocess.Popen([sys.executable, '-m', 'http.server', '8765', '-d', web], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(1)
async def main():
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path='/usr/bin/google-chrome', args=['--use-fake-ui-for-media-stream', '--use-fake-device-for-media-stream', '--autoplay-policy=no-user-gesture-required'])
        ctx = await b.new_context(viewport={'width': 852, 'height': 393}, device_scale_factor=3, has_touch=True)
        await ctx.grant_permissions(['microphone'])
        pg = await ctx.new_page()
        logs = []
        pg.on('console', lambda m: logs.append(m.type + ': ' + m.text))
        pg.on('pageerror', lambda e: logs.append('ERROR: ' + str(e)))
        pg.on('dialog', lambda d: asyncio.ensure_future(d.accept('Sketch 07 - Tolia') if d.type == 'prompt' else d.accept()))
        await pg.goto('http://localhost:8765/index.html')
        await pg.wait_for_timeout(2500)
        await pg.screenshot(path=os.path.join(out, 'ui-p1.png'))
        P = lambda x, y: (x + 8, y + 8)
        async def tap(x, y): await pg.mouse.click(*P(x, y))
        # name the song (single tap on the cassette), arm track 3, record two seconds, play
        await tap(570, 130); await pg.wait_for_timeout(900)
        await tap(272 + 17, 240 + 25); await pg.wait_for_timeout(600)   # REC on track 3
        await tap(488 + 4 * 52 + 20, 230)                                   # transport REC
        await pg.wait_for_timeout(2200)
        await pg.screenshot(path=os.path.join(out, 'ui-recording.png'))
        await tap(488 + 2 * 52 + 20, 230); await pg.wait_for_timeout(700)   # STOP
        st = await pg.evaluate('JSON.stringify({len: __t244.tape.length, side: __t244.tape.side, undo: __t244.tape.undo})'); print('after take', st)
        # hold REW for a moment: the tape winds while held and stops when let go
        p0 = await pg.evaluate('__t244.tape.pos')
        await pg.mouse.move(*P(488 + 20, 230)); await pg.mouse.down(); await pg.wait_for_timeout(250)
        p1 = await pg.evaluate('__t244.tape.pos'); await pg.mouse.up(); await pg.wait_for_timeout(800)
        p2 = await pg.evaluate('__t244.tape.pos'); await pg.wait_for_timeout(500); p3 = await pg.evaluate('__t244.tape.pos')
        print('hold REW: %.1f -> %.1f s while held, %.1f -> %.1f s after letting go' % (p0, p1, p2, p3))
        # print the stems (with EQ and FX) and the raw ones
        await tap(684 + 32, 290 + 17); await pg.wait_for_timeout(500)
        got = []
        pg.on('download', lambda d: got.append(d.suggested_filename))
        await pg.click('#exportStems'); await pg.wait_for_timeout(6000)
        await pg.click('#rawStems'); await pg.click('#exportStems'); await pg.wait_for_timeout(2000)
        await pg.click('#rawStems'); await pg.click('#closeSongs')
        print('stems:', got)
        # drag track 1's gain knob up, the master fader down
        await pg.mouse.move(*P(108, 122)); await pg.mouse.down(); await pg.mouse.move(*P(108, 82), steps=6); await pg.mouse.up()
        await pg.wait_for_timeout(300)
        await tap(64 + 17, 298 + 17); await pg.wait_for_timeout(200)
        print('mute1', await pg.evaluate('__t244.song.params[0].mute'))
        print('gain1', await pg.evaluate('__t244.song.params[0].gain'))
        await tap(108, 122); await pg.wait_for_timeout(100); await tap(108, 122); await pg.wait_for_timeout(200)
        print('gain1 after double tap', await pg.evaluate('__t244.song.params[0].gain'))
        # page 2 for track 3
        await tap(280 + 36, 166 + 13); await pg.wait_for_timeout(700)
        await pg.screenshot(path=os.path.join(out, 'ui-p2.png'))
        await tap(262 + 37, 18 + 16); await pg.wait_for_timeout(500)
        # flip the cassette (double tap)
        await tap(570, 130); await pg.wait_for_timeout(120); await tap(570, 130); await pg.wait_for_timeout(1200)
        await pg.screenshot(path=os.path.join(out, 'ui-sideB.png'))
        print('\n'.join(logs[-30:]))
        await b.close()
asyncio.run(main())
srv.terminate()
