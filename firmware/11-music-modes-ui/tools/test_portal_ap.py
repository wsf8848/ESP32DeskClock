"""Actual SoftAP/DNS/HTTP/browser validation; restores PC's existing WLAN profile, never exports it."""
import json,serial,subprocess,time,socket,struct,urllib.request,urllib.error,sys,xml.sax.saxutils as x
from pathlib import Path
from device_control import wait_ready,send,response,capture
R=Path(__file__).resolve().parents[1];E=R/'evidence';checks={};profile=R/'tools/.temporary-ap-profile.xml';prior='gztjz'
p=serial.Serial();p.port='COM28';p.baudrate=115200;p.timeout=.2;p.write_timeout=5;p.dtr=False;p.rts=False
opener=urllib.request.build_opener(urllib.request.ProxyHandler({}));token=None
try:
 with p:
  initial=wait_ready(p);print('Firmware under test:',initial['version'],flush=True);send(p,{'cmd':'portal','enabled':True});response(p);time.sleep(1)
  send(p,{'cmd':'page','value':'setup'});response(p);time.sleep(1)
  send(p,{'cmd':'portal_info'});info=response(p)
  capture(p,E/'device-setup-real.png');print('Actual device setup captured',flush=True)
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
 print('Actual AP HTTP connected',flush=True);checks['actual_ap_wifi_http']=True;token=web.pop('token');(E/'portal-status-no-token.json').write_text(json.dumps(web,ensure_ascii=False,indent=2),encoding='utf-8')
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

 # Phone captive checks + browser polling must not exhaust the global socket pool.
 from concurrent.futures import ThreadPoolExecutor
 def poll_status(_):
  with opener.open('http://192.168.4.1/api/status',timeout=12) as r:
   d=json.load(r);return 'scan_generation' in d
 with ThreadPoolExecutor(max_workers=4) as pool:
  assert all(pool.map(poll_status,range(24)))
 checks['24_http_polls_4_concurrent']=True
 print('PASS: 24 actual HTTP requests / 4 parallel clients',flush=True)
 # This gate was missing from V0.9: scan must complete and populate actual Wi-Fi SSIDs, not just return HTTP 200.
 scan_rounds=[]
 for turn in range(3):
  with opener.open('http://192.168.4.1/api/status',timeout=8) as r:before=json.load(r)
  old=before.get('scan_generation',-1)
  request=urllib.request.Request('http://192.168.4.1/api/scan',data=b'',headers={'X-Clock-Token':token},method='POST')
  with opener.open(request,timeout=8) as r:ack=json.load(r)
  print('Scan request:',turn+1,ack,flush=True)
  until=time.monotonic()+40
  transient_timeouts=0
  while time.monotonic()<until:
   time.sleep(1)
   try:
    with opener.open('http://192.168.4.1/api/status',timeout=5) as r:scan_state=json.load(r)
   except (TimeoutError,urllib.error.URLError):
    transient_timeouts+=1;print('Scan polling transient timeout, retrying within same deadline',flush=True);continue
   if scan_state.get('scan_generation',-1)>old and not scan_state.get('scanning',True):break
  else:raise RuntimeError('scan did not complete; last acknowledgement '+json.dumps(ack))
  networks=[n for n in scan_state['scan'] if n.get('ssid')]
  assert networks,'Scan completed but returned no visible Wi-Fi SSIDs'
  assert scan_state['scan_error']==0
  scan_rounds.append({'turn':turn+1,'count':len(networks),'generation':scan_state['scan_generation'],'error':scan_state['scan_error'],'transient_http_timeouts':transient_timeouts})
  print('PASS scan',turn+1,'nonempty SSIDs=',len(networks),'generation=',scan_state['scan_generation'],flush=True)
 (E/'real-scan-rounds.json').write_text(json.dumps(scan_rounds,indent=2),encoding='utf-8')
 checks['three_real_scans_nonempty_ssids']=len(scan_rounds)==3
 checks['fixed_ap_default_password']=info['key']=='12345678'
 if not checks['fixed_ap_default_password']:raise RuntimeError('AP password not requested default')
 # Render actual firmware-hosted page in installed Edge. Token never captured in screenshots.
 js=R/'tools/.portal-browser.cjs'
 browser_script="""const {chromium}=require('C:/Users/Bee/.cache/codex-runtimes/codex-primary-runtime/dependencies/node/node_modules/playwright');
(async()=>{let b;try{b=await chromium.launch({channel:'msedge',headless:true});const p=await b.newPage({viewport:{width:430,height:1000}});await p.goto('http://192.168.4.1/');await p.waitForFunction(()=>document.querySelectorAll('#nets option').length>1);await p.locator('#scan').click();await p.waitForFunction(()=>!document.querySelector('#scan').disabled&&document.querySelector('#scanstate').textContent.includes('已找到'),null,{timeout:25000});await p.locator('#nets').selectOption({index:1});const selected=await p.locator('#nets').inputValue();if(!selected||await p.locator('#ssid').inputValue()!==selected)throw Error('selection not copied to SSID');await p.waitForTimeout(6500);if(await p.locator('#nets').inputValue()!==selected)throw Error('polling cleared selection');await p.screenshot({path:SCREEN_PATH,fullPage:true});console.log('PASS browser: actual Scan click, populated list, selected SSID, selection survived polling');}finally{if(b)await b.close()}})().catch(e=>{console.error(e.name+': '+e.message);process.exit(2)});
""".replace('SCREEN_PATH',json.dumps(str((E/'portal-real-browser.png').resolve())))
 js.write_text(browser_script,encoding='utf-8')
 try:subprocess.run(['node',str(js)],check=True,stdout=subprocess.DEVNULL);checks['browser_render']=True;checks['browser_scan_and_selection_persist']=True
 finally:js.unlink(missing_ok=True)
except Exception as e:print('PORTAL SUITE:',type(e).__name__,str(e)[:180]);checks['suite_completed']=False
else:
 with p:
  final=wait_ready(p)
  assert final['uptime_ms']>initial['uptime_ms'],'Board restarted during scan suite'
  assert final['portal']['scan_generation']>=3
  checks['no_reboot_during_scan_suite']=True
  (E/'scan-suite-final-status.json').write_text(json.dumps(final,ensure_ascii=False,indent=2),encoding='utf-8')
 checks['suite_completed']=True
finally:
 token=None
 subprocess.run(['netsh','wlan','connect','name='+prior],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
 if 'info' in locals():subprocess.run(['netsh','wlan','delete','profile','name='+info['ssid']],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL);info['key']=''
 profile.unlink(missing_ok=True)
 (E/'portal-ap-validation.json').write_text(json.dumps({'pass':all(checks.values()),'checks':checks,'physical_touch_verified':False,'network_credentials_logged':False},ensure_ascii=False,indent=2),encoding='utf-8')
print(json.dumps(checks));raise SystemExit(0 if checks.get('suite_completed') and all(checks.values()) else 2)
