# Tape-244's cassette rack: open it, take VEGA out, put it back, take it out again and load it; the machine plays it
import asyncio, os, subprocess, sys
from playwright.async_api import async_playwright
web = os.path.join(os.path.dirname(__file__), '..', 'web')
srv = subprocess.Popen([sys.executable, '-m', 'http.server', '8767', '-d', web], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
ok = True
def check(c, what):
    global ok
    print(('ok   ' if c else 'FAIL ') + what); ok = ok and c
async def main():
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path='/usr/bin/google-chrome', args=['--use-fake-ui-for-media-stream', '--use-fake-device-for-media-stream', '--autoplay-policy=no-user-gesture-required'])
        pg = await b.new_page(viewport={'width': 852, 'height': 393}, device_scale_factor=2)
        errs = []; pg.on('pageerror', lambda e: errs.append(str(e)))
        pg.on('dialog', lambda d: asyncio.ensure_future(d.accept()))
        await pg.goto('http://localhost:8767/index.html'); await pg.wait_for_timeout(3500)
        P = lambda x, y: (x + 8, y + 8)
        check(await pg.evaluate('__t244.rackReady'), 'the rack has loaded')
        await pg.mouse.click(*P(272 + 43, 20 + 15)); await pg.wait_for_timeout(400)
        check(await pg.evaluate('__t244.page') == 4, 'CASSETTES opens the rack')
        await pg.screenshot(path='/tmp/rack-live.png')
        await pg.mouse.click(*P(106 + 8 * 39 + 19, 98 + 120)); await pg.wait_for_timeout(300)
        check(await pg.evaluate('__t244.lifted') == 8, 'tapping VEGA takes it out')
        await pg.screenshot(path='/tmp/rack-live-vega.png')
        await pg.mouse.click(*P(330 + 65, 312 + 21)); await pg.wait_for_timeout(400)
        check(await pg.evaluate('__t244.lifted') == -1, 'PUT IT BACK puts it back')
        await pg.mouse.click(*P(106 + 8 * 39 + 19, 98 + 120)); await pg.wait_for_timeout(300)
        await pg.mouse.click(*P(480 + 65, 312 + 21)); await pg.wait_for_timeout(500)
        check(await pg.evaluate('__t244.song.cassette') == 8 and await pg.evaluate('__t244.page') == 1, 'LOAD IT loads VEGA and goes back to the tape')
        await pg.screenshot(path='/tmp/p1-vega.png')
        await pg.mouse.click(*P(272 + 43, 20 + 15)); await pg.wait_for_timeout(300)
        await pg.mouse.click(*P(106 + 8 * 39 + 19, 98 + 120)); await pg.wait_for_timeout(300)
        check(await pg.evaluate('__t244.lifted') == -1, "VEGA's slot is empty while it is in the machine")
        await pg.mouse.click(*P(724 + 37, 18 + 16)); await pg.wait_for_timeout(300)
        # record a second with VEGA in, then print the mix through it
        await pg.mouse.click(*P(58 + 4 + 20, 240 + 25)); await pg.wait_for_timeout(600)   # arm track 1
        await pg.mouse.click(*P(488 + 4 * 52 + 20, 230)); await pg.wait_for_timeout(1500)   # REC
        await pg.mouse.click(*P(488 + 2 * 52 + 20, 230)); await pg.wait_for_timeout(800)   # STOP
        async with pg.expect_download(timeout=20000) as dl:
            await pg.evaluate("document.getElementById('exportMix').click()")
        d = await dl.value
        check(d.suggested_filename.endswith('mix.wav'), 'a mix prints through VEGA: ' + d.suggested_filename)
        # a loop cassette: LOOP 4, its noises off; the tape goes round; a mix prints exactly one loop long
        await pg.mouse.click(*P(272 + 43, 20 + 15)); await pg.wait_for_timeout(300)
        await pg.mouse.click(*P(106 + 11 * 39 + 19, 98 + 120)); await pg.wait_for_timeout(300)
        check(await pg.evaluate('__t244.lifted') == 11, 'LOOP 4 taken out')
        await pg.screenshot(path='/tmp/rack-live-loop.png')
        await pg.mouse.click(*P(40 + 75, 222 + 17)); await pg.wait_for_timeout(200)
        check(await pg.evaluate("JSON.parse(localStorage.getItem('tape244.noises'))['11']") is False, 'TAPE NOISES switched off for LOOP 4')
        check(await pg.evaluate('__t244.lifted') == 11, '(and LOOP 4 is still in your hand)')
        await pg.mouse.click(*P(480 + 65, 312 + 21)); await pg.wait_for_timeout(600)
        check(await pg.evaluate('__t244.song.cassette') == 11 and await pg.evaluate('__t244.tape.loop') == 4, 'LOOP 4 loaded: the machine loops four seconds')
        await pg.screenshot(path='/tmp/p1-loop.png')
        await pg.mouse.click(*P(488 + 3 * 52 + 20, 230)); await pg.wait_for_timeout(5500)   # PLAY
        check(await pg.evaluate('__t244.tape.pos') < 4 and await pg.evaluate('__t244.tape.passes') >= 1, 'round it goes: ' + str(await pg.evaluate('__t244.tape.pos')))
        await pg.mouse.click(*P(488 + 2 * 52 + 20, 230)); await pg.wait_for_timeout(500)
        async with pg.expect_download(timeout=20000) as dl:
            await pg.evaluate("document.getElementById('exportMix').click()")
        d = await dl.value
        import wave as wv
        with wv.open(str(await d.path())) as w: secs = w.getnframes() / w.getframerate()
        check(abs(secs - 4.0) < 0.02, f'the mix is one loop long: {secs:.3f} s')
        check(not errs, 'no errors ' + str(errs))
        await b.close()
asyncio.run(main()); srv.terminate()
print('ALL OK' if ok else 'FAILED'); sys.exit(0 if ok else 1)
