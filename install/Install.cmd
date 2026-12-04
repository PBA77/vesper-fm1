@echo off
setlocal
cd /d "%~dp0"
where py >nul 2>nul
if errorlevel 1 (
    python -m venv .venv
) else (
    py -3 -m venv .venv
)
if errorlevel 1 goto failed
.venv\Scripts\python.exe -m pip install -r requirements.txt
if errorlevel 1 goto failed
.venv\Scripts\python.exe fm1_install.py vesper-0.9.fwsc
if errorlevel 1 goto failed
pause
exit /b 0
:failed
echo Setup or installation did not finish. See the message above and INSTALL.md.
pause
exit /b 1
