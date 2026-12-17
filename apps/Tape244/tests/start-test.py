# Tape-244 starts even when iOS leaves the storage hanging or a picture never comes; and a normal start is quick.
import asyncio, os, subprocess, sys, time
from playwright.async_api import async_playwright
web = os.path.join(os.path.dirname(__file__), '..', 'web')
srv = subprocess.Popen([sys.executable, '-m', 'http.server', '8783', '-d', web], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
ok = True
def check(c, what):
    global ok
    print(('ok   ' if c else 'FAIL ') + what); ok = ok and c
HANG_FIRST_OPEN = """
(() => { const real = indexedDB.open.bind(indexedDB); let n = 0;
  indexedDB.open = (...a) => { if (n++ === 0) return {}; return real(...a); }; })();
"""
async def started(pg, limit):
    t0 = time.time()
    while time.time() - t0 < limit:
        try:
            if await pg.evaluate('!!(window.__t244 && __t244.started)'): return time.time() - t0
        except Exception: pass
        await pg.wait_for_timeout(200)
    return None
async def main():
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path='/usr/bin/google-chrome')
        for name, init, slow in [('a normal start', None, None), ('the storage hanging at first', HANG_FIRST_OPEN, None), ('a picture that never comes', None, 'bg-p3.jpg')]:
            ctx = await b.new_context(viewport={'width': 852, 'height': 393})
            pg = await ctx.new_page(); errs = []; pg.on('pageerror', lambda e: errs.append(str(e)))
            if init: await pg.add_init_script(init)
            if slow:
                async def never(route): await asyncio.sleep(60)
                await pg.route('**/' + slow + '*', never)
            await pg.goto('http://localhost:8783/index.html')
            t = await started(pg, 25)
            check(t is not None and t < (3 if name == 'a normal start' else 18), f'{name}: up in {t and round(t, 1)} s')
            check(not errs, f'{name}: no errors {errs[:1]}')
            await ctx.close()
        await b.close()
asyncio.run(main()); srv.terminate()
print('ALL OK' if ok else 'FAILED'); sys.exit(0 if ok else 1)
