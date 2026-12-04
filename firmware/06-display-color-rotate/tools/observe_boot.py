"""Passively save device boot/network logs, then query actual state and capture in same session."""
import sys,time,json,serial
from pathlib import Path
from device_control import wait_ready,capture
ROOT=Path(__file__).resolve().parents[1]
link=serial.Serial();link.port=sys.argv[1] if len(sys.argv)>1 else 'COM28';link.baudrate=115200;link.timeout=.2;link.write_timeout=5;link.dtr=False;link.rts=False
log=bytearray()
with link:
 end=time.monotonic()+20
 while time.monotonic()<end:log.extend(link.read(4096))
 (ROOT/'evidence/boot-network.log').write_bytes(log)
 print(log.decode('utf-8','replace')[-14000:],flush=True)
 s=wait_ready(link);print(json.dumps(s,ensure_ascii=False),flush=True)
 (ROOT/'evidence/status-after-network-fix.json').write_text(json.dumps(s,ensure_ascii=False,indent=2),encoding='utf-8')
 capture(link,ROOT/'evidence/device-after-network-fix.png')
