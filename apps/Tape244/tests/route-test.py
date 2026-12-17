# Tape-244 when the sound goes elsewhere (Bluetooth off): the next tap builds the machine again, where the sound is
# now; the tape stays where it was and keeps playing.
import asyncio, os, subprocess, sys
from playwright.async_api import async_playwright
web = os.path.join(os.path.dirname(__file__), '..', 'web')
srv = subprocess.Popen([sys.executable, '-m', 'http.server', '8784', '-d', web], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
ok = True
def check(c, what):
    global ok
    print(('ok   ' if c else 'FAIL ') + what); ok = ok and c
async def main():
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path='/usr/bin/google-chrome', args=['--use-fake-ui-for-media-stream', '--use-fake-device-for-media-stream', '--autoplay-policy=no-user-gesture-required'])
        pg = await b.new_page(viewport={'width': 852, 'height': 393}); errs = []; pg.on('pageerror', lambda e: errs.append(str(e)))
        await pg.goto('http://localhost:8784/index.html'); await pg.wait_for_timeout(2500)
        lay = await pg.evaluate("fetch('assets/layout.json').then(r => r.json())")
        play = next(k for k in lay['pages']['p1']['keys'] if k['id'] == 'play')['r']
        await pg.mouse.click(play[0] + play[2] / 2 + 8, play[1] + play[3] / 2 + 8); await pg.wait_for_timeout(3000)
        before = await pg.evaluate('__t244.tape.pos'); gen = await pg.evaluate('__t244.engineId')
        await pg.evaluate('__t244.soundMoved()')
        await pg.mouse.click(430, 380); await pg.wait_for_timeout(1500)   # a tap on the plate's edge
        t = await pg.evaluate('__t244.tape')
        check(await pg.evaluate('__t244.engineId') != gen, 'the machine built again after the tap')
        check(t['playing'] and t['pos'] >= before, f"the tape kept its place and plays on ({before:.1f} s -> {t['pos']:.1f} s)")
        check(not errs, 'no errors ' + str(errs[:1]))
        await b.close()
asyncio.run(main()); srv.terminate()
print('ALL OK' if ok else 'FAILED'); sys.exit(0 if ok else 1)
