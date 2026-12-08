from pathlib import Path
from playwright.sync_api import sync_playwright
import json
root=Path(__file__).parent
with sync_playwright() as p:
 b=p.chromium.launch(executable_path='/opt/playwright/browsers/chromium-1247/chrome-linux64/chrome',headless=True,args=['--no-sandbox'])
 page=b.new_page(viewport={'width':1440,'height':1100});errors=[];network=[]
 page.on('pageerror',lambda e:errors.append(str(e)));page.on('request',lambda r:network.append(r.url) if r.url.startswith(('http:','https:')) else None)
 page.goto((root/'arayuz-onizleme.html').as_uri());page.wait_for_function('!!window.previewTest')
 for name in ['home','radio','news','calc','games','connect']:
  page.locator('[data-page="'+name+'"]').click();assert page.evaluate('window.previewTest.page')==name
 page.evaluate("previewTest.setPage('calc')")
 for expression,answer in [('(12+8)*3','60'),('1.5+2.25','3.75'),('-4*-3','12'),('2*(3+4)/7','2')]:
  assert page.evaluate('(s)=>previewTest.evaluate(s)',expression)==answer
 page.locator('#expression').fill('1/0');page.locator('#calculate').click()
 assert page.evaluate("(()=>{try{previewTest.evaluate('alert(1)');return false}catch{return true}})()")
 assert page.evaluate("(()=>{try{previewTest.evaluate('1/0');return false}catch{return true}})()")
 page.locator('[data-page="games"]').click();page.evaluate("previewTest.handle('Enter')");assert page.evaluate('previewTest.playing')
 page.evaluate("previewTest.handle('ArrowUp')");page.evaluate("previewTest.handle('Escape')")
 for i in range(2):
  page.evaluate("previewTest.handle('ArrowRight')");page.evaluate("previewTest.handle('Enter')");assert page.evaluate('previewTest.playing')
  page.evaluate("previewTest.handle('ArrowLeft')");page.evaluate("previewTest.handle('ArrowUp')");page.evaluate("previewTest.handle('ArrowDown')");page.evaluate("previewTest.handle('Escape')")
 page.evaluate("previewTest.setPage('home')");page.screenshot(path=str(root/'arayuz-desktop.png'),full_page=True)
 page.locator('[data-page="radio"]').click();page.screenshot(path=str(root/'radyo-desktop.png'),full_page=True)
 page.set_viewport_size({'width':390,'height':844});page.evaluate("previewTest.setPage('games')")
 assert page.evaluate('document.documentElement.scrollWidth<=window.innerWidth')
 page.screenshot(path=str(root/'arayuz-mobile.png'),full_page=True)
 assert not errors,errors
 assert not network,network
 (root/'prototype-tests.json').write_text(json.dumps({'navigation':'passed','calculator':'passed','zero_division_rejected':True,'executable_input_rejected':True,'three_game_modes':'passed','mobile_horizontal_overflow':False,'browser_errors':errors,'external_network_requests':network,'physical_device_tested':False,'firmware_integrated':False},indent=2))
 b.close()
print('PASS: offline UI, six screens, calculator, three game modes, desktop/mobile layout; no network or browser errors. Not firmware.')
