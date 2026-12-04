"""Headless config workflow regression: Wi-Fi provisioning must not mask boot time failure."""
import sys,queue
from pathlib import Path
from unittest.mock import patch
from types import SimpleNamespace
sys.path.insert(0,str(Path(__file__).resolve().parents[3]/'ClockConfig'))
import configure_clock as m
class Var:
 def __init__(self,value):self.value=value
 def get(self):return self.value
 def set(self,value):self.value=value
class Port:
 def __enter__(self):return self
 def __exit__(self,*args):pass
 def reset_input_buffer(self):pass
packets=[]
a=SimpleNamespace(choice=SimpleNamespace(current=lambda:-1),auto_city=Var(True),cities=[],vars={'port':Var('TEST'),'ssid':Var('TEST_ONLY'),'password':Var('TESTONLY')},tz=Var('CST-8'),status=Var(''),q=queue.Queue(),start=lambda f:f())
with patch.object(m.serial,'Serial',Port),patch.object(m,'wait_ready',lambda p:{}),patch.object(m,'response',lambda p:{'ok':True}),patch.object(m.time,'sleep',lambda n:None),patch.object(m,'send',lambda p,data:packets.append(dict(data))):
 m.App.provision(a)
assert [p['cmd'] for p in packets]==['location_auto','wifi','mode']
assert not any(p['cmd']=='time_usb' for p in packets)
assert a.q.get()[0]=='done'
print('PASS: configuring Wi-Fi does not inject PC time; explicit real mode requested; dummy serial only.')
