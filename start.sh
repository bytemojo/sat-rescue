#!/bin/sh
# run on QNX as root, in the folder with the programs
chmod +x world flight bridge supervisor camera hog
./world &
sleep 1
./flight &
sleep 1
./supervisor &
sleep 1
./bridge
