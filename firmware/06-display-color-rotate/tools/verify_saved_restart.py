"""One-click save -> verified result -> reset -> no password input -> reconnect and RTC test."""
import time,json,serial,subprocess
from pathlib import Path
from device_control import wait_ready,send,response,capture
ROOT=Path(__file__).resolve().parents[1]
def port():
 p=serial.Serial();p.port='COM28';p.baudrate=115200;p.timeout=.2;p.write_timeout=5;p.dtr=False;p.rts=False;return p
with port() as link:
 ready=wait_ready(link);end=time.monotonic()+25
 while not ready.get('wifi') and time.monotonic()<end:time.sleep(1);ready=wait_ready(link)
 if not ready.get('wifi'):raise RuntimeError('not connected before save')
 send(link,{'cmd':'wifi_save'});response(link);end=time.monotonic()+40
 while time.monotonic()<end:
  before=wait_ready(link)
  if before.get('wifi_save_result')==0 and before.get('wifi_saved'):break
  time.sleep(1)
 else:raise RuntimeError('save never verified')
subprocess.run(['D:/Espressif/tools/python_env/idf5.5_py3.12_env/Scripts/python.exe','-m','esptool','--port','COM28','--baud','115200','chip_id'],check=True)
with port() as link:
 time.sleep(3);after=wait_ready(link);end=time.monotonic()+30
 while not after.get('wifi') and time.monotonic()<end:time.sleep(1);after=wait_ready(link)
 gates={'save_before':before.get('wifi_save_result')==0,'reset_detected':after['uptime_ms']<before['uptime_ms'],'auto_reconnect':bool(after.get('wifi')),'persisted_saved_flag':bool(after.get('wifi_saved')),'auto_city_persisted':bool(after.get('auto_city')),'rtc_real_time':after.get('time_source') in ['rtc','ntp'] and abs(after['epoch']-time.time())<10}
 capture(link,ROOT/'evidence/device-after-saved-reset.png')
report={'scope':'device NVS save verified then esptool reset without any Wi-Fi credentials or USB time input','gates':gates,'pass':all(gates.values()),'before':before,'after':after}
(ROOT/'evidence/saved-restart-validation.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
print(json.dumps(gates));raise SystemExit(0 if report['pass'] else 1)
