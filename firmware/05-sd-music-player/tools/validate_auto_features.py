"""Actual-device automatic IP/weather and saved Wi-Fi checks. No credentials read or emitted."""
import argparse,time,json,serial
from pathlib import Path
from device_control import wait_ready,send,response,capture
ROOT=Path(__file__).resolve().parents[1]
ap=argparse.ArgumentParser();ap.add_argument('port');ap.add_argument('--initialize',action='store_true');ap.add_argument('--timeout',type=int,default=150);a=ap.parse_args()
link=serial.Serial();link.port=a.port;link.baudrate=115200;link.timeout=.2;link.write_timeout=5;link.dtr=False;link.rts=False
history=[];logs=bytearray()
with link:
 ready=wait_ready(link)
 if a.initialize:
  for payload in [{'cmd':'time_usb','epoch':int(time.time())},{'cmd':'location_auto','enabled':True}]:send(link,payload);response(link)
 end_wifi=time.monotonic()+25
 while not ready.get('wifi') and time.monotonic()<end_wifi:
  time.sleep(1);ready=wait_ready(link)
 if not ready.get('wifi'):raise RuntimeError('device did not reconnect within 25 seconds')
 send(link,{'cmd':'wifi_save'});response(link)
 deadline=time.monotonic()+a.timeout
 while time.monotonic()<deadline:
  s=wait_ready(link);s['pc_epoch']=time.time();history.append(s)
  gates={'real_mode':s.get('mode')==0,'wifi':bool(s.get('wifi')),'auto_city':bool(s.get('auto_city')),'ip_location':bool(s.get('ip_location_valid')) and s.get('location_source')=='ip','weather':bool(s.get('weather_valid')) and not s.get('weather_stale'),'time':s.get('time_valid') and abs(s['epoch']-time.time())<10,'nvs_save_verified':s.get('wifi_saved') and s.get('wifi_save_result')==0}
  print(json.dumps({'gates':gates,'city':s.get('city'),'time_source':s.get('time_source')},ensure_ascii=False),flush=True)
  if all(gates.values()):break
  until=time.monotonic()+5
  while time.monotonic()<until:logs.extend(link.read(4096))
 capture(link,ROOT/'evidence/device-autocity-live.png')
 report={'scope':'real device IP city + HTTPS weather + explicit time source + one-click NVS verified save','pass':all(gates.values()),'gates':gates,'statuses':history}
 (ROOT/'evidence/auto-features-validation.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
 (ROOT/'evidence/auto-features-network.log').write_bytes(logs)
print('AUTO FEATURES PASS' if report['pass'] else 'NOT COMPLETE')
raise SystemExit(0 if report['pass'] else 1)
