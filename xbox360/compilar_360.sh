#!/bin/bash
# Monta o Blender 2.26 para o Xbox 360 (.xex). Passo 3, chamado pelo compilar.sh.
AQUI=$(cd "$(dirname "$0")" && pwd)
R4="${R4:-$HOME/blender360-rodada4}"                 # o que a rodada 4 compilou
P="${P:-$HOME/blender360-final}"                     # onde este script trabalha
GCC="${GCC:-$HOME/xsdk-gcc}"
CC360="${CC360:-$GCC/bin/powerpc-xsdk-elf-gcc}"; CXX360="${CXX360:-$GCC/bin/powerpc-xsdk-elf-g++}"
ARQ="${ARQ--mcpu=cell -fno-pic -isystem $HOME/xsdk/include}"
TOOLCHAIN="${TOOLCHAIN:-$HOME/xsdk/cmake/xsdk.cmake}"
LOG="$P/compilacao.txt"
[ -d "$R4/obj" ] && [ -d "$R4/fonte" ] || { echo "Nao achei $R4. Rode antes: bash compilar.sh"; exit 1; }
[ -x "$CC360" ] || { echo "Nao achei o compilador em $CC360"; exit 1; }
rm -rf "$P"; mkdir -p "$P/obj"
montar() {
  set -e
  S="$R4/fonte"
  cp "$R4"/obj/*.o "$P/obj/"; rm "$P/obj/source_creator_creator.c.o"
  INC=""
  for d in $(find "$S/source" "$S/intern" -name '*.h' ! -path '*gameengine*' ! -path '*/bpython/*' ! -path '*intern/python*' ! -path '*/test*' -printf '%h\n' | sort -u); do INC="$INC -I$d"; done
  INC="$INC -I$S/source/blender/bpython/include -idirafter $S/source/blender/include -I$R4/shim -I$R4/inc"
  echo "Compilando as pecas do 360..."
  $CC360 $ARQ -O2 -std=gnu99 -w -c -I"$AQUI" -isystem "$R4/inc" "$AQUI/gl360.c" -o "$P/obj/zz_gl360.o"
  $CC360 $ARQ -O2 -std=gnu99 -w -c -I"$AQUI" "$AQUI/main360.c" -o "$P/obj/zz_main360.o"
  $CC360 $ARQ -std=gnu89 -fcommon -w -funsigned-char $INC -Dmain=blender_main -c "$S/source/creator/creator.c" -o "$P/obj/zz_creator.o"
  $CXX360 $ARQ -O2 -std=gnu++98 -fpermissive -include cstring -include cstdlib -include cstdio -include iostream.h -w $INC -I"$AQUI" \
    -c "$AQUI/ghost360.cpp" -o "$P/obj/zz_ghost360.o"
  L="${L:-$HOME/blender360-libs}"
  $CC360 $ARQ -O2 -std=gnu99 -w -c "$AQUI/faltas360.c" -o "$P/obj/zz_faltas.o"
  # o pedaco da libpng que a rodada 4 deixou de fora
  $CC360 $ARQ -std=gnu11 -w -c -I"$R4/inc" -I"$L/zlib" -I"$L/libpng" "$L/libpng/pngtrans.c" -o "$P/obj/zz_pngtrans.o"
  # a tabela de estruturas precisa estar na ordem de bytes do 360
  python3 "$AQUI/converte_dna.py" "$S/source/blender/makesdna/intern/dna.c" "$P/dna360.c"
  rm "$P/obj/source_blender_makesdna_intern_dna.c.o"
  $CC360 $ARQ -w -c "$P/dna360.c" -o "$P/obj/zz_dna360.o"
  echo "Juntando tudo..."
  cmake --fresh -S "$AQUI" -B "$P/build" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" -DXSDK_TOOLCHAIN="$GCC" \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo -DPECAS="$P" -DLIBS="$R4/lib"
  cmake --build "$P/build"
}
( montar ) 2>&1 | tee "$LOG"
if [ -f "$P/build/blender360.xex" ]; then
  mkdir -p ~/para-o-360 && cp "$P/build/blender360.xex" ~/para-o-360/
  cp ~/para-o-360/blender360.xex /mnt/l/ 2>/dev/null && echo "Pronto! L:\\blender360.xex" || echo "Pronto! ~/para-o-360/blender360.xex"
else
  cp "$LOG" /mnt/l/compilacao.txt 2>/dev/null && echo "DEU ERRO. Me mande o arquivo L:\\compilacao.txt" || echo "DEU ERRO. Me mande o arquivo $LOG"
fi
