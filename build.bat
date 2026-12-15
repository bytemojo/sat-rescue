@echo off
rem Run from a cmd window after qnxsdp-env.bat
if not exist bin mkdir bin
set CC=qcc -Vgcc_ntox86_64 -Wall -Wextra -O2 -Ibackend/common
%CC% backend/world/world.c backend/common/core.c -o bin/world -lm || exit /b 1
%CC% backend/flight/flight.c backend/common/core.c -o bin/flight -lm || exit /b 1
%CC% backend/bridge/bridge.c backend/common/wire.c backend/common/core.c -o bin/bridge -lsocket -lm || exit /b 1
%CC% backend/supervisor/supervisor.c -o bin/supervisor || exit /b 1
%CC% backend/camera/camera.c -o bin/camera || exit /b 1
%CC% backend/hog/hog.c -o bin/hog || exit /b 1
%CC% backend/status/status.c -o bin/status -lm || exit /b 1
echo Built 7 programs in bin
