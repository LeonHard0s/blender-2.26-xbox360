#!/bin/bash
# Faz tudo: baixa o compilador do PS3, compila o Blender 2.26 e gera o blender-ps3.pkg.
# Uso (Ubuntu 24.04 ou mais novo, serve o WSL):  bash ps3/compilar_ps3.sh
set -e
AQUI=$(cd "$(dirname "$0")" && pwd)
REPO=$(dirname "$AQUI")
W="${W:-$HOME/blender-ps3-build}"          # pasta de trabalho (sem espacos no caminho)
SAIDA="${SAIDA:-$HOME/para-o-ps3}"
ID=UP0001-BLEND0226_00-0000000000000000
versao=nightly-2026-12-18
soma=3bba4b949e1c01f6bda368faab309045af54799ee971e955f81dc5d0a3faa929

echo "== 1/5 pacotes do Ubuntu"
pacotes="build-essential git python3 wget libgl-dev libglu1-mesa-dev"
if ! dpkg -s $pacotes >/dev/null 2>&1; then
  S_=; [ "$(id -u)" = 0 ] || S_=sudo
  $S_ apt-get update && $S_ apt-get install -y $pacotes
fi

echo "== 2/5 compilador do PS3 (ps3dev $versao)"
mkdir -p "$W"
export PS3DEV="$W/ps3dev" PSL1GHT="$W/ps3dev"
export PATH="$PATH:$PS3DEV/bin:$PS3DEV/ppu/bin:$PS3DEV/spu/bin"
if [ ! -x "$PS3DEV/ppu/bin/ppu-gcc" ]; then
  wget -O "$W/ps3dev.tar.gz" "https://github.com/ps3dev/ps3dev/releases/download/$versao/ps3dev-linux-X64.tar.gz"
  echo "$soma  $W/ps3dev.tar.gz" | sha256sum -c -
  rm -rf "$W/x"; mkdir -p "$W/x"; tar -xzf "$W/ps3dev.tar.gz" -C "$W/x"
  rm -rf "$PS3DEV"; mv "$W/x/ps3dev" "$PS3DEV"
fi
ppu-gcc --version | head -1
# o compilador de shader que vem no pacote pede um Ubuntu mais novo; compila do codigo-fonte
if [ ! -f "$W/rsx-cgc.ok" ]; then
  rm -rf "$W/PSL1GHT"; git clone -q https://github.com/ps3dev/PSL1GHT.git "$W/PSL1GHT"
  git -C "$W/PSL1GHT" -c advice.detachedHead=false checkout -q d9a6032
  make -C "$W/PSL1GHT/tools/rsx-cgc" >"$W/rsx-cgc.log" 2>&1 || { tail -20 "$W/rsx-cgc.log"; exit 1; }
  cp "$W/PSL1GHT/tools/rsx-cgc/rsx-cgc" "$PS3DEV/bin/"
  touch "$W/rsx-cgc.ok"
fi

echo "== 3/5 Blender e bibliotecas"
rm -rf "$W/port"; cp -r "$AQUI" "$W/port"; A="$W/port"
[ -d "$W/blender-2.26" ] || tar -xzf "$REPO/fonte/blender-2.26.tar.gz" -C "$W"
COMUM="-mcpu=cell -DMAXPATHLEN=1024 -I$A/shim -isystem $PS3DEV/ppu/include"
R="$W/blender"
S="$W/blender-2.26" O="$R" L="$W/libs" STUBS_C="$REPO/xbox360/stubs.c" \
  CC360="$PS3DEV/ppu/bin/ppu-gcc" CXX360="$PS3DEV/ppu/bin/ppu-g++" \
  AR="$PS3DEV/ppu/bin/ppu-ar" NM="$PS3DEV/ppu/bin/ppu-nm" \
  ARQ="$COMUM -D__XSDK__" bash "$REPO/scripts/2_blender_e_libs.sh"
[ "$(ls "$R/log" | wc -l)" = 0 ] || { echo "Teve arquivo com erro, veja $R/relatorio.txt"; exit 1; }

