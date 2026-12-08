@echo off
REM Usage: add_part.bat C2286 [--digikey 296-NE555P-ND --qty 4 --desc "NE555P"]
cd /d "%~dp0"
python scripts\add_part.py %*
python scripts\install_kicad.py
pause
