"""Regression guard: Wi-Fi event callback must stay small; actual scan behavior tested on board separately."""
from pathlib import Path
r=Path(__file__).resolve().parents[1]
s=(r/'main/clock_network.c').read_text(encoding='utf-8')
callback=s.split('static void wifi_event(',1)[1].split('static void wifi_init_once',1)[0]
assert 'clock_portal_scan_done()' not in callback
assert 'scan_completed=' in callback
assert 'wifi_ap_record_t' not in callback
assert 'if(scan_reserved&&scan_requested)' in s
assert 'pdMS_TO_TICKS(15000)' in s
p=(r/'main/clock_portal.c').read_text(encoding='utf-8')
assert 'strcpy(view.key,"12345678")' in p
assert 'esp_wifi_scan_start' not in p
html=(r/'main/portal.html').read_text(encoding='utf-8')
assert 's.scan_generation!==scanGeneration' in html and 'let selected=' in html
print('PASS: small event callback, worker scan reservation, fixed requested password, web selection-preserving update. Source guard only, not device proof.')
