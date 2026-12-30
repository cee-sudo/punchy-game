#!/bin/sh
# Makes build/launcher/Third Strike.exe with the C# compiler that is part of Windows. From the clone's top folder
mkdir -p build/launcher
# Velopack (new versions: Update.cs) and what it needs, from nuget.org, as they were when this was written
get() { # NAME VERSION SHA256 FILE
  [ -f "build/launcher/$(basename "$4")" ] && return
  curl -sSfL "https://api.nuget.org/v3-flatcontainer/$1/$2/$1.$2.nupkg" -o "build/launcher/$1.zip" && echo "$3  build/launcher/$1.zip" | sha256sum -c --quiet || { echo "NOT built: $1 is not what it should be"; exit 1; }
  python -c "import sys, zipfile; sys.stdout.buffer.write(zipfile.ZipFile(sys.argv[1]).read(sys.argv[2]))" "build/launcher/$1.zip" "$4" > "build/launcher/$(basename "$4")"
}
get velopack 1.2.161 d57275692b299751a12ee3e18283b5f7fe3e55339f96b1623345da095dc484ed lib/net472/Velopack.dll
get newtonsoft.json 13.0.4 f09081d457405baf35a973fa0c50d6bf272ed683f2568c5a620a49da952f6529 lib/net45/Newtonsoft.Json.dll
N=/c/Windows/Microsoft.NET/Framework64/v4.0.30319
MSYS2_ARG_CONV_EXCL='*' $N/csc.exe /nologo /optimize+ /target:winexe '/out:build\launcher\Third Strike.exe' '/win32icon:assets\icon\icon.ico' \
  "/lib:C:\\Windows\\Microsoft.NET\\Framework64\\v4.0.30319\\WPF" /r:PresentationFramework.dll /r:PresentationCore.dll /r:WindowsBase.dll /r:System.Xaml.dll /r:System.Drawing.dll '/r:build\launcher\Velopack.dll' 'solo_launcher\Launcher.cs' 'solo_launcher\View.cs' 'solo_launcher\Feel.cs' 'solo_launcher\Old.cs' 'solo_launcher\Update.cs'
