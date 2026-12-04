"""Passively observe real boot/time/TLS state; never inject host clock or weather."""
import time,serial,json,sys
from pathlib import Path
from device_control import wait_ready,capture
ROOT=Path(__file__).resolve().parents[1]
link=serial.Serial();link.port='COM28';link.baudrate=115200;link.timeout=.15;link.write_timeout=5;link.dtr=False;link.rts=False
log=bytearray()
with link:
 end=time.monotonic()+65
 while time.monotonic()<end:log.extend(link.read(4096))
 (ROOT/'evidence/recovery-network-boot.log').write_bytes(log)
 state=wait_ready(link);(ROOT/'evidence/recovery-status.json').write_text(json.dumps(state,ensure_ascii=False,indent=2),encoding='utf-8')
 capture(link,ROOT/'evidence/device-recovery-real.png')
 print(json.dumps(state,ensure_ascii=False));print(log.decode('utf-8','replace')[-18000:])
