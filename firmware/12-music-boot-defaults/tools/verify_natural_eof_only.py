"""Continue real natural-end checks without restarting board or disturbing selected song/volume."""
import json,time,serial
from pathlib import Path
from device_control import wait_ready,send,response,capture
R=Path(__file__).resolve().parents[1];E=R/'evidence';p=serial.Serial();p.port='COM28';p.baudrate=115200;p.timeout=.2;p.write_timeout=5;p.dtr=False;p.rts=False
report={'pass':False,'checks':{},'states':[],'eof_simulated':False,'sd_written':False,'physical_touch_verified':False}
def save(): (E/'music-natural-eof-validation.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
def state():
 s=wait_ready(p);report['states'].append(s);save();return s
def command(d):send(p,d);response(p)
try:
 with p:
  original=state();original_mode=original['music']['mode']
  if not original['music']['playing']:raise RuntimeError('Current song not playing; refusing to restart selected music')
  for value,label in [(2,'real_repeat_one_eof'),(1,'real_sequence_eof'),(0,'real_random_eof')]:
   command({'cmd':'music','action':'mode','value':value});time.sleep(.5);s=state();before=s['music'];baseline_samples=s['physical_touch_samples'];start_up=s['uptime_ms'];deadline=time.monotonic()+660;last=-1
   capture(p,E/(label+'-before.png'))
   while time.monotonic()<deadline:
    s=state();m=s['music']
    if s['uptime_ms']<start_up:raise RuntimeError('Unexpected reboot')
    if m['mode']!=value:raise RuntimeError('Play mode changed by another action')
    if m['error'] or not m['playing']:raise RuntimeError('Playback interrupted or failed')
    if m['natural_ends']>before['natural_ends'] and m['track_starts']>before['track_starts'] and m['elapsed_ms']>350:
     expected=before['index'] if value==2 else (before['index']+1)%m['count']
     ok=m['index']==expected if value!=0 else (m['count']==1 or m['index']!=before['index'])
     report['checks'][label]=ok;save()
     if not ok:raise RuntimeError(label+' wrong next index')
     print('PASS',label,'old index',before['index'],'new index',m['index'],'natural_ends',m['natural_ends'],flush=True)
     capture(p,E/(label+'-after.png'));break
    seconds=m['elapsed_ms']//1000
    if seconds//15!=last:last=seconds//15;print(label,'elapsed',seconds,'index',m['index'],'physical_samples',s['physical_touch_samples'],flush=True)
    # Manual previous/next changes cannot satisfy natural_ends condition.
    if m['index']!=before['index'] and m['natural_ends']==before['natural_ends']:raise RuntimeError('Manual track change during natural EOF test')
    time.sleep(2)
   else:raise RuntimeError(label+' did not reach real EOF within 11 minutes')
  command({'cmd':'music','action':'mode','value':original_mode});time.sleep(.5);final=state();capture(p,E/'device-music-final.png')
  command({'cmd':'page','value':'clock'});time.sleep(.5);capture(p,E/'device-clock-final.png');command({'cmd':'page','value':'music'})
  report['checks']['network_time_weather_during_audio']=final['wifi'] and final['time_valid'] and final['weather_valid']
  report['pass']=all(report['checks'].values());save()
except Exception as e:
 report['failure']=type(e).__name__+': '+str(e);save();print('NOT COMPLETE:',report['failure'],flush=True)
print(json.dumps({'pass':report['pass'],'checks':report['checks']}),flush=True);raise SystemExit(0 if report['pass'] else 2)
