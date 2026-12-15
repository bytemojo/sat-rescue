#!/bin/sh
for p in bridge status supervisor camera hog flight world; do slay -f -Q $p; done
echo stopped
