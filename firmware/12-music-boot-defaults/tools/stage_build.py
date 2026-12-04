"""Disposable ASCII build mirror; workspace remains the only source of truth."""
from pathlib import Path
import shutil, hashlib, json
root=Path(__file__).resolve().parents[1]
stage=Path('D:/Espressif/build_sources/bee-clock-28-musicdefaults')
stage.mkdir(parents=True,exist_ok=True)
for name in ['main','components']:
    shutil.copytree(root/name,stage/name,dirs_exist_ok=True,ignore=shutil.ignore_patterns('__pycache__'))
for name in ['CMakeLists.txt','partitions.csv','sdkconfig.defaults']:
    shutil.copy2(root/name,stage/name)
# Do not copy a generated sdkconfig from a different target or build tree.
hashes={str(f.relative_to(root)):hashlib.sha256(f.read_bytes()).hexdigest() for f in (root/'main').glob('*') if f.is_file()}
(stage/'source_manifest.json').write_text(json.dumps({'canonical_source':str(root),'files':hashes},indent=2),encoding='utf-8')
print(stage)
