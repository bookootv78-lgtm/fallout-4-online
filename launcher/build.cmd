@echo off
rem Builds Fallout 4 Online.exe with the C# compiler that comes with Windows (.NET Framework 4.8): nothing to install.
"%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /optimize+ /win32icon:"%~dp0Fallout4Online.ico" /out:"%~dp0Fallout 4 Online.exe" /r:System.Windows.Forms.dll /r:System.Drawing.dll /r:System.IO.Compression.dll /r:System.IO.Compression.FileSystem.dll "%~dp0Launcher.cs" "%~dp0Updater.cs" "%~dp0Splash.cs" "%~dp0Logo.cs"
