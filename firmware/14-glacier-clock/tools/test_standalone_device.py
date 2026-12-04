"""Lab-only end-to-end validation. Real board HTTP, NTP, IP and weather; never inject PC time/weather."""
import json,sys,time,serial,urllib.request,urllib.error,traceback
from pathlib import Path
from device_control import send,response,wait_ready,capture
ROOT=Path(__file__).resolve().parents[1];E=ROOT/'evidence';E.mkdir(exist_ok=True)
credentials=json.loads(sys.stdin.readline());history=[];checks={};opener=urllib.request.build_opener(urllib.request.ProxyHandler({}));base=None;token=None
p=serial.Serial();p.port='COM28';p.baudrate=115200;p.timeout=.2;p.write_timeout=5;p.dtr=False;p.rts=False

def record(s):
 history.append(s);(E/'standalone-states.json').write_text(json.dumps(history,ensure_ascii=False,indent=2),encoding='utf-8')
def command(d):send(p,d);return response(p)
def state():s=wait_ready(p);record(s);return s
def wait_for(test,seconds,label):
 end=time.monotonic()+seconds
 while time.monotonic()<end:
  s=state()
  if test(s):print('PASS:',label,flush=True);checks[label]=True;return s
  time.sleep(2)
 checks[label]=False;raise RuntimeError(label+' timed out')
def req(path,payload=None,auth=True,raw=None,content='application/json'):
 data=raw if raw is not None else (json.dumps(payload).encode() if payload is not None else None)
 h={}
 if data is not None:h['Content-Type']=content
 if auth and token:h['X-Clock-Token']=token
 with opener.open(urllib.request.Request(base+path,data=data,headers=h),timeout=12) as r:return r.status,r.read()
def valid(s):return s.get('mode')==0 and s.get('wifi') and s.get('time_valid') and s.get('ntp_synced') and s.get('ip_location_valid') and s.get('location_source')=='ip' and s.get('weather_valid') and not s.get('weather_stale') and s.get('weather_successes',0)>0 and abs(s['epoch']-time.time())<15
try:
 with p:
  s=state();assert s['version']=='0.10.0'
  command({'cmd':'wifi','ssid':credentials['ssid'],'password':credentials['password']})
  s=wait_for(lambda s:s['wifi'] and not s.get('provision_pending') and s['wifi_save_result']==0,90,'lab_wifi_connected_and_nvs_verified')
  command({'cmd':'portal','enabled':True});s=wait_for(lambda s:s['portal']['active'],60,'portal_open')
  base='http://'+s['portal']['station_ip'];code,html=req('/');assert code==200 and '连接并永久保存' in html.decode('utf-8-sig');checks['real_http_page']=True
  code,data=req('/api/status');web=json.loads(data);token=web['token'];assert 'password' not in web and credentials['password'].encode() not in data;checks['status_no_password_echo']=True
  for name,payload,auth in [('reject_missing_csrf',{'ssid':'bogus','password':'bogus123'},False),('reject_short_password',{'ssid':'bogus','password':'123'},True),('reject_empty_ssid',{'ssid':'','password':''},True),('reject_oversize_ssid',{'ssid':'a'*33,'password':'12345678'},True)]:
   try:req('/save',payload,auth);checks[name]=False;raise RuntimeError(name+' was accepted')
   except urllib.error.HTTPError as e:assert e.code in [400,403];checks[name]=True
  code,data=req('/save',credentials);assert code==202 and json.loads(data)['saved'] is False;checks['http_save_is_accepted_not_false_success']=True
  time.sleep(3);s=wait_for(lambda s:s['wifi'] and not s.get('provision_pending') and s['wifi_save_result']==0,90,'http_provision_and_commit')
  # Invalid target must time out and leave previous successful profile usable and saved.
  req('/save',{'ssid':'DeskClock-DoesNotExist-Test','password':'wrong-only-test'})
  time.sleep(3);wait_for(lambda s:s.get('provision_pending'),30,'bad_profile_in_progress')
  s=wait_for(lambda s:not s.get('provision_pending') and s.get('wifi') and s.get('wifi_saved') and s.get('wifi_save_result')!=0,100,'bad_profile_rollback_no_nvs_loss')
  command({'cmd':'refresh'})
  s=wait_for(valid,240,'autonomous_ntp_ip_weather')
  command({'cmd':'page','value':'clock'});time.sleep(1);capture(p,E/'device-live-first.png')
  before=s['weather_successes'];epoch=s['epoch'];time.sleep(5);s=state();assert s['epoch']>=epoch+4;checks['clock_ticks']=True
  command({'cmd':'refresh'});s=wait_for(lambda s:valid(s) and s['weather_successes']>before,90,'weather_real_refresh')
  for i in range(3):
   command({'cmd':'restart'});time.sleep(4)
   s=wait_for(lambda s:s['uptime_ms']<120000 and valid(s),200,'software_restart_'+str(i+1))
   command({'cmd':'page','value':'clock'});time.sleep(1);capture(p,E/f'device-restart-{i+1}.png')
   before=s['weather_successes'];command({'cmd':'refresh'});wait_for(lambda s:valid(s) and s['weather_successes']>before,90,f'restart_{i+1}_weather_refresh')
  command({'cmd':'tap_test','x':275,'y':20});time.sleep(1);wait_for(lambda s:s.get('page')==2 and s['portal']['active'],45,'wifi_one_tap_injected')
  capture(p,E/'device-portal-final.png');command({'cmd':'page','value':'clock'});time.sleep(1);capture(p,E/'device-live-final.png')
except Exception as e:
 # Do not serialize input credentials, API session token, or arbitrary request objects.
 print('SUITE NOT COMPLETE:',type(e).__name__,str(e)[:160],flush=True);checks['suite_completed']=False
else:checks['suite_completed']=True
finally:
 credentials['password']='';token=None
 report={'pass':bool(checks) and all(checks.values()),'checks':checks,'time_weather_injected':False,'network':'temporary 2.4GHz lab NAT with real upstream Internet, not a product dependency','physical_touch_verified':False,'physical_power_cycle_tested':False,'statuses':history}
 (E/'standalone-validation.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
print(json.dumps({'pass':report['pass'],'checks':checks},ensure_ascii=False),flush=True);raise SystemExit(0 if report['pass'] else 2)
