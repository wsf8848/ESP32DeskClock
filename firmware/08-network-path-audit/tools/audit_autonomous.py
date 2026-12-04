"""Actual onboard recovery audit. Never sends USB time, location, Wi-Fi secrets or demo data."""
import argparse,json,time,serial
from pathlib import Path
from device_control import wait_ready,send,response,capture
ROOT=Path(__file__).resolve().parents[1]
a=argparse.ArgumentParser();a.add_argument('--bg',action='store_true');a.add_argument('--seconds',type=int,default=120);a.add_argument('--probe',action='store_true');o=a.parse_args()
phase='bg' if o.bg else 'default'
p=serial.Serial();p.port='COM28';p.baudrate=115200;p.timeout=.2;p.write_timeout=5;p.dtr=False;p.rts=False
statuses=[]
with p, (ROOT/f'evidence/recovery-{phase}.log').open('ab',buffering=0) as log:
 statuses.append(wait_ready(p));capture(p,ROOT/f'evidence/before-{phase}.png')
 if o.bg:send(p,{'cmd':'wifi_bg_test','enabled':True});response(p)
 if o.probe:send(p,{'cmd':'net_probe'});response(p)
 end=time.monotonic()+o.seconds;next_status=0
 while time.monotonic()<end:
  if time.monotonic()>=next_status:send(p,{'cmd':'status'});next_status=time.monotonic()+5
  line=p.readline();log.write(line)
  if line.startswith(b'{'):
   try:s=json.loads(line)
   except ValueError:continue
   if 'version' in s:
    statuses.append(s)
    (ROOT/f'evidence/recovery-{phase}-status.json').write_text(json.dumps(statuses,ensure_ascii=False,indent=2),encoding='utf-8')
    print(json.dumps({k:s.get(k) for k in ['version','wifi','time_source','time_valid','weather_valid','ip_location_valid','city','epoch','uptime_ms']},ensure_ascii=False),flush=True)
 statuses.append(wait_ready(p));capture(p,ROOT/f'evidence/after-{phase}.png')
s=statuses[-1];gates={k:bool(s.get(k)) for k in ['wifi','time_valid','weather_valid','ip_location_valid']};gates['real_mode']=s.get('mode')==0;gates['autonomous_time']=s.get('time_source') in ['ntp','http_date','rtc'];gates['clock_matches_pc']=abs(s['epoch']-time.time())<15
report={'pass':all(gates.values()),'gates':gates,'no_usb_time_or_demo_sent':True,'physical_power_cycle_performed_by_script':False,'statuses':statuses}
(ROOT/f'evidence/audit-{phase}.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
print(json.dumps({'pass':report['pass'],'gates':gates},ensure_ascii=False));raise SystemExit(0 if report['pass'] else 2)
