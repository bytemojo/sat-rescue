#!/bin/sh
# run on QNX as root, in the folder with the programs
chmod +x world flight bridge supervisor camera hog status
./world &
sleep 1
./flight &
sleep 1
./supervisor &
sleep 1
./status &
sleep 1
./bridge
