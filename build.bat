@echo off
rem YukasuBuildLooker derleme betiği (MinGW-w64 g++ gerekir)
cd /d "%~dp0"
if not exist src\icon.ico python tools\make_icon.py src\icon.ico
windres src\app.rc -O coff -o src\app.res || exit /b 1
g++ -std=c++17 -O3 -s -static -mwindows -municode ^
  src\main.cpp src\loaders.cpp src\blocks.cpp src\resources.cpp src\scene.cpp src\gfx.cpp src\keys.cpp src\download.cpp src\update.cpp src\app.res ^
  -o YukasuBuildLooker.exe -lopengl32 -lglu32 -lgdi32 -lcomdlg32 -lshell32 -lwinhttp -lbcrypt || exit /b 1
echo Derleme tamam: YukasuBuildLooker.exe
