@echo off
rem Configure and build all ten plugins. Run from the repository root.
rem Set JUCE_DIR to your JUCE 9.0.4 folder first, for example: set JUCE_DIR=C:/dev/JUCE-9.0.4
if "%JUCE_DIR%"=="" (
  echo Set JUCE_DIR to the JUCE 9.0.4 folder first.
  exit /b 1
)
where cl >nul 2>nul || call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=x64 > nul
cmake -S source -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DJUCE_DIR="%JUCE_DIR%"
if errorlevel 1 exit /b 1
cmake --build build -j 8 %*
