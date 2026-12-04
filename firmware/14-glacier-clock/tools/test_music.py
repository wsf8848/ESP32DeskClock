"""Host checks real shared music logic, renderer and user-card safety invariants; not speaker proof."""
import ctypes as C, subprocess, unittest, sys, json
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'tools'))
from device_control import rgb565_image
class MusicTests(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  dll=ROOT/'tools/music_logic_test.dll';subprocess.run(['D:/Qt/Tools/mingw1310_64/bin/gcc.exe','-std=c11','-Wall','-Wextra','-Werror','-shared','-Wl,--export-all-symbols','-I'+str(ROOT/'main'),str(ROOT/'main/music_logic.c'),'-o',str(dll)],check=True)
  cls.lib=C.CDLL(str(dll));cls.lib.music_choose_random.argtypes=[C.c_int,C.c_int,C.c_uint32];cls.lib.music_choose_random.restype=C.c_int;cls.lib.music_is_mp3.argtypes=[C.c_char_p];cls.lib.music_is_mp3.restype=C.c_bool
 def test_no_tracks(self):self.assertEqual(self.lib.music_choose_random(0,-1,77),-1)
 def test_one_track(self):self.assertEqual(self.lib.music_choose_random(1,0,77),0)
 def test_no_immediate_repeat(self):
  for count in [2,3,12,256]:
   for current in range(count):
    for r in [0,1,15,128,65535,0xffffffff]:
     chosen=self.lib.music_choose_random(count,current,r);self.assertGreaterEqual(chosen,0);self.assertLess(chosen,count);self.assertNotEqual(chosen,current)
 def test_first_random_full_range(self):self.assertEqual({self.lib.music_choose_random(12,-1,i) for i in range(100)},set(range(12)))
 def test_three_modes_exhaustive(self):
  fn=self.lib.music_choose_track;fn.argtypes=[C.c_int,C.c_int,C.c_int,C.c_int,C.c_bool,C.c_uint32];fn.restype=C.c_int
  for mode in range(3):
   self.assertEqual(fn(0,-1,mode,1,True,13),-1)
   self.assertEqual(fn(1,0,mode,1,True,13),0)
   for n in [2,5,256]:
    for i in range(n):
     self.assertEqual(fn(n,i,1,1,True,13),(i+1)%n)
     self.assertEqual(fn(n,i,1,-1,False,13),(i-1)%n)
     self.assertEqual(fn(n,i,2,1,True,13),i)
     self.assertEqual(fn(n,i,2,1,False,13),(i+1)%n)
     self.assertEqual(fn(n,i,2,-1,False,13),(i-1)%n)
     self.assertNotEqual(fn(n,i,0,1,True,13),i)
  self.assertEqual(fn(5,-1,1,1,False,13),0)
  self.assertEqual(fn(5,-1,2,1,False,13),0)
 def test_extension(self):
  for name in ['song.mp3','中文.MP3','a.Mp3']:self.assertTrue(self.lib.music_is_mp3(name.encode()))
  for name in ['.mp3','mp3','song.mp3.exe','x.wav','']:self.assertFalse(self.lib.music_is_mp3(name.encode()))
 def test_never_format_user_card(self):
  src=(ROOT/'main/music_player.c').read_text(encoding='utf-8');self.assertIn('.format_if_mount_failed = false',src);self.assertNotIn('fwrite(',src);self.assertNotIn('"wb"',src)
 def test_open_file_single_owner(self):
  src=(ROOT/'main/music_player.c').read_text(encoding='utf-8');self.assertEqual(src.count('fclose('),1);self.assertIn('MUSIC_RESCAN',src)
 def test_music_render_variants(self):
  for mode in ['music','music-empty','music-playing','music-sequence','music-repeat']:
   raw=ROOT/'evidence'/('host-'+mode+'.rgb565');subprocess.run([str(ROOT/'tools/host_render.exe'),str(raw),mode],check=True)
   self.assertEqual(raw.stat().st_size,153600);rgb565_image(raw.read_bytes(),320,240).save(raw.with_suffix('.png'))
if __name__=='__main__':unittest.main(verbosity=2)
