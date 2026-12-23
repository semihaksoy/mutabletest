@echo off
setlocal
cd /d "%~dp0.."

set "PY_EXE=Pipeline\.venv\Scripts\python.exe"
if not exist "%PY_EXE%" set "PY_EXE=python"

"%PY_EXE%" "Pipeline\scripts\backup_to_gdrive.py" %*
set "RC=%ERRORLEVEL%"

if "%~1"=="" pause
exit /b %RC%
