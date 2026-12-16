# The sampler after iOS takes the sound away and the machine is built again: the keys still play the sampled sound.
import asyncio, math, struct, subprocess, sys, tempfile, wave
from playwright.async_api import async_playwright
tmp = tempfile.mktemp(suffix='.wav')
with wave.open(tmp, 'wb') as w:
    sr = 48000; w.setnchannels(1); w.setsampwidth(2); w.setframerate(sr)
    w.writeframes(b''.join(struct.pack('<h', int(0.4*math.exp(-((i%(2*sr))/sr)*1.5)*math.sin(2*math.pi*220*i/sr)*32767)) for i in range(20*sr)))
srv = subprocess.Popen([sys.executable, '-m', 'http.server', '8781', '-d', __import__('os').path.join(__import__('os').path.dirname(__file__), '..', 'web')], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
async def main():
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path='/usr/bin/google-chrome', args=['--use-fake-ui-for-media-stream','--use-fake-device-for-media-stream','--use-file-for-fake-audio-capture='+tmp,'--autoplay-policy=no-user-gesture-required'])
        pg = await b.new_page(viewport={'width':852,'height':393}, device_scale_factor=2, has_touch=True, is_mobile=True)
        await pg.goto('http://localhost:8781/index.html'); await pg.wait_for_timeout(3000)
        P = lambda x,y:(x+8,y+8)
        await pg.touchscreen.tap(*P(363,35)); await pg.wait_for_timeout(500)
        await pg.touchscreen.tap(*P(106,213)); await pg.wait_for_timeout(1500)
        await pg.touchscreen.tap(*P(106,213)); await pg.wait_for_timeout(800)
        print('len', await pg.evaluate('__t244.sampleLen'), 'audio', await pg.evaluate('__t244.audio'))
        await pg.evaluate('__t244.rebuild()'); await pg.wait_for_timeout(300)
        await pg.touchscreen.tap(*P(500,60)); await pg.wait_for_timeout(1500)   # a touch on the plate wakes a new machine
        print('after rebuild audio', await pg.evaluate('__t244.audio'), 'armed', await pg.evaluate('__t244.armed'))
        ww=792/15
        cdp = await pg.context.new_cdp_session(pg)
        await cdp.send('Input.dispatchTouchEvent', {'type':'touchStart','touchPoints':[{'x':8+22+ww*5.5,'y':8+252+90,'id':1}]})
        mx=0
        for _ in range(10):
            await pg.wait_for_timeout(100); m = await pg.evaluate('__t244.tape.master'); mx=max(mx,*m)
        print('held', await pg.evaluate('__t244.held'), 'master peak', mx)
        await cdp.send('Input.dispatchTouchEvent', {'type':'touchEnd','touchPoints':[]})
        await b.close()
asyncio.run(main()); srv.terminate()
