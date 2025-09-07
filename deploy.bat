@echo off
echo ===================================================================
echo ===      AUTOMATIC DEPLOYMENT SCRIPT (using Windeployqt)        ===
echo ===================================================================
echo.

REM --- BUOC 1: THIET LAP CAC DUONG DAN TUYET DOI ---
REM %~dp0 se tu dong lay duong dan den thu muc chua file bat nay
set SCRIPT_DIR=%~dp0
REM !!! QUAN TRONG: Hay thay the duong dan Qt ben duoi cho dung voi may cua ban !!!
set QT_INSTALL_PATH=C:\Qt\6.9.1\msvc2022_64
set BUILD_DIR=%SCRIPT_DIR%build\Debug
set TARGET_EXE_NAME=AdvancedVideoQCTool.exe
set DEPLOY_DIR=%SCRIPT_DIR%Hello

REM Kiem tra xem file .exe goc da ton tai chua
IF NOT EXIST "%BUILD_DIR%\%TARGET_EXE_NAME%" (
    echo *** LOI: Khong tim thay file %BUILD_DIR%\%TARGET_EXE_NAME%. ***
    echo Vui long "Build" du an trong VS Code truoc khi chay script nay.
    echo.
    pause
    exit /b 1
)

REM --- BUOC 2: TAO THU MUC DEPLOYMENT SẠCH ---
echo.
echo Clearing old deployment folder...
IF EXIST "%DEPLOY_DIR%" (
    rmdir /S /Q "%DEPLOY_DIR%"
)
mkdir "%DEPLOY_DIR%"
echo Created clean deployment folder: %DEPLOY_DIR%

REM --- BUOC 3: SAO CHEP CAC FILE CO BAN VAO THU MUC DEPLOYMENT ---
echo.
echo Copying base files...
copy "%BUILD_DIR%\%TARGET_EXE_NAME%" "%DEPLOY_DIR%"

REM --- BUOC 3.1: KIEM TRA XEM FILE EXE DA DUOC SAO CHEP CHUA ---
IF NOT EXIST "%DEPLOY_DIR%\%TARGET_EXE_NAME%" (
    echo.
    echo *** LOI: Khong the sao chep file %TARGET_EXE_NAME% vao thu muc %DEPLOY_DIR%. ***
    echo Kiem tra lai duong dan hoac quyen ghi file.
    echo.
    pause
    exit /b 1
)

xcopy /Y "%SCRIPT_DIR%ffmpeg\bin\ffmpeg.exe" "%DEPLOY_DIR%"
xcopy /Y "%SCRIPT_DIR%ffmpeg\bin\ffprobe.exe" "%DEPLOY_DIR%"
xcopy /Y "%SCRIPT_DIR%opencv_runtime\*.dll" "%DEPLOY_DIR%"
xcopy /Y "%SCRIPT_DIR%7za.exe" "%DEPLOY_DIR%"
xcopy /Y "%SCRIPT_DIR%VC_redist.x64.exe" "%DEPLOY_DIR%"

REM --- BUOC 4: KHOI TAO MOI TRUONG QT ---
echo.
echo Initializing Qt environment...
call "%QT_INSTALL_PATH%\bin\qtenv2.bat"
IF ERRORLEVEL 1 (
    echo *** LOI: Khong the khoi tao moi truong Qt. Kiem tra lai duong dan "QT_INSTALL_PATH". ***
    pause
    exit /b 1
)

REM --- BUOC 5: CHAY WINDEPLOYQT DE TU DONG SAO CHEP CAC DEPENDENCY CUA QT ---
echo.
echo Running windeployqt to automatically deploy all Qt dependencies...
windeployqt.exe --pdb --verbose=1 "%DEPLOY_DIR%\%TARGET_EXE_NAME%"

echo.
echo ===================================================================
echo ===                      DEPLOYMENT FINISHED                    ===
echo ===================================================================
echo.
echo ** Ung dung hoan chinh da san sang trong thu muc: %DEPLOY_DIR% **
echo.
echo ===================================================================

pause
