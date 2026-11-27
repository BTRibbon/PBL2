@echo off
cd /d "%~dp0"
if exist "C:\Program Files\Graphviz\bin" set "PATH=%PATH%;C:\Program Files\Graphviz\bin"
echo Dang cap nhat so do va tai lieu Doxygen...
doxygen Doxyfile
echo Hoan tat!
pause
