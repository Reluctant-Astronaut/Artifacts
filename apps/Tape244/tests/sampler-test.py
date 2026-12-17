# Tape-244's sampler, in Chrome with a fake microphone: SAMPLE a plucked A3, find its root, play keys (two at once),
# trim, choose track 2 and play onto it with REC; back to the tape.
import asyncio, math, os, struct, subprocess, sys, tempfile, wave
from playwright.async_api import async_playwright
web = os.path.join(os.path.dirname(__file__), '..', 'web')
tmp = tempfile.mktemp(suffix='.wav')
with wave.open(tmp, 'wb') as w:
    sr = 48000; w.setnchannels(1); w.setsampwidth(2); w.setframerate(sr); out = bytearray()
    for i in range(30 * sr):
        t = (i % (2 * sr)) / sr; env = math.exp(-t * 1.5) * min(1, t * 300)
        x = sum(a * math.sin(2 * math.pi * 220 * h * i / sr) for h, a in ((1, 0.5), (2, 0.3), (3, 0.15)))
        out += struct.pack('<h', int(x * env * 0.5 * 32767))
    w.writeframes(out)
srv = subprocess.Popen([sys.executable, '-m', 'http.server', '8779', '-d', web], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
ok = True
def check(c, what):
    global ok
    print(('ok   ' if c else 'FAIL ') + what); ok = ok and c
async def main():
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path='/usr/bin/google-chrome', args=['--use-fake-ui-for-media-stream', '--use-fake-device-for-media-stream',
            '--use-file-for-fake-audio-capture=' + tmp, '--autoplay-policy=no-user-gesture-required'])
        pg = await b.new_page(viewport={'width': 852, 'height': 393}, device_scale_factor=2)
        errs = []; pg.on('pageerror', lambda e: errs.append(str(e) + ' ' + str(e.stack)[:300]))
        await pg.goto('http://localhost:8779/index.html'); await pg.wait_for_timeout(3500)
        P = lambda x, y: (x + 8, y + 8)
        await pg.mouse.click(*P(324 + 39, 35)); await pg.wait_for_timeout(500)
        check(await pg.evaluate('__t244.page') == 5, 'SAMPLER opens the sampler')
        await pg.mouse.click(*P(62 + 44, 196 + 17)); await pg.wait_for_timeout(1600)    # SAMPLE
        await pg.mouse.click(*P(62 + 44, 196 + 17)); await pg.wait_for_timeout(800)     # and stop
        n = await pg.evaluate('__t244.sampleLen'); root = await pg.evaluate('__t244.smp.root')
        check(n > 0.5 * 44100, f'a sound sampled: {n} samples')
        check(root == 57, f'its root found: {root} (A3 is 57)')
        await pg.screenshot(path='/tmp/smp-1.png')
        # two keys at once: A3 (white 5) and C4 (white 7), by two touches
        ww = 792 / 15
        cdp = await pg.context.new_cdp_session(pg)
        pts = [{'x': 8 + 22 + ww * 5.5, 'y': 8 + 252 + 90, 'id': 1}, {'x': 8 + 22 + ww * 7.5, 'y': 8 + 252 + 90, 'id': 2}]
        await cdp.send('Input.dispatchTouchEvent', {'type': 'touchStart', 'touchPoints': pts}); await pg.wait_for_timeout(400)
        held = await pg.evaluate('__t244.held'); await pg.screenshot(path='/tmp/smp-2.png')
        await cdp.send('Input.dispatchTouchEvent', {'type': 'touchEnd', 'touchPoints': []}); await pg.wait_for_timeout(200)
        check(sorted(held or []) == [57, 60], f'two keys held at once: {held}')
        # the direction key: FWD, REV, ALT, round again
        for want in (1, 2, 0):
            await pg.mouse.click(*P(183 + 25, 196 + 17)); await pg.wait_for_timeout(250)
            d = await pg.evaluate('__t244.smp.dir')
            if want == 2: await pg.screenshot(path='/tmp/smp-alt.png')
            check(d == want, f'the direction key steps to {["FWD", "REV", "ALT"][want]}')
        # the playhead moves the way the sound plays: backwards in REV, forward in FWD
        for want, name in ((1, 'REV'), (0, 'FWD')):
            while await pg.evaluate('__t244.smp.dir') != want:
                await pg.mouse.click(*P(183 + 25, 196 + 17)); await pg.wait_for_timeout(150)
            await pg.mouse.move(*P(22 + ww * 2.5, 252 + 90)); await pg.mouse.down(); await pg.wait_for_timeout(250)
            a = await pg.evaluate('__t244.tape.smpV'); await pg.wait_for_timeout(200)
            b2 = await pg.evaluate('__t244.tape.smpV')
            if want == 1: await pg.screenshot(path='/tmp/smp-head.png')
            await pg.mouse.up(); await pg.wait_for_timeout(100)
            moved = a and b2 and (b2[0][0] - a[0][0])
            check(bool(moved) and (moved < 0) == (want == 1), f'{name}: the playhead moves {"backwards" if want else "forward"} ({moved and round(moved, 3)})')
        # trim: drag the end marker to the middle
        W = [82.0, 118.0, 202.0, 36.0]
        await pg.mouse.move(*P(W[0] + W[2] - 1, W[1] + 10)); await pg.mouse.down(); await pg.mouse.move(*P(W[0] + W[2] * 0.5, W[1] + 10), steps=5); await pg.mouse.up()
        check(abs(await pg.evaluate('__t244.smp.end') - 0.5) < 0.05, 'the end marker trims the sound')
        # track 2, REC, a few notes, STOP
        await pg.mouse.click(*P(600 + 54 + 24, 115)); await pg.wait_for_timeout(300)
        check(await pg.evaluate('__t244.smp.track') == 1 and await pg.evaluate('__t244.armed') == 1, 'track 2 chosen and armed')
        await pg.mouse.click(*P(600 + 2 * 72 + 33, 164)); await pg.wait_for_timeout(600)   # REC
        for k in (0, 2, 4):
            await pg.mouse.move(*P(22 + ww * (k + 0.5), 252 + 90)); await pg.mouse.down(); await pg.wait_for_timeout(300); await pg.mouse.up(); await pg.wait_for_timeout(100)
        await pg.mouse.click(*P(600 + 33, 164)); await pg.wait_for_timeout(1200)   # STOP
        a = await pg.evaluate('__t244.dump(1)')
        loud = sum(1 for v in a if abs(v) > 500)
        check(loud > 0.3 * 44100, f'played onto track 2: {loud / 44100:.2f} s of sound')
        check(await pg.evaluate('__t244.song.params[1].phoneMic') is False, "track 2 marked as not from the phone's mic")
        await pg.screenshot(path='/tmp/smp-3.png')
        await pg.mouse.click(*P(724 + 37, 18 + 16)); await pg.wait_for_timeout(400)
        check(await pg.evaluate('__t244.page') == 1, 'back to the tape')
        check(not errs, 'no errors ' + str(errs))
        await b.close()
asyncio.run(main()); srv.terminate()
print('ALL OK' if ok else 'FAILED'); sys.exit(0 if ok else 1)
