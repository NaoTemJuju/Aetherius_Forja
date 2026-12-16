@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /std:c++20 /O2 /EHsc /W3 /utf-8 /Fo:build_tests\ tests\aetherius_forge_test.cpp src\sim\ForgeSim.cpp /Fe:build_tests\aetherius_forge_test.exe || exit /b 1
build_tests\aetherius_forge_test.exe || exit /b 1
