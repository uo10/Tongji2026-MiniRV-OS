@echo off
setlocal
set "stderr_file=%TEMP%\minirv-wsl-%RANDOM%-%RANDOM%.err"
wsl.exe -e riscv64-unknown-elf-readelf %* 2>"%stderr_file%"
set "exit_code=%ERRORLEVEL%"
if not "%exit_code%"=="0" type "%stderr_file%" 1>&2
del /q "%stderr_file%" >nul 2>nul
exit /b %exit_code%
