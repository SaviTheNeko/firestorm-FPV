cd /d c:\fs\firestorm-FPV

python -m venv .venv
call .venv\Scripts\activate.bat
python -m pip install -r requirements.txt

git clone https://github.com/FirestormViewer/fs-build-variables.git c:\fs\fs-build-variables

set AUTOBUILD_VSVER=180
set AUTOBUILD_VARIABLES_FILE=c:\fs-build-variables\variables
