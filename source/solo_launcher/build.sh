#!/bin/sh
# Makes build/launcher/Third Strike.exe with the C# compiler that is part of Windows. From the clone's top folder
mkdir -p build/launcher
N=/c/Windows/Microsoft.NET/Framework64/v4.0.30319
MSYS2_ARG_CONV_EXCL='*' $N/csc.exe /nologo /optimize+ /target:winexe '/out:build\launcher\Third Strike.exe' '/win32icon:assets\icon\icon.ico' \
  "/lib:C:\\Windows\\Microsoft.NET\\Framework64\\v4.0.30319\\WPF" /r:PresentationFramework.dll /r:PresentationCore.dll /r:WindowsBase.dll /r:System.Xaml.dll /r:System.Web.Extensions.dll 'solo_launcher\Launcher.cs' 'solo_launcher\Update.cs'
