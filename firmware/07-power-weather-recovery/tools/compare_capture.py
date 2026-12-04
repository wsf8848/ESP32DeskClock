"""Pixel comparison against the accepted native-size UI baseline."""
import argparse,json
from pathlib import Path
from PIL import Image,ImageChops,ImageEnhance

def compare(reference,capture,output):
    a=Image.open(reference).convert('RGB');b=Image.open(capture).convert('RGB')
    if a.size!=b.size:raise ValueError(f'geometry mismatch {a.size} != {b.size}; scaling is not allowed')
    diff=ImageChops.difference(a,b);pixels=list(diff.getdata());different=sum(max(p)>0 for p in pixels)
    result={'size':list(a.size),'different_pixels':different,'total_pixels':a.width*a.height,'max_channel_delta':max(max(p) for p in pixels),'exact_match':different==0}
    p=Path(output);p.parent.mkdir(parents=True,exist_ok=True);p.write_text(json.dumps(result,indent=2),encoding='utf-8');ImageEnhance.Brightness(diff).enhance(8).save(p.with_suffix('.diff.png'))
    print(json.dumps(result));return result
if __name__=='__main__':
    ap=argparse.ArgumentParser();ap.add_argument('reference');ap.add_argument('capture');ap.add_argument('--output',required=True);a=ap.parse_args()
    raise SystemExit(0 if compare(a.reference,a.capture,a.output)['exact_match'] else 1)
