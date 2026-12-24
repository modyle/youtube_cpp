@echo off
setlocal
cd /d "%~dp0"
call env.cmd
set "ARCH=arm"
set "SUFFIX="
if /i "%~1"=="x86" (
  set "ARCH=x86"
  set "SUFFIX=.x86"
  set "PATH=%VC%\bin;%PATH%"
  set "LIB=%VC%\lib\store;%VC%\lib;%SDK%\lib\x86"
)
if not exist out\package-%ARCH%\Assets mkdir out\package-%ARCH%\Assets
copy /y Assets\*.png out\package-%ARCH%\Assets\ >nul
copy /y AppxManifest.xml out\package-%ARCH%\ >nul
if "%ARCH%"=="x86" powershell -NoProfile -Command "(Get-Content AppxManifest.xml -Encoding UTF8).Replace('Architecture=\"arm\"','Architecture=\"x86\"') | Set-Content out\package-x86\AppxManifest.xml -Encoding UTF8"
cl /D_WINRT_DLL /c Updates.cpp || exit /b 1
link /nologo /dll /appcontainer /machine:%ARCH% /subsystem:windows,6.03 /winmd /winmdfile:out\package-%ARCH%\TubeUpdates.winmd /out:out\package-%ARCH%\TubeUpdates.dll /implib:out\TubeUpdates.lib out\Updates.obj lib\TinyJson%SUFFIX%.lib WindowsPhoneCore.lib RuntimeObject.lib /nodefaultlib:kernel32.lib /nodefaultlib:ole32.lib || exit /b 1
cl /c Client.cpp || exit /b 1
link /nologo /appcontainer /machine:%ARCH% /subsystem:windows,6.03 /winmd /winmdfile:out\package-%ARCH%\Tube.winmd /out:out\package-%ARCH%\Tube.exe out\Client.obj lib\TinyJson%SUFFIX%.lib lib\PhonePlayer%SUFFIX%.lib PhoneAppModelHost.lib WindowsPhoneCore.lib RuntimeObject.lib /nodefaultlib:kernel32.lib /nodefaultlib:ole32.lib || exit /b 1
makeappx pack /o /d out\package-%ARCH% /p out\Tube.%ARCH%.appx || exit /b 1
if /i not "%~2"=="mobile10" goto :buildwp
set "PACK10="
for /d %%D in ("%ProgramFiles(x86)%\Windows Kits\10\bin\10.*") do if exist "%%D\x86\makeappx.exe" set "PACK10=%%D\x86\makeappx.exe"
if not defined PACK10 exit /b 1
copy /y Mobile10.xml out\package-%ARCH%\AppxManifest.xml >nul
if "%ARCH%"=="x86" powershell -NoProfile -Command "(Get-Content Mobile10.xml -Encoding UTF8).Replace('Architecture=\"arm\"','Architecture=\"x86\"') | Set-Content out\package-x86\AppxManifest.xml -Encoding UTF8"
"%PACK10%" pack /o /d out\package-%ARCH% /p out\Tube.Mobile10.%ARCH%.appx
if errorlevel 1 exit /b 1

:buildwp
if /i not "%ARCH%"=="x86" exit /b 0
set "CL="
"%ProgramFiles(x86)%\MSBuild\14.0\Bin\MSBuild.exe" Tube.vcxproj /t:Build /p:Configuration=Debug /p:Platform=Win32 /v:minimal || exit /b 1
powershell -NoProfile -Command "$p=Get-ChildItem 'AppPackages\Tube' -Recurse -Filter '*.appx' | Where-Object FullName -match '_Win32_Debug_Test' | Select-Object -First 1; if(-not $p){exit 1}; Copy-Item $p.FullName 'out\Tube.x86.appx' -Force" || exit /b 1
