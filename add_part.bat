@echo off
REM Usage: add_part.bat C123456 [--digikey XXX-ND --qty 4 --desc "Description"]
cd /d "%~dp0"
python scripts\add_part.py %*
python scripts\install_kicad.py
pause
