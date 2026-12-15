@echo off
setlocal
title Murim Pipeline Hub (http://127.0.0.1:8787)
cd /d "%~dp0.."

powershell -NoProfile -Command "$c = New-Object System.Net.Sockets.TcpClient; try { $c.Connect('127.0.0.1', 8787); $c.Close(); exit 0 } catch { exit 1 }"
if %errorlevel%==0 (
  echo Murim Pipeline Hub is already running — opening browser...
  start "" "http://127.0.0.1:8787"
  exit /b 0
)

echo Starting Murim Character Forge Pipeline Hub on http://127.0.0.1:8787 ...
start "" /b powershell -NoProfile -WindowStyle Hidden -Command "for ($i=0; $i -lt 40; $i++) { try { $r = Invoke-WebRequest -UseBasicParsing -Uri 'http://127.0.0.1:8787/api/config' -TimeoutSec 1; if ($r.StatusCode -eq 200) { Start-Process 'http://127.0.0.1:8787'; break } } catch {}; Start-Sleep -Milliseconds 300 }"
"Pipeline\.venv\Scripts\python.exe" -m uvicorn Pipeline.hub.server.app:app --host 127.0.0.1 --port 8787
endlocal
