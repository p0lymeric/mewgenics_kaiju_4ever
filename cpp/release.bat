@echo off

git status --porcelain | findstr . && set DIRTY=1 || set DIRTY=0
if %DIRTY% equ 1 (
pause
exit
)

set /p TAGVERSION="Version: "

git checkout --detach

git reset --hard
git clean -fdx :/

cmake -S . -B build -A x64

pushd build
cmake --build . --config RelWithDebInfo --parallel
cmake --install . --config RelWithDebInfo --prefix=..\..\
popd

rmdir build\ /s /q

git add -f ..\*.dll
git add -f ..\*.pdb

for /f "delims=" %%i in ('git show -s --format^="'%%s' (%%h)" HEAD') do set COMMITLINE=%%i

git commit -m "Build %COMMITLINE%"

git tag -a "v%TAGVERSION%" -m "%TAGVERSION% release"

rem git archive will not normalize the slashes given to it for the --prefix argument, even if they violate ZIP file format specification.
rem Use forward slashes (/) for --prefix.

git -C ..\ archive --prefix=kaiju_4ever/ -o kaiju_4ever-%TAGVERSION%.zip HEAD

pause
