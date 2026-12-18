@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=x64 > nul
cl /nologo /O2 /EHsc /std:c++17 /MD /DNDEBUG /DJUCE_WEB_BROWSER=0 /DJUCE_USE_CURL=0 /DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 /I "%JUCE_DIR%/modules" /I outputs/Source work/rack_test.cpp /Fowork/rack_test.obj /Fework/rack_test.exe work/b/Core.lib /link user32.lib gdi32.lib shell32.lib advapi32.lib ole32.lib oleaut32.lib uuid.lib comdlg32.lib winmm.lib version.lib shlwapi.lib
if errorlevel 1 exit /b 1
work\rack_test.exe
