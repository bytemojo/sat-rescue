@echo off
rem usage: deploy.bat VM_IP
if "%1"=="" (echo usage: deploy.bat VM_IP & exit /b 1)
scp -o MACs=hmac-sha2-256 -o PubkeyAuthentication=no bin/world bin/flight bin/bridge bin/supervisor bin/camera bin/hog bin/status start.sh stop.sh root@%1:
