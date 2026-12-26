#!/bin/bash
# Faz tudo: compilador do 360, bibliotecas, Blender 2.26 e o blender360.xex.
# Uso (Ubuntu ou WSL): bash compilar.sh
set -e
AQUI=$(cd "$(dirname "$0")" && pwd)
bash "$AQUI/scripts/1_compilador.sh"
sudo apt-get install -y libgl-dev libglu1-mesa-dev
F="$HOME/blender360-fonte"
[ -d "$F/blender-2.26" ] || { mkdir -p "$F"; tar -xzf "$AQUI/fonte/blender-2.26.tar.gz" -C "$F"; }
S="$F/blender-2.26" STUBS_C="$AQUI/xbox360/stubs.c" bash "$AQUI/scripts/2_blender_e_libs.sh"
bash "$AQUI/xbox360/compilar_360.sh"
