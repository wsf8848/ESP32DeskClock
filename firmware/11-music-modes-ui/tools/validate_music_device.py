"""Real SD/UI/control audit; injected taps are explicitly not physical-touch proof."""
import serial,time,json,sys
from pathlib import Path
from device_control import wait_ready,send,response,capture
from compare_capture import compare
from device_control import rgb565_image
import subprocess
ROOT=Path(__file__).resolve().parents[1]
link=serial.Serial();link.port='COM28';link.baudrate=115200;link.timeout=.25;link.write_timeout=5;link.dtr=False;link.rts=False
logs=bytearray();states=[];checks={}
def cmd(packet):send(link,packet);response(link);time.sleep(.4)
with link:
 start=wait_ready(link);states.append(start)
 for mode in ['online','offline']:
  cmd({'cmd':'page','value':'clock'});cmd({'cmd':'mode','value':mode});file=ROOT/'evidence'/('device-'+mode+'.png');capture(link,file)
  checks[mode]=compare(ROOT/'evidence'/('host-'+mode+'.png'),file,ROOT/'evidence'/('compare-'+mode+'.json'))['exact_match']
 # Same UI tap handler used by real touchscreen, but transport-injected test only.
 cmd({'cmd':'tap_test','x':303,'y':227});s=wait_ready(link);states.append(s);checks['gear_navigation_injected']=s.get('page')==1
 capture(link,ROOT/'evidence/device-music-page.png')
 for value in [0,55,100,25]:
  cmd({'cmd':'music','action':'volume','value':value});s=wait_ready(link);states.append(s);checks['volume_'+str(value)]=s['music']['volume']==value
 if states[-1]['music']['sd_ready'] and states[-1]['music']['count']:
  cmd({'cmd':'music','action':'play'});end=time.monotonic()+5
  while time.monotonic()<end:logs.extend(link.read(4096))
  a=wait_ready(link);states.append(a);checks['decoded_and_i2s_output']=a['music']['decoded_frames']>0 and a['music']['bytes_output']>0
  capture(link,ROOT/'evidence/device-music-playing.png')
  cmd({'cmd':'music','action':'play'});a=wait_ready(link);states.append(a);checks['pause']=a['music']['paused']
  cmd({'cmd':'music','action':'play'});a=wait_ready(link);states.append(a);checks['resume']=a['music']['playing']
  cmd({'cmd':'music','action':'next'});time.sleep(1);a=wait_ready(link);states.append(a)
  cmd({'cmd':'music','action':'previous'});time.sleep(1);a=wait_ready(link);states.append(a)
  cmd({'cmd':'music','action':'stop'})
 else:
  cmd({'cmd':'music','action':'play'});s=wait_ready(link);states.append(s);checks['no_fake_play_without_tracks']=not s['music']['playing']
 cmd({'cmd':'tap_test','x':20,'y':25});s=wait_ready(link);states.append(s);checks['back_navigation_injected']=s['page']==0
 cmd({'cmd':'mode','value':'live'});
 end=time.monotonic()+45
 while wait_ready(link).get('mode')!=0:
  if time.monotonic()>end:raise RuntimeError('live mode not applied; reject demo data')
  time.sleep(.5)
 states.append(wait_ready(link))
 capture(link,ROOT/'evidence/device-clock-live-settings.png')
report={'scope':'real software screenshots, device status and controls; tap_test is synthetic, not physical touch; I2S write is not proof of audible speaker sound','ui_controls_pass':all(checks.values()),'checks':checks,'physical_touch_verified':False,'audible_sound_verified':False,'card_has_mp3':bool(states[-1]['music']['sd_ready'] and states[-1]['music']['count']),'statuses':states}
(ROOT/'evidence/music-device-validation.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8');(ROOT/'evidence/music-serial.log').write_bytes(logs)
print(json.dumps({'checks':checks,'music':states[-1]['music']},ensure_ascii=False));raise SystemExit(0 if report['ui_controls_pass'] else 1)
