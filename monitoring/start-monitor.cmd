@echo off
chcp 65001 >nul
cd /d "%~dp0"
where py >nul 2>nul
if %errorlevel% equ 0 (
    py -3 server.py %*
) else (
    where python >nul 2>nul
    if errorlevel 1 (
        echo Python 3가 필요합니다. 설치 후 이 파일을 다시 실행하세요.
    ) else (
        python server.py %*
    )
)
pause
