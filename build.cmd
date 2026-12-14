@echo off
setlocal
cd /d "%~dp0"
set "OUT=build\public"
set "FLAGS=/DWT_PUBLIC /MT"
if /i "%~1"=="cuda" (
  set "OUT=."
  set "FLAGS=/MD"
  if not defined TORCH_ROOT (echo Set TORCH_ROOT to the CUDA LibTorch folder. & exit /b 1)
)
if not exist "%OUT%" mkdir "%OUT%"
call "%ProgramFiles%\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 >nul || exit /b 1
if not exist build mkdir build
if /i "%~1"=="cuda" cl %FLAGS% /nologo /utf-8 /std:c++17 /EHsc /O2 /bigobj /LD inference.cpp /Fo:build\inference.obj /I"%TORCH_ROOT%\include" /I"%TORCH_ROOT%\include\torch\csrc\api\include" /link /OUT:"%OUT%\WinterSpeech.dll" /IMPLIB:build\WinterSpeech.lib /LIBPATH:"%TORCH_ROOT%\lib" torch.lib torch_cpu.lib c10.lib torch_cuda.lib c10_cuda.lib /INCLUDE:?warp_size@cuda@at@@YAHXZ || exit /b 1
rc /nologo /fobuild\product.res product.rc || exit /b 1
cl %FLAGS% /nologo /utf-8 /std:c++17 /EHsc /O2 /DUNICODE /D_UNICODE main.cpp /Fo:build\main.obj /link build\product.res /MANIFEST:EMBED /SUBSYSTEM:WINDOWS /OUT:"%OUT%\WinterTranslate.exe" user32.lib shell32.lib ole32.lib uuid.lib gdiplus.lib gdi32.lib comctl32.lib comdlg32.lib windowsapp.lib winhttp.lib ws2_32.lib dwmapi.lib

