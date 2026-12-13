# Tape-244's side B: turn over, record a rising sweep, turn back: it plays falling (reversed); undo turns it forwards again.
# Also: a double-tap on the cassette as the very first touch (the engine still starting) must still turn the tape over.
import asyncio, math, os, struct, subprocess, sys, tempfile, wave
from playwright.async_api import async_playwright
web = os.path.join(os.path.dirname(__file__), '..', 'web')
tmp = tempfile.mktemp(suffix='.wav')
with wave.open(tmp, 'wb') as w:   # a sweep 200 Hz -> 2 kHz every 2 s, over and over
    sr = 48000; w.setnchannels(1); w.setsampwidth(2); w.setframerate(sr); ph = 0; out = bytearray()
    for i in range(20 * sr):
        t = (i % (2 * sr)) / sr; f = 200 * (10 ** (t / 2)); ph += 2 * math.pi * f / sr
        out += struct.pack('<h', int(0.5 * math.sin(ph) * 32767))
    w.writeframes(out)
srv = subprocess.Popen([sys.executable, '-m', 'http.server', '8770', '-d', web], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
ok = True
def check(c, what):
    global ok
    print(('ok   ' if c else 'FAIL ') + what); ok = ok and c
def zc(a):   # zero crossings per 1000 samples
    return 1000 * sum(1 for i in range(1, len(a)) if (a[i - 1] < 0) != (a[i] < 0)) / max(1, len(a))
async def main():
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path='/usr/bin/google-chrome', args=['--use-fake-ui-for-media-stream', '--use-fake-device-for-media-stream',
            '--use-file-for-fake-audio-capture=' + tmp, '--autoplay-policy=no-user-gesture-required'])
        pg = await b.new_page(viewport={'width': 852, 'height': 393}, device_scale_factor=2)
        errs = []; pg.on('pageerror', lambda e: errs.append(str(e)))
        await pg.goto('http://localhost:8770/index.html'); await pg.wait_for_timeout(2500)
        P = lambda x, y: (x + 8, y + 8)
        cas = P(613, 110)
        # the very first touch is the double-tap
        check(await pg.evaluate('__t244.audio') == 'none', 'no engine yet')
        await pg.mouse.click(*cas); await pg.wait_for_timeout(110); await pg.mouse.click(*cas); await pg.wait_for_timeout(1200)
        check(await pg.evaluate('__t244.tape && __t244.tape.side') == 'B', 'a double-tap as the first touch turns the tape over to B')
        # record on B
        await pg.mouse.click(*P(58 + 4 + 20, 240 + 25)); await pg.wait_for_timeout(800)
        await pg.mouse.click(*P(488 + 4 * 52 + 20, 230)); await pg.wait_for_timeout(2600)
        await pg.mouse.click(*P(488 + 2 * 52 + 20, 230)); await pg.wait_for_timeout(1000)
        a1 = await pg.evaluate('__t244.dump(0)')
        nz = [i for i, v in enumerate(a1) if abs(v) > 300]
        check(len(nz) > 48000, f'recorded on B: {len(nz) / 48000:.2f} s')
        s0, s1 = nz[0], nz[-1]
        # turn back to A
        await pg.mouse.click(*cas); await pg.wait_for_timeout(110); await pg.mouse.click(*cas); await pg.wait_for_timeout(1200)
        check(await pg.evaluate('__t244.tape.side') == 'A', 'back on A')
        a2 = await pg.evaluate('__t244.dump(0)')
        seg1, seg2 = a1[s0:s1 + 1], a2[s0:s1 + 1]
        # reversed: the take, read backwards, lines up with what is there now (at the best offset; the take's fades blur its edges)
        import numpy as np
        x1, x2 = np.array(seg1, float), np.array(seg2, float)
        r = x1[::-1][4000:-4000]
        best = max(range(-3000, 3001, 1), key=lambda k: float(np.dot(x2[4000 + k:4000 + k + len(r)], r)) if 0 <= 4000 + k and 4000 + k + len(r) <= len(x2) else -1e30)
        seg = x2[4000 + best:4000 + best + len(r)]
        corr = float(np.dot(seg, r) / (np.linalg.norm(seg) * np.linalg.norm(r) + 1e-9))
        fwd = float(np.dot(x2[4000:-4000], x1[4000:-4000]) / (np.linalg.norm(x2[4000:-4000]) * np.linalg.norm(x1[4000:-4000]) + 1e-9))
        check(corr > 0.95 and fwd < 0.5, f'what was recorded on B now plays reversed (matches the take reversed: {corr:.3f}; as recorded: {fwd:.3f})')
        await pg.wait_for_timeout(600)
        check(len(await pg.evaluate('__t244.song.bRegions')) == 0 and await pg.evaluate('__t244.song.side') == 'A', 'the song is saved on A')
        await pg.mouse.click(*P(488 + 4, 274 + 15)); await pg.wait_for_timeout(800)   # UNDO
        a3 = await pg.evaluate('__t244.dump(0)')
        back = sum(1 for x, y in zip(a3[s0:s1 + 1], seg1) if abs(x - y) < 400) / len(seg1)
        check(back > 0.95 and await pg.evaluate('__t244.tape.side') == 'B', f'UNDO turns it forwards again, on B ({back:.1%})')
        check(not errs, 'no errors ' + str(errs))
        await b.close()
asyncio.run(main()); srv.terminate()
print('ALL OK' if ok else 'FAILED'); sys.exit(0 if ok else 1)
