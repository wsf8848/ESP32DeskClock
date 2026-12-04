"""Local interactive provisioning; password stays in RAM and device NVS, not CLI args/logs."""
import json,queue,threading,time,urllib.request,urllib.parse,tkinter as tk
from pathlib import Path
from datetime import datetime
from tkinter import ttk,messagebox
import serial,serial.tools.list_ports
from device_control import send,response,wait_ready
class App:
 def __init__(self):
  self.root=tk.Tk();self.root.title('桌面时钟 · 本机网络与城市配置');self.root.geometry('680x780');self.root.minsize(620,740);self.q=queue.Queue();self.cities=[];self.busy=False
  f=ttk.Frame(self.root,padding=24);f.pack(fill='both',expand=True)
  ttk.Label(f,text='第二阶段：真实时间 / 网络 / 天气',font=('Microsoft YaHei UI',16,'bold')).pack(anchor='w')
  ttk.Label(f,text='请在静态 UI 抓屏通过后配置。密码不会写入电脑文件或日志。',wraplength=565).pack(anchor='w',pady=(8,18))
  self.vars={}
  for key,label,show in [('port','设备串口',''),('ssid','2.4 GHz Wi-Fi 名称',''),('password','Wi-Fi 密码','*'),('city','所在城市','')]:
   row=ttk.Frame(f);row.pack(fill='x',pady=5);ttk.Label(row,text=label,width=22).pack(side='left');v=tk.StringVar();self.vars[key]=v;ttk.Entry(row,textvariable=v,show=show).pack(side='left',fill='x',expand=True)
  ports=[p.device for p in serial.tools.list_ports.comports() if p.vid==0x303a and p.pid==0x1001]
  if len(ports)==1:self.vars['port'].set(ports[0])
  self.search=ttk.Button(f,text='搜索城市坐标（Open-Meteo）',command=self.search_city);self.search.pack(anchor='e',pady=8)
  self.choice=ttk.Combobox(f,state='readonly');self.choice.pack(fill='x',pady=6)
  ttk.Label(f,text='中国城市自动使用 UTC+8；其他地区请填写对应 POSIX 时区。').pack(anchor='w')
  self.tz=tk.StringVar(value='CST-8');ttk.Entry(f,textvariable=self.tz).pack(fill='x',pady=6)
  self.auto_city=tk.BooleanVar(value=True)
  ttk.Checkbutton(f,text='自动根据设备公网 IP 获取城市天气（默认；无需填写城市）',variable=self.auto_city).pack(anchor='w',pady=8)
  ttk.Label(f,text='首次可由本机 USB 校准时间并写入 RTC；NTP 可用后自动接管。IP 定位不是 GPS。',wraplength=570).pack(anchor='w')
  ttk.Button(f,text='一键永久保存当前已连接 Wi-Fi',command=self.save_current_wifi).pack(fill='x',pady=8)
  self.submit=ttk.Button(f,text='连接 Wi-Fi 并保存配置',command=self.provision);self.submit.pack(fill='x',pady=12)
  self.status=tk.StringVar(value='未发送配置');ttk.Label(f,textvariable=self.status,wraplength=560).pack(anchor='w')
  ttk.Label(f,text='无线连接成功不等于已访问互联网；时间和天气需等待实际同步。',wraplength=560).pack(anchor='w',pady=8)
  self.root.after(100,self.poll)
 def run(self):self.root.mainloop()
 def poll(self):
  try:
   while True:
    kind,data=self.q.get_nowait()
    if kind=='cities':
     self.cities=data;self.choice['values']=[f"{c['name']} / {c.get('admin1','')} / {c.get('country','')}" for c in data]
     if data:self.choice.current(0)
     self.status.set('请选择正确城市后保存' if data else '未找到城市，请换个名称')
    if kind=='saved':
     self.status.set('当前已连接 Wi-Fi 已完成 NVS 写入与回读校验；断电重启自动重连，直到主动更换或清除。')
    if kind=='done':
     self.vars['password'].set('');self.status.set('设备已接受配置；自动 IP 城市与天气由板子后台查询。USB 首次校时来源明确，NTP 后续自动重试。')
     destination=Path(__file__).resolve().parents[1]/'evidence/provisioning-accepted.json'
     destination.parent.mkdir(parents=True,exist_ok=True)
     destination.write_text(json.dumps({'accepted_at':datetime.now().isoformat(timespec='seconds'),'city':data['city'],'scope':'commands accepted, not proof of persistence/connection'},ensure_ascii=False,indent=2),encoding='utf-8')
    if kind=='error':self.status.set(data);messagebox.showerror('配置未完成',data)
    self.busy=False;self.submit['state']='normal';self.search['state']='normal'
  except queue.Empty:pass
  self.root.after(100,self.poll)
 def start(self,fn):
  if self.busy:return
  self.busy=True;self.submit['state']='disabled';self.search['state']='disabled';threading.Thread(target=fn,daemon=True).start()
 def search_city(self):
  name=self.vars['city'].get().strip()
  if not name:messagebox.showwarning('城市','请先填写城市');return
  self.status.set('正在搜索城市…')
  def worker():
   try:
    url='https://geocoding-api.open-meteo.com/v1/search?'+urllib.parse.urlencode({'name':name,'count':8,'language':'zh','format':'json'})
    with urllib.request.urlopen(url,timeout=15) as r:doc=json.load(r)
    self.q.put(('cities',doc.get('results',[])))
   except Exception:self.q.put(('error','城市查询失败，请确认电脑能访问 Open-Meteo。'))
  self.start(worker)
 def provision(self):
  i=self.choice.current()
  auto=self.auto_city.get()
  if not auto and (i<0 or i>=len(self.cities)):messagebox.showwarning('城市','请先搜索并选择城市，或勾选自动IP');return
  port=self.vars['port'].get().strip();ssid=self.vars['ssid'].get();password=self.vars['password'].get();tz=self.tz.get().strip();city=None if auto else dict(self.cities[i])
  if not port or not 1<=len(ssid.encode())<=32 or len(password.encode())>63 or 0<len(password.encode())<8 or not tz:
   messagebox.showwarning('参数','请确认串口、SSID、密码长度和时区');return
  if city and city.get('country_code')=='CN':tz='CST-8'
  self.status.set('正在通过 USB 保存…')
  def worker():
   link=serial.Serial();link.port=port;link.baudrate=115200;link.timeout=.25;link.write_timeout=5;link.dtr=False;link.rts=False
   try:
    with link:
     time.sleep(2);link.reset_input_buffer();wait_ready(link)
     packets=[{'cmd':'time_usb','epoch':int(time.time())}]
     if city:packets.append({'cmd':'city','name':city['name'],'lat':city['latitude'],'lon':city['longitude'],'tz':tz})
     packets.extend([{'cmd':'location_auto','enabled':auto},{'cmd':'wifi','ssid':ssid,'password':password},{'cmd':'mode','value':'live'}])
     for payload in packets:
      send(link,payload)
      if 'password' in payload:payload['password']=''
      response(link)
    self.q.put(('done',{'city':'IP自动' if auto else city['name']}))
   except Exception:self.q.put(('error','设备未完成配置。检查串口是否占用、固件是否就绪后再试；密码未记录。'))
  self.start(worker)
 def save_current_wifi(self):
  port=self.vars['port'].get().strip()
  if not port:messagebox.showwarning('串口','请填写设备串口');return
  self.status.set('正在保存当前连接并等待设备 NVS 回读验证…')
  def worker():
   link=serial.Serial();link.port=port;link.baudrate=115200;link.timeout=.25;link.write_timeout=5;link.dtr=False;link.rts=False
   try:
    with link:
     ready=wait_ready(link)
     if not ready.get('wifi'):raise RuntimeError('not connected')
     send(link,{'cmd':'wifi_save'});response(link)
     deadline=time.monotonic()+35
     while time.monotonic()<deadline:
      state=wait_ready(link)
      if state.get('wifi_save_result')==0 and state.get('wifi_saved'):
       self.q.put(('saved',None));return
      time.sleep(.5)
     raise RuntimeError('save did not verify')
   except Exception:self.q.put(('error','未确认保存成功：请检查设备已连接 Wi-Fi、串口未占用，再重试。'))
  self.start(worker)
if __name__=='__main__':App().run()
