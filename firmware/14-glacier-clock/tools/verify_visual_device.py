"""Actual V0.13 display regression, live-data readiness and unchanged navigation. No fake time/weather injection."""
import time,json,serial
from pathlib import Path
from device_control import send,response,wait_ready,capture as raw_capture
from compare_capture import compare
R=Path(__file__).resolve().parents[1];E=R/'evidence';checks={};states=[]
p=serial.Serial();p.port='COM28';p.baudrate=115200;p.timeout=.2;p.write_timeout=5;p.dtr=False;p.rts=False
report={'pass':False,'checks':checks,'states':states,'injected_time_weather_credentials':False,'physical_color_touch_verified':False}
def save():(E/'visual-device-validation.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
def capture(link,path):
 for attempt in range(3):
  try:return raw_capture(link,path)
  except RuntimeError as e:
   if 'CRC mismatch' not in str(e) or attempt==2:raise
   report.setdefault('rejected_capture_attempts',[]).append({'file':Path(path).name,'attempt':attempt+1,'reason':str(e)})
   save();print('Rejected bad CRC, retrying independent actual capture',flush=True);time.sleep(2)
   wait_ready(link)
def state():
 s=wait_ready(p);states.append(s);save();return s
def cmd(d):send(p,d);response(p);time.sleep(.5)
def wait(fn,seconds=30):
 end=time.monotonic()+seconds
 while time.monotonic()<end:
  s=state()
  if fn(s):return s
  time.sleep(1)
 raise RuntimeError('state deadline expired')
def check(k,v):
 checks[k]=bool(v);save();print(('PASS ' if v else 'FAIL ')+k,flush=True)
 if not v:raise RuntimeError(k)
def valid(s):return s['mode']==0 and s['wifi'] and s['time_valid'] and abs(s['epoch']-time.time())<15 and s['ip_location_valid'] and s['weather_valid'] and not s['weather_stale']
try:
 with p:
  s=state();check('firmware14',s['version']=='0.14.0');capture(p,E/'device-first-flash.png')
  for mode in ['online','offline']:
   cmd({'cmd':'page','value':'clock'});cmd({'cmd':'mode','value':mode});wait(lambda s:s['page']==0 and s['mode']==(1 if mode=='online' else 2));time.sleep(.5);capture(p,E/f'device-{mode}.png')
   check('pixel_exact_'+mode,compare(E/f'host-{mode}.png',E/f'device-{mode}.png',E/f'compare-{mode}.json')['exact_match'])
  cmd({'cmd':'mode','value':'live'});s=wait(valid,240);check('live_network_time_weather',True)
  cmd({'cmd':'page','value':'clock'});wait(lambda s:s['page']==0);capture(p,E/'device-live-clock.png')
  e=s['epoch'];time.sleep(6);s=state();check('live_seconds_progress',s['epoch']>=e+5 and valid(s))
  before=s['weather_successes'];cmd({'cmd':'refresh'});s=wait(lambda s:valid(s) and s['weather_successes']>before,150);check('actual_weather_refresh',True)
  capture(p,E/'device-live-weather-refreshed.png')
  cmd({'cmd':'tap_test','x':285,'y':211});s=wait(lambda s:s['page']==1);check('music_inset_navigation_injected',True)
  check('music_default_settings',s['music']['mode']==0 and s['music']['volume']==50)
  report['sd_ready_during_audit']=bool(s['music']['sd_ready']);report['sd_tracks']=s['music']['count'];save()
  if not s['music']['sd_ready']:check('no_fake_play_without_card',not s['music']['playing'])
  capture(p,E/'device-music-preserved.png')
  cmd({'cmd':'tap_test','x':26,'y':23});wait(lambda s:s['page']==0);check('music_back_navigation_injected',True)
  # Do not open AP or drive playback just for visual QA; preserve established connections and silence.
  s=state()
  if s['portal']['active']:cmd({'cmd':'portal','enabled':False});wait(lambda s:not s['portal']['active'])
  wait(valid,150);capture(p,E/'device-final-clock.png');s=state();check('final_live_state',valid(s) and s['page']==0)
  report['pass']=all(checks.values());save()
except Exception as e:
 report['failure']=type(e).__name__+': '+str(e);save();print('NOT COMPLETE',report['failure'],flush=True)
 # A failed QA run must never leave the user's clock displaying demo weather.
 try:
  with p:
   s=wait_ready(p)
   if s['mode']!=0:send(p,{'cmd':'mode','value':'live'});response(p)
 except Exception:pass
print(json.dumps({'pass':report['pass'],'checks':checks}),flush=True);raise SystemExit(0 if report['pass'] else 2)
