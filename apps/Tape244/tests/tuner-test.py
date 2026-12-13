# Tape-244's tuner, in Chrome with a fake microphone: a plucked A string 3 cents sharp, then a bass's low E 12 cents flat.
import asyncio, math, os, struct, subprocess, sys, tempfile, wave
from playwright.async_api import async_playwright
web = os.path.join(os.path.dirname(__file__), '..', 'web')
def pluck(path, f, secs=12, sr=48000):
    with wave.open(path, 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(sr)
        out = bytearray()
        for i in range(secs * sr):
            t = (i % (3 * sr)) / sr   # (plucked again every 3 seconds)
            env = math.exp(-t * 0.9) * min(1, t * 200)
            x = sum(a * math.sin(2 * math.pi * f * h * i / sr) for h, a in ((1, 0.5), (2, 0.35), (3, 0.2), (4, 0.1)))
            out += struct.pack('<h', int(max(-1, min(1, x * env * 0.6)) * 32767))
        w.writeframes(out)
srv = subprocess.Popen([sys.executable, '-m', 'http.server', '8766', '-d', web], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
ok = True
async def run(f, inst, expect_string, expect_cents):
    global ok
    tmp = tempfile.mktemp(suffix='.wav'); pluck(tmp, f)
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path='/usr/bin/google-chrome', args=['--use-fake-ui-for-media-stream', '--use-fake-device-for-media-stream',
            '--use-file-for-fake-audio-capture=' + tmp, '--autoplay-policy=no-user-gesture-required'])
        pg = await b.new_page(viewport={'width': 852, 'height': 393}, device_scale_factor=2)
        await pg.goto('http://localhost:8766/index.html'); await pg.wait_for_timeout(2500)
        P = lambda x, y: (x + 8, y + 8)
        await pg.mouse.click(*P(368 + 43, 20 + 15)); await pg.wait_for_timeout(600)       # TUNER
        await pg.mouse.click(*P(237 + inst * 92 + 43, 18 + 16)); await pg.wait_for_timeout(2000)   # the instrument
        rs = []
        for _ in range(12):
            r = await pg.evaluate('__t244.reading'); rs.append(r); await pg.wait_for_timeout(120)
        good = [r for r in rs if r]
        print(f'{f:.2f} Hz: page {await pg.evaluate("__t244.page")}, readings {len(good)}/12', [(r["string"], round(r["cents"], 1)) for r in good[:4]])
        await pg.screenshot(path=f'/tmp/tuner-{inst}.png')
        if not good or any(r['string'] != expect_string or abs(r['cents'] - expect_cents) > 1.5 for r in good[-4:]): ok = False; print('  WRONG')
        # a reference tone: tap the first string; it sounds, the reading stops; tap again: it stops
        if inst == 3:   # violin, A4 exactly: the lamp; then a reference tone on, and off again
            await pg.screenshot(path='/tmp/tuner-intune.png')
            await pg.mouse.click(*P(279 + 2 * 72 + 31, 326)); await pg.wait_for_timeout(500)
            on = await pg.evaluate('__t244.toneOn')
            await pg.mouse.click(*P(279 + 2 * 72 + 31, 326)); await pg.wait_for_timeout(500)
            off = await pg.evaluate('__t244.toneOn')
            print('  tone', on, off)
            if on != 2 or off != -1: ok = False; print('  TONE WRONG')
        await b.close()
async def main():
    await run(110 * 2 ** (3 / 1200), 0, 1, 3)        # guitar, A2, +3 cents
    await run(41.2034 * 2 ** (-12 / 1200), 1, 0, -12)  # bass, E1, -12 cents
    await run(329.63 * 2 ** (25 / 1200), 2, 2, 25)  # ukulele, E4, +25 cents
    await run(440.0, 3, 2, 0)                        # violin, A4, in tune
asyncio.run(main()); srv.terminate()
print('ALL OK' if ok else 'FAILED'); sys.exit(0 if ok else 1)
