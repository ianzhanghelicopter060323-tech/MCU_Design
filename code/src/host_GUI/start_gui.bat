@echo off
cd /d "%~dp0"
start "" pythonw "%~dp0telegraph_gui.py" %*
exit /b 0
