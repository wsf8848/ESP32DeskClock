"""Local interactive provisioning; password stays in RAM and device NVS, not CLI args/logs."""
import json,queue,threading,time,urllib.request,urllib.parse,tkinter as tk
from pathlib import Path
from datetime import datetime
from tkinter import ttk,messagebox
import serial,serial.tools.list_ports
from device_control import send,response,wait_ready
class App:
 def __init__(self):
  self.root=tk.Tk();self.root.title('桌面时钟配置工具 · 网络 / 时间 / 天气');self.root.geometry('720x880');self.root.minsize(660,820);self.q=queue.Queue();self.cities=[];self.busy=False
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
  ttk.Label(f,text='连接 Wi-Fi 不会自动注入电脑时间；需要时请单独点击校时按钮。IP 定位不是 GPS。',wraplength=570).pack(anchor='w')
  ttk.Button(f,text='一键永久保存当前已连接 Wi-Fi',command=self.save_current_wifi).pack(fill='x',pady=8)
  ttk.Button(f,text='仅校准当前时间并写入 RTC（不修改 Wi-Fi）',command=self.sync_time_only).pack(fill='x',pady=6)
  ttk.Button(f,text='检查设备连接、时间和天气状态',command=self.check_status).pack(fill='x',pady=6)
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
    if kind=='info':self.status.set(data)
    if kind=='saved':
     self.status.set('当前已连接 Wi-Fi 已完成 NVS 写入与回读校验；断电重启自动重连，直到主动更换或清除。')
    if kind=='done':
     self.vars['password'].set('');self.status.set('设备已接受配置，未注入电脑时间；是否自动校时、取得 IP 城市与天气须检查设备真实状态。')
     destination=Path(__file__).resolve().parent/'state/provisioning-accepted.json'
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
     # 配网不暗中注入电脑时间，避免掩盖设备自主恢复故障。
     packets=[]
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
 def sync_time_only(self):
  self.run_device_operation('time')
 def check_status(self):
  self.run_device_operation('status')
 def run_device_operation(self,action):
  port=self.vars['port'].get().strip()
  if not port:messagebox.showwarning('串口','请填写设备串口');return
  def worker():
   link=serial.Serial();link.port=port;link.baudrate=115200;link.timeout=.25;link.write_timeout=5;link.dtr=False;link.rts=False
   try:
    with link:
     state=wait_ready(link)
     if action=='time':
      send(link,{'cmd':'time_usb','epoch':int(time.time())});response(link);time.sleep(2);state=wait_ready(link)
      if not state.get('time_valid') or abs(state['epoch']-time.time())>10:raise RuntimeError('time not confirmed')
     text='设备 '+str(state.get('version',''))+' | Wi-Fi '+('已关联（不代表外网可用）' if state.get('wifi') else '离线')+' | 时间 '+(str(state.get('time_source','未知')) if state.get('time_valid') else '无效/未同步')+' | RTC '+('失时/振荡停止标志' if state.get('rtc',{}).get('oscillator_stop') else '请结合时间状态确认')+' | 城市 '+str(state.get('city','未知'))+'（'+str(state.get('location_source','未知'))+'） | 天气 '+('真实模式数据已取得' if state.get('mode')==0 and state.get('weather_valid') else '尚未取得（演示不计）')
     self.q.put(('info',text))
   except Exception:self.q.put(('error','设备操作未完成，请检查板子USB连接和串口是否被占用；无需重输密码。'))
  self.start(worker)
if __name__=='__main__':App().run()
