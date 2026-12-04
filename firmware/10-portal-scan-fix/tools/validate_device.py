"""One real serial session: status, both UI states, strict pixel compare, and stability."""
import argparse,json,time,serial
from pathlib import Path
from device_control import wait_ready,send,response,capture
from compare_capture import compare
ROOT=Path(__file__).resolve().parents[1]
ap=argparse.ArgumentParser();ap.add_argument('port');ap.add_argument('--seconds',type=int,default=60);ap.add_argument('--final-mode',choices=['online','live'],default='live');a=ap.parse_args()
link=serial.Serial();link.port=a.port;link.baudrate=115200;link.timeout=.25;link.write_timeout=5;link.dtr=False;link.rts=False
statuses=[];reports={};logs=bytearray()
with link:
 time.sleep(3);statuses.append(wait_ready(link))
 for mode in ['online','offline']:
  send(link,{'cmd':'mode','value':mode});response(link);time.sleep(.5)
  file=ROOT/'evidence'/('device-'+mode+'.png');capture(link,file)
  reports[mode]=compare(ROOT/'evidence'/('host-'+mode+'.png'),file,ROOT/'evidence'/('compare-'+mode+'.json'))
  if not reports[mode]['exact_match']:raise RuntimeError('pixel mismatch; static UI not accepted')
 # Keep study desk on the chosen online demo after test (not a true network claim).
 send(link,{'cmd':'mode','value':a.final_mode});response(link)
 statuses.append(wait_ready(link));start=time.monotonic();next_check=start+10
 while time.monotonic()-start<a.seconds:
  if time.monotonic()>=next_check:
   statuses.append(wait_ready(link));next_check=time.monotonic()+10
  else:logs.extend(link.read(4096))
 statuses.append(wait_ready(link))
for before,after in zip(statuses,statuses[1:]):
 if after['uptime_ms']<=before['uptime_ms']:raise RuntimeError('uptime reset or stalled')
if statuses[-1]['uptime_ms']-statuses[1]['uptime_ms']<(a.seconds-1)*1000:raise RuntimeError('device timer too slow or reset')
for word in [b'Guru Meditation',b'stack overflow',b'panic',b'Brownout']:
 if word in logs:raise RuntimeError('panic marker in passive serial data')
report={'scope':'real LVGL/SPI software screenshots and single-USB-session stability; not physical color/touch or real data','port':a.port,'seconds':a.seconds,'pixel_reports':reports,'statuses':statuses,'serial_panic_markers':False,'pass':True}
(ROOT/'evidence/device-validation.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
(ROOT/'evidence/device-stability-serial.log').write_bytes(logs)
print('REAL DEVICE STATIC UI PASS; no physical-screen/real-network claim')
