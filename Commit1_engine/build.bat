@echo off
rem Build MARIO.COM with Windows NASM 2.x (run this from Windows, not inside DOSBox)
set NASM=nasm
if exist "%USERPROFILE%\Downloads\nasm-2.16.03-win64\nasm-2.16.03\nasm.exe" set NASM="%USERPROFILE%\Downloads\nasm-2.16.03-win64\nasm-2.16.03\nasm.exe"
%NASM% -f bin mario.asm -o MARIO.COM
if errorlevel 1 goto failed
echo MARIO.COM built. Now run it in DOSBox.
goto end
:failed
echo Build failed.
:end
pause
