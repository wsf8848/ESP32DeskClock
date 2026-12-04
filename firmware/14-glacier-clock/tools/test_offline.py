"""Tests real shared C renderer/parser and capture protocol; never reports hardware validation."""
import ctypes as C, json, subprocess, sys, tempfile, unittest, zlib, struct
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from device_control import rgb565_image,capture
from PIL import Image,ImageChops
GCC='D:/Qt/Tools/mingw1310_64/bin/gcc.exe'
CJ=Path('D:/Espressif/frameworks/esp-idf-v5.5.5/components/json/cJSON')
class Weather(C.Structure):_fields_=[(s,C.c_int) for s in ['temperature','humidity','low','high','code']]
class Link:
 def __init__(self,data):self.data=bytearray(data);self.sent=b''
 def read(self,n):v=self.data[:n];del self.data[:n];return bytes(v)
 def reset_input_buffer(self):pass
 def write(self,d):self.sent+=d
 def flush(self):pass
class Tests(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  flags=[GCC,'-std=c11','-O2','-Wall','-Wextra','-Werror','-I'+str(ROOT/'main')]
  subprocess.run(flags+[str(ROOT/'tools/host_render.c'),str(ROOT/'main/clock_render.c'),str(ROOT/'main/music_render.c'),str(ROOT/'main/clock_assets.c'),str(ROOT/'main/clock_visual_assets.c'),'-o',str(ROOT/'tools/host_render.exe')],check=True)
  dll=ROOT/'tools/weather_test.dll'
  subprocess.run(flags+['-shared','-Wl,--export-all-symbols','-I'+str(CJ),str(ROOT/'main/clock_weather.c'),str(CJ/'cJSON.c'),'-o',str(dll)],check=True)
  cls.lib=C.CDLL(str(dll));cls.lib.clock_weather_parse.argtypes=[C.c_char_p,C.POINTER(Weather)];cls.lib.clock_weather_parse.restype=C.c_bool
 def fixture(self):return {'current':{'temperature_2m':26.4,'relative_humidity_2m':62,'weather_code':2},'daily':{'temperature_2m_min':[23.1],'temperature_2m_max':[28.2]}}
 def parse(self,obj):
  w=Weather();return self.lib.clock_weather_parse(json.dumps(obj).encode(),C.byref(w)),w
 def test_valid_weather(self):
  ok,w=self.parse(self.fixture());self.assertTrue(ok);self.assertEqual((w.temperature,w.humidity,w.low,w.high,w.code),(26,62,23,28,2))
 def test_missing_fields(self):
  d=self.fixture();del d['current']['relative_humidity_2m'];self.assertFalse(self.parse(d)[0])
 def test_null(self):
  d=self.fixture();d['current']['temperature_2m']=None;self.assertFalse(self.parse(d)[0])
 def test_range(self):
  for key,val in [('temperature_2m',1000),('relative_humidity_2m',101),('weather_code',-1)]:
   d=self.fixture();d['current'][key]=val;self.assertFalse(self.parse(d)[0])
 def test_inverted_daily(self):
  d=self.fixture();d['daily']['temperature_2m_min']=[35];self.assertFalse(self.parse(d)[0])
 def test_empty_arrays(self):
  d=self.fixture();d['daily']['temperature_2m_max']=[];self.assertFalse(self.parse(d)[0])
 def test_bad_json(self):
  self.assertFalse(self.lib.clock_weather_parse(b'{bad',C.byref(Weather())))
 def test_colors(self):
  im=rgb565_image(struct.pack('<HHH',0xf800,0x07e0,0x001f),3,1)
  self.assertEqual(list(im.getdata()),[(255,0,0),(0,255,0),(0,0,255)])
 def test_capture_crc(self):
  raw=struct.pack('<H',0xf800)*4;header=b'BCLK5651'+struct.pack('<HHII',2,2,len(raw),zlib.crc32(raw))
  with tempfile.TemporaryDirectory() as td:
   p=Path(td)/'cap.png';capture(Link(b'log\n'+header+raw),p);self.assertEqual(Image.open(p).size,(2,2))
 def test_corrupt_frame_rejected(self):
  raw=b'\0'*8;header=b'BCLK5651'+struct.pack('<HHII',2,2,8,123)
  with self.assertRaisesRegex(RuntimeError,'CRC mismatch'):capture(Link(header+raw),'unused.png')
 def test_host_render_variants(self):
  renders={}
  for mode in ['online','offline','unknown','edge']:
   raw=ROOT/'evidence'/('host-'+mode+'.rgb565');subprocess.run([str(ROOT/'tools/host_render.exe'),str(raw),mode],check=True)
   self.assertEqual(raw.stat().st_size,320*240*2);im=rgb565_image(raw.read_bytes(),320,240);im.save(raw.with_suffix('.png'));renders[mode]=im
  box=ImageChops.difference(renders['online'],renders['offline']).getbbox();self.assertIsNotNone(box);self.assertGreaterEqual(box[0],249);self.assertLessEqual(box[3],35)
if __name__=='__main__':unittest.main(verbosity=2)

