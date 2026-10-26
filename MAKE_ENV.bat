cd /d C:\fs\firestorm-FPV

python -m venv .venv
call .venv\Scripts\activate.bat
python -m pip install -r requirements.txt

if not exist C:\fs\fs-build-variables git clone https://github.com/FirestormViewer/fs-build-variables.git C:\fs\fs-build-variables

setx AUTOBUILD_VSVER 180
setx AUTOBUILD_VARIABLES_FILE C:\fs\fs-build-variables\variables
