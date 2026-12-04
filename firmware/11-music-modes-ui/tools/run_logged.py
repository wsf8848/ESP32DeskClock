"""Run a tool while persisting raw progress continuously; does not infer stalls from line buffering."""
import argparse,subprocess,sys,time
from pathlib import Path
ap=argparse.ArgumentParser();ap.add_argument('--log',required=True);ap.add_argument('command',nargs=argparse.REMAINDER);a=ap.parse_args()
if a.command and a.command[0]=='--':a.command=a.command[1:]
p=Path(a.log);p.parent.mkdir(parents=True,exist_ok=True)
with p.open('wb',buffering=0) as log:
 proc=subprocess.Popen(a.command,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
 while True:
  data=proc.stdout.read1(4096)
  if not data:break
  log.write(data)
  # stdout only summarizes complete messages to keep frequent terminal updates readable.
  if b'\n' in data:sys.stdout.buffer.write(data.replace(b'\b',b''));sys.stdout.buffer.flush()
 code=proc.wait()
print('Process exit:',code);raise SystemExit(code)
