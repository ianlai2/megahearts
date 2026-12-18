@echo off
rem Usage (from the project root): work\visrender\build.cmd [builddir]   default builddir work\b-vis
set BD=%1
if "%BD%"=="" set BD=work/b-vis
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=x64 > nul
cmake -S work/visrender -B %BD% -G Ninja -DCMAKE_BUILD_TYPE=Release -DJUCE_DIR="%JUCE_DIR%" > %BD%-config.log 2>&1
if errorlevel 1 exit /b 1
cmake --build %BD% --target visrender statetest -j 10 > %BD%-build.log 2>&1
