"""Verify true boot defaults and preserved connectivity without injecting network/time/weather."""
import serial,time,json
from pathlib import Path
from device_control import send,response,wait_ready,capture
R=Path(__file__).resolve().parents[1];E=R/'evidence';checks={};states=[]
p=serial.Serial();p.port='COM28';p.baudrate=115200;p.timeout=.2;p.write_timeout=5;p.dtr=False;p.rts=False
report={'pass':False,'checks':checks,'states':states,'time_or_wifi_injected':False}
def write():(E/'boot-defaults-device.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
def state():s=wait_ready(p);states.append(s);write();return s
def cmd(d):send(p,d);response(p);time.sleep(.3)
def wait(fn,seconds=30):
 end=time.monotonic()+seconds
 while time.monotonic()<end:
  s=state()
  if fn(s):return s
  time.sleep(.5)
 raise RuntimeError('state deadline expired')
def check(k,v):
 checks[k]=bool(v);write();print(('PASS ' if v else 'FAIL ')+k,flush=True)
 if not v:raise RuntimeError(k)
try:
 with p:
  s=wait(lambda s:s['music']['audio_ready'] and not s['music']['scanning'])
  check('firmware12',s['version']=='0.12.0')
  check('first_boot_50_random',s['music']['volume']==50 and s['music']['mode']==0)
  check('no_autoplay',not s['music']['playing'])
  cmd({'cmd':'page','value':'music'});time.sleep(.5);capture(p,E/'device-first-boot-music50.png')
  for m in [1,2]:
   cmd({'cmd':'music','action':'mode','value':m});wait(lambda s:s['music']['mode']==m);check('runtime_mode_'+str(m),True)
  cmd({'cmd':'music','action':'volume','value':17});s=wait(lambda s:s['music']['volume']==17);before=s['uptime_ms']
  cmd({'cmd':'restart'});time.sleep(4)
  s=wait(lambda s:s['uptime_ms']<before and s['music']['audio_ready'] and not s['music']['scanning'])
  check('restart_resets_to_50_random',s['music']['volume']==50 and s['music']['mode']==0)
  check('restart_stays_silent_until_play',not s['music']['playing'])
  s=wait(lambda s:s['wifi'] and s['time_valid'] and s['weather_valid'] and s['ip_location_valid'],180)
  check('wifi_time_weather_survived',True)
  cmd({'cmd':'page','value':'clock'});time.sleep(.5);capture(p,E/'device-final-clock.png')
  cmd({'cmd':'page','value':'music'});time.sleep(.5);capture(p,E/'device-final-music50.png')
  report['pass']=all(checks.values());write()
except Exception as e:report['failure']=type(e).__name__+': '+str(e);write();print('NOT COMPLETE',report['failure'],flush=True)
print(json.dumps({'pass':report['pass'],'checks':checks}),flush=True);raise SystemExit(0 if report['pass'] else 2)
