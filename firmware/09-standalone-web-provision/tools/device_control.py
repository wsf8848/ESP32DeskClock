"""One-session USB configure/capture. Never prints passwords; no flash/erase commands."""
from __future__ import annotations
import argparse, getpass, json, os, struct, time, zlib
from pathlib import Path
import serial
from PIL import Image
MAGIC=b'BCLK5651'
def read_exact(link,n,seconds=15):
    data=bytearray();end=time.monotonic()+seconds
    while len(data)<n and time.monotonic()<end:
        data.extend(link.read(min(4096,n-len(data))))
    if len(data)!=n:raise RuntimeError(f'truncated transfer: {len(data)}/{n}')
    return bytes(data)
def rgb565_image(data,w,h):
    if len(data)!=w*h*2:raise ValueError('invalid frame length')
    rgb=bytearray(w*h*3)
    for i,(v,) in enumerate(struct.iter_unpack('<H',data)):
        rgb[i*3:i*3+3]=bytes((((v>>11)&31)*255//31,((v>>5)&63)*255//63,(v&31)*255//31))
    return Image.frombytes('RGB',(w,h),bytes(rgb))
def send(link,packet):
    link.write((json.dumps(packet,ensure_ascii=False)+'\n').encode());link.flush()
def response(link):
    end=time.monotonic()+8
    while time.monotonic()<end:
        raw=link.readline()
        if raw.startswith(b'{'):
            r=json.loads(raw)
            if not r.get('ok'):raise RuntimeError(r.get('error','device rejected command'))
            return r
    raise RuntimeError('no JSON acknowledgement')
def wait_ready(link,seconds=30):
    """Bounded handshake before mutation; tolerate USB re-enumeration/startup latency."""
    deadline=time.monotonic()+seconds
    while time.monotonic()<deadline:
        send(link,{'cmd':'status'})
        until=min(deadline,time.monotonic()+3)
        while time.monotonic()<until:
            raw=link.readline()
            if not raw.startswith(b'{'):continue
            try:r=json.loads(raw)
            except (ValueError,UnicodeDecodeError):continue
            if r.get('ok') and r.get('width')==320 and r.get('height')==240 and 'version' in r:return r
        time.sleep(.3)
    raise RuntimeError('device not ready after bounded USB handshake')

def capture(link,output):
    link.reset_input_buffer();send(link,{'cmd':'snap'})
    window=bytearray();end=time.monotonic()+10
    while time.monotonic()<end:
        c=link.read(1)
        if c:window.extend(c);window=window[-len(MAGIC):]
        if bytes(window)==MAGIC:break
    else:raise RuntimeError('capture header not received')
    w,h,n,crc=struct.unpack('<HHII',read_exact(link,12))
    if not 1<=w<=1024 or not 1<=h<=1024 or n!=w*h*2:raise RuntimeError('invalid capture geometry')
    raw=read_exact(link,n,30)
    if zlib.crc32(raw)!=crc:raise RuntimeError('CRC mismatch; do not accept torn/corrupt screenshot')
    output=Path(output);output.parent.mkdir(parents=True,exist_ok=True)
    rgb565_image(raw,w,h).save(output)
    output.with_suffix('.rgb565').write_bytes(raw)
    print(f'Captured SPI/LVGL shadow {w}x{h}, CRC32={crc:08x}: {output.resolve()}')
def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('port');ap.add_argument('--startup-wait',type=float,default=3)
    sub=ap.add_subparsers(dest='action',required=True)
    s=sub.add_parser('capture');s.add_argument('--output',required=True);s.add_argument('--mode',choices=['online','offline','live']);s.add_argument('--wait',type=float,default=1)
    s=sub.add_parser('mode');s.add_argument('value',choices=['online','offline','live'])
    sub.add_parser('status');sub.add_parser('refresh');sub.add_parser('wifi_save');sub.add_parser('time_usb')
    s=sub.add_parser('location_auto');s.add_argument('--enabled',choices=['yes','no'],default='yes')
    s=sub.add_parser('wifi');s.add_argument('--ssid',required=True)
    s=sub.add_parser('city');s.add_argument('--name',required=True);s.add_argument('--lat',type=float,required=True);s.add_argument('--lon',type=float,required=True);s.add_argument('--tz',default='CST-8',help='POSIX timezone, not an IANA name')
    a=ap.parse_args();link=serial.Serial();link.port=a.port;link.baudrate=115200;link.timeout=.25;link.write_timeout=5;link.dtr=False;link.rts=False
    with link:
        # Explicit opening avoids the default DTR/RTS pulses from Serial(port).
        if not link.is_open:link.open()
        time.sleep(a.startup_wait);link.reset_input_buffer();wait_ready(link)
        if a.action=='capture':
            if a.mode:send(link,{'cmd':'mode','value':a.mode});response(link)
            time.sleep(a.wait);capture(link,a.output);return
        payload={'cmd':a.action}
        if a.action=='time_usb':payload['epoch']=int(time.time())
        if a.action=='location_auto':payload['enabled']=a.enabled=='yes'
        if a.action=='mode':payload['value']=a.value
        if a.action=='wifi':
            password=os.environ.get('CLOCK_WIFI_PASSWORD')
            if password is None:password=getpass.getpass('Wi-Fi password (hidden): ')
            if not 1<=len(a.ssid.encode())<=32 or len(password.encode())>63 or 0<len(password.encode())<8:raise ValueError('SSID/password byte length invalid')
            payload.update(ssid=a.ssid,password=password)
        if a.action=='city':
            if not -90<=a.lat<=90 or not -180<=a.lon<=180 or not a.name:raise ValueError('invalid location')
            payload.update(name=a.name,lat=a.lat,lon=a.lon,tz=a.tz)
        send(link,payload)
        if 'password' in payload:payload['password']='';password=''
        print(json.dumps(response(link),ensure_ascii=False))
if __name__=='__main__':main()
