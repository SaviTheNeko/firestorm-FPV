cd /d C:\fs\firestorm-FPV
call .venv\Scripts\activate.bat
autobuild configure -A 64 -c ReleaseFS_open -- --package --chan FPV -DLL_TESTS:BOOL=FALSE
