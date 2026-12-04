"""Validate real Wi-Fi, NTP, clock accuracy, weather, changing live UI; never accepts demo."""
import argparse,json,time,serial
from pathlib import Path
from PIL import Image,ImageChops
from device_control import wait_ready,send,response,capture
ROOT=Path(__file__).resolve().parents[1]
ap=argparse.ArgumentParser();ap.add_argument('port');ap.add_argument('--timeout',type=int,default=180);ap.add_argument('--city');a=ap.parse_args()
link=serial.Serial();link.port=a.port;link.baudrate=115200;link.timeout=.25;link.write_timeout=5;link.dtr=False;link.rts=False
history=[];ok=False
with link:
 time.sleep(2);wait_ready(link);send(link,{'cmd':'mode','value':'live'});response(link)
 end=time.monotonic()+a.timeout
 while time.monotonic()<end:
  status=wait_ready(link);status['pc_epoch_at_check']=time.time();history.append(status)
  gates={'real_mode':status.get('mode')==0,'wifi_ip':bool(status.get('wifi')),'ntp_callback':bool(status.get('ntp_synced')),'clock_accuracy':bool(status.get('time_valid')) and abs(status.get('epoch',0)-time.time())<10,'weather_received':bool(status.get('weather_valid')) and not status.get('weather_stale'),'city_configured':bool(status.get('city')) and status.get('city')!='未知' and (not a.city or status.get('city')==a.city)}
  print(json.dumps({'gates':gates,'uptime_ms':status.get('uptime_ms')},ensure_ascii=False),flush=True)
  if all(gates.values()):ok=True;break
  time.sleep(5)
 if ok:
  first=ROOT/'evidence/device-live-1.png';second=ROOT/'evidence/device-live-2.png';capture(link,first);time.sleep(2);capture(link,second)
  changed=ImageChops.difference(Image.open(first).convert('RGB'),Image.open(second).convert('RGB')).getbbox()
  gates['live_frame_changes']=changed is not None
  ok=all(gates.values())
 report={'scope':'real device Wi-Fi IP/NTP notification/host-time comparison/weather/selected city/live-frame progression','pass':ok,'gates':gates,'statuses':history}
 (ROOT/'evidence/live-validation.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
print('LIVE DATA PASS' if ok else 'NOT COMPLETE: see failed gates; no demo accepted')
raise SystemExit(0 if ok else 1)
