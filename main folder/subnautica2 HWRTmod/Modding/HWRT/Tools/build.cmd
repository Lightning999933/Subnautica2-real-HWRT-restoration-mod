@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
cd /d "%~dp0"
cl /nologo /LD /O2 /EHsc /I. CityHash.cpp hash_export.cpp /link /OUT:ShaderHash.dll
if errorlevel 1 exit /b 1
cl /nologo /O2 /EHsc /MT HWRTLauncher.cpp /link /OUT:HWRTLauncher.exe
if errorlevel 1 exit /b 1
cl /nologo /O2 /EHsc /MT /I"C:\Program Files\Microsoft Visual Studio\2022\Community\DIA SDK\include" PdbLayout.cpp ole32.lib oleaut32.lib /link /OUT:PdbLayout.exe
