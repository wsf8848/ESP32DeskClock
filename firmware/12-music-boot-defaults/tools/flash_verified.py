"""Flash only bootloader/partition/app after validating full backup and exact connected device."""
import argparse,hashlib,json,subprocess,sys,shutil
from pathlib import Path
import serial.tools.list_ports
ROOT=Path(__file__).resolve().parents[1]
ESPPY=Path('D:/Espressif/tools/python_env/idf5.5_py3.12_env/Scripts/python.exe')
BUILD=Path('D:/Espressif/build/bee-clock-28-musicdefaults')
BACKUP=Path('D:/Espressif/backups/bee-clock-28-20261015')
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def main():
 ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--port',default='COM28');a=ap.parse_args()
 ports=[p for p in serial.tools.list_ports.comports() if p.device.upper()==a.port.upper()]
 if len(ports)!=1 or ports[0].vid!=0x303a or ports[0].pid!=0x1001 or (ports[0].serial_number or '').replace(':','').lower()!='a0f262e4a7cc':raise RuntimeError('unexpected device; no flash attempted')
 meta=json.loads((BACKUP/'backup-manifest.json').read_text(encoding='utf-8'));full=BACKUP/'before-clock-full-16MB.bin'
 if full.stat().st_size!=0x1000000 or sha(full)!=meta['sha256']:raise RuntimeError('full backup missing/corrupt; no flash attempted')
 images=[('0x0',BUILD/'bootloader/bootloader.bin'),('0x8000',BUILD/'partition_table/partition-table.bin'),('0x10000',BUILD/'bee_desktop_clock.bin')]
 # Freeze each input before planning/sending so a concurrent build cannot change the transmitted image.
 frozen=ROOT/'evidence/flash-inputs';frozen.mkdir(parents=True,exist_ok=True)
 snapshots=[]
 for offset,image in images:
  target=frozen/image.name;shutil.copy2(image,target);snapshots.append((offset,target))
 images=snapshots
 report={'port':a.port,'serial':ports[0].serial_number,'backup_sha256':meta['sha256'],'images':[{'offset':o,'size':p.stat().st_size,'sha256':sha(p)} for o,p in images],'preserved':['NVS 0x9000..0xe000','OTA metadata 0xe000..0x10000'],'full_chip_erase':False}
 (ROOT/'evidence/flash-plan.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
 command=[str(ESPPY),'-u','-m','esptool','--chip','esp32s3','--port',a.port,'--baud','460800','--before','default_reset','--after','hard_reset','write_flash','--flash_mode','dio','--flash_freq','80m','--flash_size','16MB']
 for o,p in images:command.extend([o,str(p)])
 subprocess.run([sys.executable,str(ROOT/'tools/run_logged.py'),'--log',str(ROOT/'evidence/flash-live.log'),'--',*command],check=True)
if __name__=='__main__':main()