echo "== 4/5 a parte do PS3"
ARQ="$COMUM -DPLACA_PS3"
P="$W/obj"; rm -rf "$P"; mkdir -p "$P"; S="$R/fonte"; L="$W/libs"
INC=""; for d in $(find "$S/source" "$S/intern" -name '*.h' ! -path '*gameengine*' ! -path '*/bpython/*' ! -path '*intern/python*' ! -path '*/test*' -printf '%h\n' | sort -u); do INC="$INC -I$d"; done
INC="$INC -I$S/source/blender/bpython/include -idirafter $S/source/blender/include -I$R/shim -I$R/inc"
for v in "basico.vcg vpo rsx_vp" "basico.fcg fpo rsx_fp"; do set -- $v
  rsx-cgc -quiet -profile $3 -bin -o "$P/basico.$2" "$A/$1"
  (cd "$P" && bin2s -a 64 basico.$2 > basico_$2.s && ppu-gcc -c basico_$2.s -o basico_$2.o && printf 'extern const unsigned char basico_%s[];\n' $2 > basico_$2.h)
done
ppu-gcc $ARQ -O2 -std=gnu99 -w -c -I$A -isystem $R/inc $A/gl360.c -o $P/gl360.o
ppu-gcc $ARQ -O2 -std=gnu99 -Wall -Werror=implicit-function-declaration -c -I$A -I$P $A/placa_ps3.c -o $P/placa.o
ppu-gcc $ARQ -O2 -std=gnu99 -Wall -c -I$A $A/main_ps3.c -o $P/main.o
ppu-gcc $ARQ -O2 -std=gnu99 -Wall -c $A/faltas_ps3.c -o $P/faltas.o
ppu-gcc $ARQ -std=gnu11 -w -c -I$R/inc -I$L/zlib -I$L/libpng $L/libpng/pngtrans.c -o $P/pngtrans.o
ppu-gcc $ARQ -std=gnu89 -fcommon -w -funsigned-char $INC -Dmain=blender_main -c $S/source/creator/creator.c -o $P/creator.o
ppu-g++ $ARQ -O2 -std=gnu++98 -fpermissive -include cstring -include cstdlib -include cstdio -include iostream.h -w $INC -I$A -c $A/ghost360.cpp -o $P/ghost.o
ppu-gcc $ARQ -w -c $A/dna_ps3.c -o $P/dna.o

# Ordem de inicializacao: os construtores do C++ rodavam antes do PSL1GHT preparar a memoria,
# as chamadas de sistema e as travas, e o programa travava antes de abrir o video.
C="$W/cedo"; rm -rf "$C"; mkdir -p "$C"
LIBC="$PS3DEV/ppu/powerpc64-ps3-elf/lib"
(cd "$C" && ppu-ar x "$PS3DEV/ppu/lib/librt.a" sbrk.o && ppu-ar x "$LIBC/libc.a" lib_a-lock_internal.o)
adia() { ppu-objcopy --rename-section .ctors.$1=.ctors.$2 --rename-section .rela.ctors.$1=.rela.ctors.$2 "$3" "$4"; }
adia 65432 65455 "$C/sbrk.o" "$C/sbrk_cedo.o"
adia 65431 65454 "$LIBC/lv2-crt0.o" "$C/lv2-crt0.o"
adia 65430 65453 "$C/lib_a-lock_internal.o" "$C/lock_cedo.o"

ppu-g++ -mcpu=cell -B$C/ $P/*.o $C/sbrk_cedo.o $C/lock_cedo.o $(ls $R/obj/*.o | grep -vE '(creator_creator|makesdna_intern_dna|zz_linux)[^/]*$') \
  $R/lib/libjpeg.a $R/lib/libpng.a $R/lib/libz.a -L$PS3DEV/ppu/lib -lrsx -lgcm_sys -lio -lsysutil -lrt -lsysfs -lpthread -llv2 -lm -o $W/blender.elf

echo "== 5/5 empacotando"
K="$W/pkg"; rm -rf "$K"; mkdir -p "$K/USRDIR" "$SAIDA"
cp "$W/blender.elf" "$W/b.elf"
ppu-strip "$W/b.elf"
sprxlinker "$W/b.elf"
make_self_npdrm "$W/b.elf" "$K/USRDIR/EBOOT.BIN" $ID
sfo --title "Blender 2.26" --appid BLEND0226 -f "$A/sfo.xml" "$K/PARAM.SFO"
cp "$A/ICON0.PNG" "$K/"
(cd "$W" && pkg --contentid $ID pkg/ blender-ps3.pkg && package_finalize blender-ps3.pkg)
cp "$W/blender-ps3.pkg" "$SAIDA/"
echo "Pronto: $SAIDA/blender-ps3.pkg"
