@echo off
setlocal
cd /d "%~dp0" || exit /b 1
set "repo=AlexWintersky/WInterTranslate"
set "tag=v1.0.0"
set "files=.gitignore README.md BUILD.md assets/painel.png assets/fonte.png assets/efeitos.png assets/ritmo.png assets/WinterTranslate.ico assets/speech-filter.onnx audio.hpp captions.hpp common.hpp hardware.hpp inference.cpp main.cpp models.hpp overlay.hpp product.rc routing.hpp studio.hpp translate.hpp voice.hpp winml.hpp worker.hpp build.cmd package.cmd upload.bat notices/LEIA-ME.txt notices/Whisper-LICENSE.txt notices/Silero-LICENSE.txt tools/convert.hpp tools/export_whisper.py tools/graphs.py tools/model_install.hpp tools/package.py tools/setup.cpp tools/test_captions.cpp tools/test_voice.cpp tools/voice_graph.py"
git status --short || goto fail
for %%F in (%files%) do if not exist "%%F" (
  echo Arquivo ausente: %%F
  goto fail
)
echo Destino: https://github.com/%repo% - main
echo Somente estes arquivos entram no commit:
echo %files%
choice /C SN /N /M "Criar commit e enviar o projeto ao GitHub? [S/N] "
if not "%errorlevel%"=="1" exit /b 0
git add -- %files% || goto fail
git diff --cached --quiet -- %files%
if errorlevel 1 (
  git commit --only -m "WinterTranslate desktop, speech filtering and Windows installer" -- %files% || goto fail
)
git push "https://github.com/%repo%.git" HEAD:refs/heads/main || goto fail
echo Codigo publicado.
if not exist "dist\WinterTranslate-Setup-x64.exe" goto missing
if not exist "dist\SHA256SUMS.txt" goto missing
powershell.exe -NoProfile -Command "$ErrorActionPreference='Stop'; $sha=(Get-FileHash -Algorithm SHA256 -LiteralPath 'dist\WinterTranslate-Setup-x64.exe').Hash; if ($sha -ne ((Get-Content -LiteralPath 'dist\SHA256SUMS.txt' -Raw) -split '\s+')[0]) {exit 1}" || goto fail
choice /C SN /N /M "Publicar tambem o instalador em Releases (%tag%)? [S/N] "
if not "%errorlevel%"=="1" exit /b 0
where gh.exe >nul 2>&1 || goto browser
gh auth status >nul 2>&1 || goto browser
for /f "delims=" %%H in ('git rev-parse HEAD') do set "sha=%%H"
gh release create "%tag%" "dist\WinterTranslate-Setup-x64.exe" "dist\SHA256SUMS.txt" --repo "%repo%" --target "%sha%" --title "WinterTranslate %tag%" --notes "Windows x64. Selecione o modelo do Whisper na instalacao. Para instalar offline, coloque o .pt oficial junto ao instalador. Consulte o README para compatibilidade e limites." --latest || goto fail
echo Release publicada.
pause
exit /b 0
:browser
echo Na pagina do GitHub, escolha a tag %tag%, anexe os dois arquivos da pasta dist e publique a release.
start "" "https://github.com/%repo%/releases/new?tag=%tag%"
start "" "%~dp0dist"
pause
exit /b 0
:missing
echo Execute package.cmd antes de publicar o instalador.
pause
exit /b 1
:fail
echo Confira os erros acima. Nenhum push forcado foi usado.
pause
exit /b 1
