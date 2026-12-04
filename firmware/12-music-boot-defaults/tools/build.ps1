$ErrorActionPreference='Stop'
$env:PYTHONUTF8='1'
python (Join-Path $PSScriptRoot 'stage_build.py')
if ($LASTEXITCODE -ne 0) { throw 'ASCII staging failed' }
. 'D:\Espressif\frameworks\esp-idf-v5.5.5\export.ps1'
$env:IDF_CCACHE_ENABLE='0'
Push-Location 'D:\Espressif\build_sources\bee-clock-28-musicdefaults'
try {
  idf.py --no-ccache -B 'D:\Espressif\build\bee-clock-28-musicdefaults' build
  if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
} finally { Pop-Location }
