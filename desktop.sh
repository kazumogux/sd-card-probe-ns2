#!/bin/sh
set -eu
cd "$(dirname "$0")"
cc -std=c11 -O2 -Wall -Wextra -Ivendor \
   source/main.c source/gfx.c source/probe.c source/ui.c \
   -o sd-card-probe-preview -lm
echo "Built ./sd-card-probe-preview"
