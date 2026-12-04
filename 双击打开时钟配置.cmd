@echo off
setlocal
set "PYTHONUTF8=1"
set "SCRIPT=%~dp0ClockConfig\launch.py"
if not exist "%SCRIPT%" (
 echo ERROR: ClockConfig\launch.py is missing.
 pause
 exit /b 2
)
set "PYTHON=%LOCALAPPDATA%\Programs\Python\Python312\python.exe"
if exist "%PYTHON%" goto run
where python >nul 2>nul
if errorlevel 1 (
 echo ERROR: Python is not installed. Please ask Codex to repair the launcher.
 pause
 exit /b 3
)
set "PYTHON=python"
:run
"%PYTHON%" "%SCRIPT%" %*
if errorlevel 1 (
 echo ERROR: Clock configuration tool could not start.
 pause
 exit /b 1
)
endlocal
