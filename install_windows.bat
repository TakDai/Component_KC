@echo off
chcp 65001 >nul
REM Installe Python si besoin, puis easyeda2kicad, puis les bibliotheques Component_KC dans KiCad.
cd /d "%~dp0"
where python >nul 2>nul && python --version >nul 2>nul
if errorlevel 1 (
  echo Installation de Python via winget...
  winget install -e --id Python.Python.3.12 --accept-source-agreements --accept-package-agreements
  set "PATH=%LOCALAPPDATA%\Programs\Python\Python312;%LOCALAPPDATA%\Programs\Python\Python312\Scripts;%PATH%"
)
python --version || (echo Python introuvable. Installez-le depuis https://www.python.org ^(cocher "Add to PATH"^) & pause & exit /b 1)
python -m pip install --upgrade easyeda2kicad
python scripts\install_kicad.py
echo.
echo Termine. Pour ajouter un composant : add_part.bat C123456
pause
