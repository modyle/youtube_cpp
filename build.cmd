@echo off
setlocal
cd /d "%~dp0"
call env.cmd
if not exist out\package\Assets mkdir out\package\Assets
copy /y Assets\*.png out\package\Assets\ >nul
copy /y AppxManifest.xml out\package\ >nul
cl /D_WINRT_DLL /c Updates.cpp || exit /b 1
link /nologo /dll /appcontainer /machine:arm /subsystem:windows,6.03 /winmd /winmdfile:out\package\TubeUpdates.winmd /out:out\package\TubeUpdates.dll /implib:out\TubeUpdates.lib out\Updates.obj lib\TinyJson.lib WindowsPhoneCore.lib RuntimeObject.lib /nodefaultlib:kernel32.lib /nodefaultlib:ole32.lib || exit /b 1
cl /c Client.cpp || exit /b 1
link /nologo /appcontainer /machine:arm /subsystem:windows,6.03 /winmd:no /out:out\package\Tube.exe out\Client.obj lib\TinyJson.lib lib\PhonePlayer.lib WindowsPhoneCore.lib RuntimeObject.lib /nodefaultlib:kernel32.lib /nodefaultlib:ole32.lib || exit /b 1
makeappx pack /o /d out\package /p out\Tube.arm.appx
