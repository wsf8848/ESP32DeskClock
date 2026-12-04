import sys,importlib.util
from pathlib import Path
if '--check' in sys.argv:
    assert importlib.util.find_spec('serial') and importlib.util.find_spec('PIL')
    import configure_clock
    print('ClockConfig launcher import/dependencies OK; no device configuration changed.')
else:
    from configure_clock import App
    App().run()
