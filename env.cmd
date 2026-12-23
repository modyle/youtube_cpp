@echo off
set "VC=%ProgramFiles(x86)%\Microsoft Visual Studio 12.0\VC"
set "SDK=%ProgramFiles(x86)%\Windows Phone Kits\8.1"
set "PATH=%VC%\bin\x86_arm;%VC%\bin;%VC%\..\Common7\IDE;%ProgramFiles(x86)%\Windows Kits\8.1\bin\x86;%PATH%"
set "INCLUDE=%VC%\include;%SDK%\Include;%SDK%\Include\minwin;%SDK%\Include\mincore;%ProgramFiles(x86)%\Windows Kits\8.1\Include\shared;%SDK%\Include\WinRT;lib"
set "LIB=%VC%\lib\store\arm;%VC%\lib\arm;%SDK%\lib\arm"
set "CL=/nologo /O1 /MD /EHsc /DWINAPI_FAMILY=WINAPI_FAMILY_PHONE_APP /ZW /AI"%SDK%\References\CommonConfiguration\Neutral" /AI"%ProgramFiles(x86)%\Microsoft SDKs\WindowsPhoneApp\v8.1\ExtensionSDKs\Microsoft.VCLibs\12.0\References\CommonConfiguration\neutral" /Foout\"

