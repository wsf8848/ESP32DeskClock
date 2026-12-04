"""Real music modes/UI/NVS test. Never writes SD, no fabricated EOF, no Wi-Fi/time/weather input."""
import argparse,json,time,serial
from pathlib import Path
from device_control import send,response,wait_ready,capture
from compare_capture import compare
R=Path(__file__).resolve().parents[1];E=R/'evidence'
a=argparse.ArgumentParser();a.add_argument('--natural',action='store_true');a.add_argument('--eof-timeout',type=int,default=600);o=a.parse_args()
p=serial.Serial();p.port='COM28';p.baudrate=115200;p.timeout=.2;p.write_timeout=5;p.dtr=False;p.rts=False
report={'pass':False,'checks':{},'statuses':[],'physical_touch_verified':False,'speaker_listened_by_script':False,'sd_modified':False,'natural_end_simulated':False}
checks=report['checks']
def persist(): (E/'music-modes-device-validation.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
def state():
 s=wait_ready(p);report['statuses'].append(s);persist();return s
def check(label,ok):
 checks[label]=bool(ok);persist();print(('PASS ' if ok else 'FAIL ')+label,flush=True)
 if not ok:raise RuntimeError(label)
def cmd(d):send(p,d);response(p);time.sleep(.35)
def music(action,value=None):
 d={'cmd':'music','action':action}
 if value is not None:d['value']=value
 cmd(d)
def until(fn,seconds=20):
 end=time.monotonic()+seconds
 while time.monotonic()<end:
  s=state()
  if fn(s):return s
  time.sleep(.5)
 raise RuntimeError('device state deadline expired')
def mode(value):
 music('mode',value);return until(lambda s:s['music']['mode']==value and s['music']['mode_save_error']==0)
def natural(value,label):
 before=mode(value);old=before['music'];end=time.monotonic()+o.eof_timeout;last=-1
 while time.monotonic()<end:
  s=state();m=s['music']
  if m['natural_ends']>old['natural_ends'] and m['track_starts']>old['track_starts'] and m['playing'] and m['elapsed_ms']>400:
   expected=old['index'] if value==2 else (old['index']+1)%m['count']
   ok=m['index']==expected if value!=0 else (m['count']==1 or m['index']!=old['index'])
   check(label,ok);capture(p,E/(label+'.png'));return s
  if m['error'] or not m['playing']:raise RuntimeError('audio stopped before natural EOF')
  seconds=m['elapsed_ms']//1000
  if seconds//15!=last:last=seconds//15;print(label,'index=',m['index'],'elapsed=',seconds,'natural_ends=',m['natural_ends'],flush=True)
  time.sleep(2)
 check(label,False)
try:
 with p:
  start=state();check('firmware_11',start['version']=='0.12.0');original_volume=start['music']['volume']
  check('sd_has_multiple_tracks',start['music']['sd_ready'] and start['music']['count']>1)
  music('stop');music('volume',10)
  for name in ['online','offline']:
   cmd({'cmd':'page','value':'clock'});cmd({'cmd':'mode','value':name});capture(p,E/('device-'+name+'.png'))
   check('pixel_exact_'+name,compare(E/('host-'+name+'.png'),E/('device-'+name+'.png'),E/('compare-'+name+'.json'))['exact_match'])
  cmd({'cmd':'mode','value':'live'});until(lambda s:s['mode']==0 and s['wifi'] and s['time_valid'] and s['weather_valid'],180)
  cmd({'cmd':'page','value':'clock'});until(lambda s:s['page']==0)
  cmd({'cmd':'tap_test','x':280,'y':206});until(lambda s:s['page']==1);check('inset_entry_injected',True)
  for m in range(3):
   mode(m);capture(p,E/f'device-music-mode-{m}-idle.png')
  # Actual top-right pill cycles all three modes, playing continues.
  for expected in [0,1,2]:
   cmd({'cmd':'tap_test','x':257,'y':23});until(lambda s:s['music']['mode']==expected);check('mode_pill_'+str(expected),True)
  mode(1);music('play');s=until(lambda s:s['music']['playing'] and s['music']['decoded_frames']>5)
  check('sequence_starts_first',s['music']['index']==0)
  capture(p,E/'device-sequence-playing.png')
  music('previous');s=until(lambda s:s['music']['index']==s['music']['count']-1 and s['music']['elapsed_ms']>100)
  check('sequence_previous_wrap',True);music('next');until(lambda s:s['music']['index']==0);check('sequence_next_wrap',True)
  music('next');until(lambda s:s['music']['index']==1);check('sequence_next_order',True)
  mode(2);music('previous');until(lambda s:s['music']['index']==0);music('next');until(lambda s:s['music']['index']==1);check('repeat_manual_prev_next',True)
  s=mode(0);old=s['music']['index'];music('next');s=until(lambda s:s['music']['index']!=old);current=s['music']['index'];check('random_next_no_repeat',True)
  music('previous');until(lambda s:s['music']['index']==old);check('random_previous_history',True)
  music('play');until(lambda s:s['music']['paused']);music('play');until(lambda s:s['music']['playing']);check('pause_resume',True)
  # Do not drive actual speaker to 100% for regression.
  for v in [0,10,25]:music('volume',v);until(lambda s:s['music']['volume']==v)
  check('volume_0_10_25',True);music('volume',10)
  mode(1);before=state();cmd({'cmd':'restart'});time.sleep(4);s=until(lambda s:s['uptime_ms']<before['uptime_ms'],20)
  check('boot_defaults_after_reset',s['music']['mode']==0 and s['music']['volume']==50)
  mode(1)
  s=until(lambda s:s['wifi'] and s['time_valid'] and s['weather_valid'] and s['ip_location_valid'],180)
  check('network_time_weather_preserved',True);capture(p,E/'device-clock-after-music-restart.png')
  cmd({'cmd':'page','value':'music'});music('play');s=until(lambda s:s['music']['playing'] and s['music']['elapsed_ms']>400)
  check('sequence_first_after_reset',s['music']['index']==0)
  if o.natural:
   natural(2,'real_repeat_one_eof')
   natural(1,'real_sequence_eof')
   natural(0,'real_random_eof')
  else:report['natural_eof_pending']=True
  for m in range(3):mode(m);capture(p,E/f'device-music-mode-{m}-playing.png')
  mode(0);music('volume',original_volume)
  cmd({'cmd':'page','value':'clock'});capture(p,E/'device-clock-inset-entry.png');cmd({'cmd':'page','value':'music'})
  report['pass']=all(checks.values());persist()
except Exception as e:
 report['failure']=type(e).__name__+': '+str(e);persist();print('NOT COMPLETE:',report['failure'],flush=True)
print(json.dumps({'pass':report['pass'],'checks':checks}),flush=True);raise SystemExit(0 if report['pass'] else 2)
