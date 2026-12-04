import ctypes as C, json, subprocess, unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
class L(C.Structure):_fields_=[('city',C.c_char*64),('lat',C.c_double),('lon',C.c_double),('utc_offset',C.c_int)]
class TestLocation(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cj=Path('D:/Espressif/frameworks/esp-idf-v5.5.5/components/json/cJSON');dll=ROOT/'tools/location_test.dll'
  subprocess.run(['D:/Qt/Tools/mingw1310_64/bin/gcc.exe','-std=c11','-O2','-Wall','-Wextra','-Werror','-shared','-Wl,--export-all-symbols','-I'+str(cj),'-I'+str(ROOT/'main'),str(ROOT/'main/clock_location.c'),str(cj/'cJSON.c'),'-o',str(dll)],check=True)
  cls.lib=C.CDLL(str(dll));cls.lib.clock_location_parse.argtypes=[C.c_char_p,C.POINTER(L)];cls.lib.clock_location_parse.restype=C.c_bool
 def base(self):return {'success':True,'city':'广州','latitude':23.12,'longitude':113.26,'timezone':{'offset':28800}}
 def parse(self,d):
  out=L();out.city='旧城市'.encode();raw=bytes(out);ok=self.lib.clock_location_parse(json.dumps(d,ensure_ascii=False).encode(),C.byref(out))
  if not ok:self.assertEqual(bytes(out),raw)
  return ok,out
 def test_valid(self):
  ok,o=self.parse(self.base());self.assertTrue(ok);self.assertEqual(o.city.decode(),'广州');self.assertEqual(o.utc_offset,28800)
 def test_server_failure(self):
  d=self.base();d['success']=False;self.assertFalse(self.parse(d)[0])
 def test_missing(self):
  for k in self.base():
   d=self.base();del d[k];self.assertFalse(self.parse(d)[0])
 def test_invalid_city(self):
  for city in ['',None,'x'*64,'广州\n坏']:
   d=self.base();d['city']=city;self.assertFalse(self.parse(d)[0])
 def test_coordinates(self):
  for k,v in [('latitude',91),('longitude',-181),('latitude',None),('longitude','113')]:
   d=self.base();d[k]=v;self.assertFalse(self.parse(d)[0])
 def test_timezone(self):
  for v in [-50000,60000,1.5,None,'CST']:
   d=self.base();d['timezone']['offset']=v;self.assertFalse(self.parse(d)[0])
 def test_bad_json(self):self.assertFalse(self.lib.clock_location_parse(b'bad',C.byref(L())))
if __name__=='__main__':unittest.main(verbosity=2)
