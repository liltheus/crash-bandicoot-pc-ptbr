@echo off
setlocal
set "GAMEDIR=%~dp0"
if "%GAMEDIR:~-1%"=="\" set "GAMEDIR=%GAMEDIR:~0,-1%"

powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$desk = [Environment]::GetFolderPath('Desktop');" ^
  "$ws = New-Object -ComObject WScript.Shell;" ^
  "$lnk = $ws.CreateShortcut((Join-Path $desk 'Crash Bandicoot PT-BR.lnk'));" ^
  "$lnk.TargetPath = Join-Path '%GAMEDIR%' 'CrashBandicoot_PTBR.exe';" ^
  "$lnk.WorkingDirectory = '%GAMEDIR%';" ^
  "$lnk.IconLocation = (Join-Path '%GAMEDIR%' 'CrashBandicoot_PTBR.exe') + ',0';" ^
  "$lnk.Description = 'Crash Bandicoot - Port Nativo PC (PT-BR)';" ^
  "$lnk.Save();"

echo.
echo Atalho "Crash Bandicoot PT-BR" criado na Area de Trabalho!
echo Bom jogo!
echo.
pause
