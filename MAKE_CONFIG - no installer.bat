cd /d C:\fs\firestorm-FPV
call .venv\Scripts\activate.bat
autobuild configure -A 64 -c ReleaseFS_open -- --no-package --chan MyBuild -DLL_TESTS:BOOL=FALSE
