@echo off
rem =====================================================================
rem  PLAY.bat - double-click to play.
rem  Finds DOSBox, connects this folder as drive C: and runs MARIO.COM.
rem =====================================================================
set "DB="
if exist "C:\Program Files (x86)\DOSBox-0.74-3\DOSBox.exe" set "DB=C:\Program Files (x86)\DOSBox-0.74-3\DOSBox.exe"
if not defined DB if exist "C:\Program Files (x86)\DOSBox-0.74\DOSBox.exe" set "DB=C:\Program Files (x86)\DOSBox-0.74\DOSBox.exe"
if not defined DB if exist "C:\Program Files\DOSBox-0.74-3\DOSBox.exe" set "DB=C:\Program Files\DOSBox-0.74-3\DOSBox.exe"
if not defined DB if exist "C:\Program Files\DOSBox-0.74\DOSBox.exe" set "DB=C:\Program Files\DOSBox-0.74\DOSBox.exe"
if not defined DB goto nodosbox
start "" "%DB%" -noconsole -conf "%~dp0mario.conf" -c "mount c %~sdp0." -c "c:" -c "MARIO.COM"
goto end
:nodosbox
echo DOSBox was not found. Install DOSBox 0.74-3 from dosbox.com and try again.
pause
:end
