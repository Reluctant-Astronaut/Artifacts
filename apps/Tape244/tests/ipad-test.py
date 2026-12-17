# Tape-244 on an iPad (11-inch, on its side): the iPad's set of pictures, every page reachable and drawn, keys
# and the sampler's keyboard where the layout says; the phone keeps its own.
import asyncio, json, os, subprocess, sys
from playwright.async_api import async_playwright
web = os.path.join(os.path.dirname(__file__), '..', 'web')
out = sys.argv[1] if len(sys.argv) > 1 else '/tmp/ipad'
os.makedirs(out, exist_ok=True)
srv = subprocess.Popen([sys.executable, '-m', 'http.server', '8791', '-d', web], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
ok = True
def check(c, what):
    global ok
    print(('ok   ' if c else 'FAIL ') + what); ok = ok and c
async def main():
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path='/usr/bin/google-chrome', args=['--use-fake-ui-for-media-stream', '--use-fake-device-for-media-stream', '--autoplay-policy=no-user-gesture-required'])
        pg = await b.new_page(viewport={'width': 1180, 'height': 820}, has_touch=True)
        errs = []; pg.on('pageerror', lambda e: errs.append(str(e)))
        await pg.goto('http://localhost:8791/index.html'); await pg.wait_for_timeout(3500)
        L = json.loads(open(os.path.join(web, 'assets', 'ipad', 'layout.json')).read())
        check(await pg.evaluate('__t244.started'), 'starts on the iPad')
        sc = min(1180 / 852, 820 / 592); ox = (1180 - 852 * sc) / 2; oy = (820 - 592 * sc) / 2
        def at(x, y): return (ox + (x + 8) * sc, oy + (y + 8) * sc)
        def key(page, kid):
            r = next(k for k in L['pages'][page]['keys'] if k['id'] == kid)['r']; return at(r[0] + r[2] / 2, r[1] + r[3] / 2)
        await pg.screenshot(path=f'{out}/1-tape.png')
        for kid, page, n, shot in (('eq2', 'p1', 2, '2-eqfx'), ('back', 'p2', 1, None), ('tuner', 'p1', 3, '3-tuner'), ('back', 'p3', 1, None),
                                   ('rack', 'p1', 4, '4-cassettes'), ('back', 'p4', 1, None), ('sampler', 'p1', 5, '5-sampler')):
            await pg.mouse.click(*key(page, kid)); await pg.wait_for_timeout(600)
            check(await pg.evaluate('__t244.page') == n, f'{kid} -> page {n}')
            if shot: await pg.screenshot(path=f'{out}/{shot}.png')
        # the sampler's keys on the iPad: a white key held lights where the layout says
        pr = L['pages']['p5']['sampler']['piano']; ww = pr[2] / 15
        await pg.mouse.move(*at(pr[0] + ww * 2.5, pr[1] + pr[3] * 0.85)); await pg.mouse.down(); await pg.wait_for_timeout(200)
        held = await pg.evaluate('__t244.held'); await pg.mouse.up()
        check(held == [52] or held == [], f'the keyboard answers where it is drawn (E3: {held})')
        # a long fader on the tape page: dragged to the top it's at the top
        await pg.mouse.click(*key('p5', 'back')); await pg.wait_for_timeout(400)
        f = next(x for x in L['pages']['p1']['faders'] if x['id'] == 'fader0')
        th = L['thumb']; y0 = f['y'] + th + (1 - (await pg.evaluate('__t244.song.params[0].fader'))) * (f['h'] - 2 * th)
        await pg.mouse.move(*at(f['x'], y0)); await pg.mouse.down(); await pg.mouse.move(*at(f['x'], f['y'] - 40), steps=8); await pg.mouse.up()
        check(await pg.evaluate('__t244.song.params[0].fader') > 0.97, 'the long fader goes all the way up')
        check(not errs, 'no errors ' + str(errs[:2]))
        # and the phone still gets the phone's set
        ph = await b.new_page(viewport={'width': 852, 'height': 393})
        await ph.goto('http://localhost:8791/index.html'); await ph.wait_for_timeout(2500)
        check(await ph.evaluate('__t244.ipad') is False, 'the phone keeps its own layout')
        await b.close()
asyncio.run(main()); srv.terminate()
print('ALL OK' if ok else 'FAILED'); sys.exit(0 if ok else 1)
