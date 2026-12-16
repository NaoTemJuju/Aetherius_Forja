@echo off
setlocal
set "ROOT=%~dp0"
if not defined CMAKE (
    set "CMAKE=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
)

echo [1/4] Testes Node.js (server)...
node --test "%ROOT%server\tests\forge-minigame.test.cjs" || exit /b 1

echo [2/4] Testes C++ nativos (ForgeSim)...
pushd "%ROOT%forge-src"
call build_tests\run_tests.bat || (popd & exit /b 1)
popd

if not defined AETHERIUS_EXTERN_DIR (
    echo [ERRO] Defina a variavel de ambiente AETHERIUS_EXTERN_DIR apontando para a pasta extern ^(CommonLibSSE-NG / imgui^).
    exit /b 1
)
if not defined AETHERIUS_PREFIX_DIR (
    echo [ERRO] Defina a variavel de ambiente AETHERIUS_PREFIX_DIR apontando para o prefixo vcpkg x64-windows.
    exit /b 1
)

echo [3/4] CMake Configure + Build Release (AetheriusForja.dll)...
"%CMAKE%" -S "%ROOT%forge-src" -B "%ROOT%forge-src\build" -G "Visual Studio 17 2022" -A x64 "-DAETHERIUS_EXTERN_DIR=%AETHERIUS_EXTERN_DIR%" "-DCMAKE_PREFIX_PATH=%AETHERIUS_PREFIX_DIR%" || exit /b 1
"%CMAKE%" --build "%ROOT%forge-src\build" --config Release --parallel || exit /b 1

echo [4/4] Copiando AetheriusForja.dll para Data\SKSE\Plugins\...
copy /Y "%ROOT%forge-src\build\Release\AetheriusForja.dll" "%ROOT%Data\SKSE\Plugins\AetheriusForja.dll" || exit /b 1

echo Concluido com sucesso!
endlocal
