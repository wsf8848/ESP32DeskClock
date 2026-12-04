"""Final acceptance after USER webpage provisioning. No Wi-Fi credentials, PC time, demo, or weather injection."""
import argparse,json,time,serial
from pathlib import Path
from device_control import wait_ready,send,response,capture
R=Path(__file__).resolve().parents[1];E=R/'evidence';checks={};history=[]
a=argparse.ArgumentParser();a.add_argument('--port',default='COM28');a.add_argument('--wait',type=int,default=180);o=a.parse_args()
p=serial.Serial();p.port=o.port;p.baudrate=115200;p.timeout=.2;p.write_timeout=5;p.dtr=False;p.rts=False
report={'pass':False,'checks':checks,'time_weather_or_credentials_injected':False,'physical_power_cycle_tested':False,'statuses':history}
def persist():
 (E/'autonomous-restarts-validation.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
def status():
 s=wait_ready(p);history.append(s);persist();return s
def gates(s):
 return {'real_mode':s.get('mode')==0,'wifi':s.get('wifi') is True,'saved':s.get('wifi_saved') is True and s.get('wifi_save_result')==0 and not s.get('provision_pending'),'automatic_time':s.get('time_valid') is True and s.get('time_source') in ['ntp','http_date','rtc'] and abs(s.get('epoch',0)-time.time())<15,'ip_location':s.get('ip_location_valid') is True and s.get('location_source')=='ip','weather':s.get('weather_valid') is True and not s.get('weather_stale') and s.get('weather_successes',0)>0,'weather_ranges':0<=s.get('humidity',-1)<=100 and -100<=s.get('temperature',-999)<=70}
def command(d):send(p,d);response(p)
def wait_valid(seconds,label,predicate=lambda s:True):
 end=time.monotonic()+seconds
 while time.monotonic()<end:
  s=status();g=gates(s)
  if all(g.values()) and predicate(s):checks[label]=True;persist();print('PASS',label,flush=True);return s
  print(label,json.dumps(g),flush=True);time.sleep(3)
 checks[label]=False;persist();raise RuntimeError(label+' not passed; no restart performed until actual data ready')
try:
 with p:
  s=wait_valid(o.wait,'initial_autonomous_ready')
  command({'cmd':'page','value':'clock'});time.sleep(1);capture(p,E/'autonomous-initial-clock.png')
  epoch=s['epoch'];time.sleep(7);s=status();checks['seconds_progress']=s['epoch']>=epoch+6 and all(gates(s).values());persist()
  n=s['weather_successes'];command({'cmd':'refresh'});wait_valid(100,'initial_weather_refresh',lambda s:s['weather_successes']>n)
  for i in range(1,4):
   before=status();command({'cmd':'restart'});time.sleep(4)
   boot=status();checks[f'restart_{i}_reset_seen']=boot['uptime_ms']<before['uptime_ms'];persist()
   if not checks[f'restart_{i}_reset_seen']:raise RuntimeError('software reset not observed')
   s=wait_valid(180,f'restart_{i}_autonomous',lambda s:s['uptime_ms']<190000)
   checks[f'restart_{i}_no_usb_source']=s['time_source']!='usb';persist()
   command({'cmd':'page','value':'clock'});time.sleep(1);capture(p,E/f'autonomous-restart-{i}.png')
   n=s['weather_successes'];command({'cmd':'refresh'});wait_valid(100,f'restart_{i}_weather_refresh',lambda s:s['weather_successes']>n)
  report['pass']=all(checks.values());persist()
except Exception as e:
 print('NOT COMPLETE:',type(e).__name__,str(e),flush=True);persist()
print(json.dumps({'pass':report['pass'],'checks':checks}),flush=True);raise SystemExit(0 if report['pass'] else 2)
