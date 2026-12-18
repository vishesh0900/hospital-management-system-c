@echo off
REM Windows build script (needs MinGW-w64 gcc on PATH)
where gcc >nul 2>nul
if errorlevel 1 (
  echo ERROR: gcc not found. Install MinGW-w64 / MSYS2 and add it to PATH. See README.md
  exit /b 1
)
if not exist build mkdir build
if not exist build\sqlite3.o (
  echo Compiling SQLite once - this takes about 30-60 seconds...
  gcc -O2 -DSQLITE_THREADSAFE=0 -DSQLITE_OMIT_LOAD_EXTENSION -c src\sqlite3.c -o build\sqlite3.o || exit /b 1
)
gcc -g -Wall -Wextra -O1 src\main.c build\sqlite3.o -o hospital.exe || exit /b 1
echo Build OK: hospital.exe
