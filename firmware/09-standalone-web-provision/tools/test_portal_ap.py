"""Actual SoftAP/DNS/HTTP/browser validation; restores PC's existing WLAN profile, never exports it."""
import json,serial,subprocess,time,socket,struct,urllib.request,urllib.error,sys,xml.sax.saxutils as x
from pathlib import Path
from device_control import wait_ready,send,response,capture
R=Path(__file__).resolve().parents[1];E=R/'evidence';checks={};profile=R/'tools/.temporary-ap-profile.xml';prior='gztjz'
p=serial.Serial();p.port='COM28';p.baudrate=115200;p.timeout=.2;p.write_timeout=5;p.dtr=False;p.rts=False
opener=urllib.request.build_opener(urllib.request.ProxyHandler({}));token=None
try:
 with p:
  wait_ready(p);send(p,{'cmd':'portal','enabled':True});response(p);time.sleep(1)
  send(p,{'cmd':'page','value':'setup'});response(p);time.sleep(1)
  send(p,{'cmd':'portal_info'});info=response(p)
  capture(p,E/'device-setup-real.png')
 xml=f'''<?xml version="1.0"?><WLANProfile xmlns="http://www.microsoft.com/networking/WLAN/profile/v1"><name>{x.escape(info['ssid'])}</name><SSIDConfig><SSID><name>{x.escape(info['ssid'])}</name></SSID></SSIDConfig><connectionType>ESS</connectionType><connectionMode>manual</connectionMode><MSM><security><authEncryption><authentication>WPA2PSK</authentication><encryption>AES</encryption><useOneX>false</useOneX></authEncryption><sharedKey><keyType>passPhrase</keyType><protected>false</protected><keyMaterial>{x.escape(info['key'])}</keyMaterial></sharedKey></security></MSM></WLANProfile>'''
 profile.write_text(xml,encoding='utf-8')
 subprocess.run(['netsh','wlan','add','profile','filename='+str(profile.resolve()),'user=current'],check=True,stdout=subprocess.DEVNULL)
 profile.unlink();subprocess.run(['netsh','wlan','connect','name='+info['ssid']],check=True,stdout=subprocess.DEVNULL)
 for i in range(25):
  try:
   with opener.open('http://192.168.4.1/api/status',timeout=2) as r:web=json.load(r)
   break
  except Exception:time.sleep(1)
 else:raise RuntimeError('PC could not reach board AP HTTP')
 checks['actual_ap_wifi_http']=True;token=web.pop('token');(E/'portal-status-no-token.json').write_text(json.dumps(web,ensure_ascii=False,indent=2),encoding='utf-8')
 q=b'\x23\x45\x01\x00\x00\x01\x00\x00\x00\x00\x00\x00'+b'\x0bconnecttest\x07example\x00\x00\x01\x00\x01'
 with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as d:
  d.settimeout(3);d.sendto(q,('192.168.4.1',53));reply=d.recv(512);assert reply[:2]==q[:2] and reply[-4:]==socket.inet_aton('192.168.4.1');checks['actual_captive_dns']=True
 with opener.open('http://192.168.4.1/generate_204',timeout=5) as r:assert r.status==200 and '连接并永久保存' in r.read().decode('utf-8-sig');checks['captive_redirect']=True
 for name,body,auth in [('no_csrf',{'ssid':'test','password':'12345678'},False),('short_password',{'ssid':'test','password':'1'},True),('long_ssid',{'ssid':'a'*33,'password':'12345678'},True)]:
  h={'Content-Type':'application/json'}
  if auth:h['X-Clock-Token']=token
  try:
   opener.open(urllib.request.Request('http://192.168.4.1/save',data=json.dumps(body).encode(),headers=h),timeout=5)
   raise RuntimeError('Invalid form accepted: '+name)
  except urllib.error.HTTPError as e:assert e.code in [400,403];checks[name]=True
 # Render actual firmware-hosted page in installed Edge. Token never captured in screenshots.
 js=R/'tools/.portal-browser.cjs'
 js.write_text("const {chromium}=require('C:/Users/Bee/.cache/codex-runtimes/codex-primary-runtime/dependencies/node/node_modules/playwright');(async()=>{const b=await chromium.launch({channel:'msedge',headless:true});const p=await b.newPage({viewport:{width:430,height:1000}});await p.goto('http://192.168.4.1/');await p.waitForTimeout(1500);await p.screenshot({path:"+json.dumps(str((E/'portal-real-browser.png').resolve()))+",fullPage:true});await b.close()})().catch(e=>{console.error(e.name+': '+e.message);process.exit(2)});",encoding='utf-8')
 try:subprocess.run(['node',str(js)],check=True,stdout=subprocess.DEVNULL);checks['browser_render']=True
 finally:js.unlink(missing_ok=True)
except Exception as e:print('PORTAL SUITE:',type(e).__name__,str(e)[:180]);checks['suite_completed']=False
else:checks['suite_completed']=True
finally:
 token=None
 subprocess.run(['netsh','wlan','connect','name='+prior],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
 if 'info' in locals():subprocess.run(['netsh','wlan','delete','profile','name='+info['ssid']],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL);info['key']=''
 profile.unlink(missing_ok=True)
 (E/'portal-ap-validation.json').write_text(json.dumps({'pass':all(checks.values()),'checks':checks,'physical_touch_verified':False,'network_credentials_logged':False},ensure_ascii=False,indent=2),encoding='utf-8')
print(json.dumps(checks));raise SystemExit(0 if checks.get('suite_completed') and all(checks.values()) else 2)
