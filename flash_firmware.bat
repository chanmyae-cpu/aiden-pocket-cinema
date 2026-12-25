@echo off
title AIDEN Pocket Cinema - 1-Click Firmware Flasher
echo Close any browser tab or Arduino Serial Monitor using COM6 before continuing.
echo.
python "%~dp0tools\flash_firmware.py"
echo.
pause
