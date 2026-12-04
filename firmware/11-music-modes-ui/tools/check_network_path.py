"""Device-side TCP path diagnostic + actual capture. Does not probe unrelated LAN devices."""
import time,json,serial,sys
from pathlib import Path
from device_control import wait_ready,send,response,capture
ROOT=Path(__file__).resolve().parents[1]
link=serial.Serial();link.port=sys.argv[1] if len(sys.argv)>1 else 'COM28';link.baudrate=115200;link.timeout=.2;link.write_timeout=5;link.dtr=False;link.rts=False
logs=bytearray();statuses=[]
with link:
 statuses.append(wait_ready(link))
 send(link,{'cmd':'net_probe'});response(link)
 end=time.monotonic()+40
 while time.monotonic()<end:logs.extend(link.read(4096))
 statuses.append(wait_ready(link));capture(link,ROOT/'evidence/device-current-live.png')
(ROOT/'evidence/network-path.log').write_bytes(logs)
(ROOT/'evidence/status-network-path.json').write_text(json.dumps(statuses,ensure_ascii=False,indent=2),encoding='utf-8')
print(logs.decode('utf-8','replace')[-14000:]);print(json.dumps(statuses[-1],ensure_ascii=False))
