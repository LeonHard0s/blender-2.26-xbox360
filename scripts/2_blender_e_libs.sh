#!/bin/bash
# compila zlib, libpng, libjpeg e o Blender 2.26 para o Xbox 360, e lista o que ainda falta.
# Passo 2. Chamado pelo compilar.sh.
export S="${S:-$HOME/blender226-sem-python/fonte}" O="${O:-$HOME/blender360-rodada4}"
export CC360="${CC360:-$HOME/xsdk-gcc/bin/powerpc-xsdk-elf-gcc}" CXX360="${CXX360:-$HOME/xsdk-gcc/bin/powerpc-xsdk-elf-g++}"
export ARQ="${ARQ--mcpu=cell -fno-pic -isystem $HOME/xsdk/include}"
[ -d "$S/source" ] || { echo "Nao achei o codigo do Blender em $S"; exit 1; }
[ -x "$CC360" ] || { echo "Nao achei o compilador em $CC360"; exit 1; }
rm -rf "$O"; mkdir -p "$O/log" "$O/obj" "$O/inc" "$O/shim"
printf '#include <iostream>\nusing namespace std;\n' > "$O/shim/iostream.h"
# so os cabecalhos (.h) do PC; as bibliotecas em si ainda terao que ser feitas para o 360
cp -r /usr/include/GL /usr/include/KHR "$O/inc/"
# o 360 nao carrega plugins: funcoes que so dizem "nao deu"
cat > "$O/shim/dlfcn.h" <<'FIM'
#define RTLD_LAZY 1
static inline void *dlopen(const char *n, int m) { (void)n; (void)m; return 0; }
static inline void *dlsym(void *h, const char *n) { (void)h; (void)n; return 0; }
static inline char *dlerror(void) { return "sem plugins no Xbox 360"; }
static inline int dlclose(void *h) { (void)h; return 0; }
FIM
mkdir -p "$O/shim/sys"; : > "$O/shim/sys/ioctl.h"   # incluido mas nao usado
# ajustes para o 360 sao feitos numa COPIA do codigo; o do PC nao muda
cp -r "$S" "$O/fonte"; export S="$O/fonte"
python3 - "$S/source/blender/blenlib/intern/storage.c" <<'FIM'
import sys
p = sys.argv[1]
s = open(p, encoding="latin-1").read()
i = s.index("#include <sys/mtio.h>"); j = s.index("\n", i)
s = s[:i] + "#ifdef __XSDK__\n#include <sys/statvfs.h>\n#endif" + s[j:]
a = "#ifdef WIN32\n\tDWORD sectorspc"
assert a in s, "storage.c diferente do esperado"
s = s.replace(a, "#ifdef __XSDK__\n\tstruct statvfs v;\n\tif (statvfs(dir, &v)) return -1;\n"
                 "\treturn (double) v.f_bsize * (double) v.f_bfree;\n#elif defined(WIN32)\n\tDWORD sectorspc")
open(p, "w", encoding="latin-1").write(s)
FIM
export AR="${AR:-$(dirname "$CC360")/powerpc-xsdk-elf-ar}"
L="${L:-$HOME/blender360-libs}"; mkdir -p "$L"
baixa() { [ -d "$L/$1" ] || git -c advice.detachedHead=false clone -q --depth 1 --branch "$2" "$3" "$L/$1" || exit 1; }
baixa zlib v1.3.1 https://github.com/madler/zlib.git
baixa libpng v1.6.43 https://github.com/pnggroup/libpng.git
baixa jpeg jpeg-9e https://github.com/libjpeg-turbo/ijg.git
cp "$L/zlib/zlib.h" "$L/zlib/zconf.h" "$L/libpng/png.h" "$L/libpng/pngconf.h" "$O/inc/"
cp "$L/libpng/scripts/pnglibconf.h.prebuilt" "$O/inc/pnglibconf.h"
cp "$L/jpeg/jpeglib.h" "$L/jpeg/jmorecfg.h" "$L/jpeg/jerror.h" "$O/inc/"
cp "$L/jpeg/jconfig.txt" "$O/inc/jconfig.h"
biblioteca() { nome=$1; shift; mkdir -p "$O/lib/$nome"
  for f in "$@"; do
    $CC360 $ARQ -std=gnu11 -w -c -I"$O/inc" -I"$L/zlib" -I"$L/libpng" -I"$L/jpeg" -DHAVE_UNISTD_H "$f" -o "$O/lib/$nome/$(basename "${f%.c}").o" \
      || { echo "falhou em $f"; exit 1; }
  done
  "$AR" rcs "$O/lib/lib$nome.a" "$O/lib/$nome"/*.o && echo "lib$nome pronta"; }
biblioteca z "$L"/zlib/*.c
biblioteca png "$L"/libpng/png[!t]*.c "$L"/libpng/png.c
biblioteca jpeg $(ls "$L"/jpeg/j[acdfiqu]*.c "$L"/jpeg/jerror.c "$L"/jpeg/jmemmgr.c "$L"/jpeg/jmemnobs.c | grep -v jpegtran)
INC=""
for d in $(find "$S/source" "$S/intern" -name '*.h' ! -path '*gameengine*' ! -path '*/bpython/*' ! -path '*intern/python*' ! -path '*/test*' -printf '%h\n' | sort -u); do INC="$INC -I$d"; done
export INC="$INC -I$S/source/blender/bpython/include -idirafter $S/source/blender/include -I$O/shim -I$O/inc"
compile() { f=$1; n=$(echo ${f#$S/} | tr / _)
  if [[ $f == *.cpp ]]; then C="$CXX360 -std=gnu++98 -fpermissive -include cstring -include cstdlib -include cstdio -include iostream.h"
  else C="$CC360 -std=gnu89 -fcommon"; fi
  $C $ARQ -w -c -funsigned-char $INC "$f" -o "$O/obj/$n.o" 2>"$O/log/$n.err" && rm "$O/log/$n.err"; }
export -f compile
# ficam de fora: o que tambem ficou no PC, e a parte de janela do Linux (vamos escrever a do 360)
find "$S/source/blender" "$S/source/creator" "$S/source/kernel" "$S/intern" -name '*.c' -o -name '*.cpp' \
 | grep -vE 'gameengine|/test|bpython|intern/python|SoundSystem|Win32|Carbon|Beos|SDL|X11|makesdna/intern/makesdna.c|keymaker|/sign/|/encrypt/|/decrypt/|/verify/|license_key|bad_level_call_stubs|STUB|GHOST_ISystem.cpp|/fonte/intern/img/' > "$O/lista"
echo "Compilando $(wc -l < "$O/lista") arquivos..."
xargs -P $(nproc) -I{} bash -c 'compile {}' < "$O/lista"
cat > "$O/linux_no_360.c" <<'FIM'
#include <time.h>
#include <unistd.h>
#include <pwd.h>
int usleep(useconds_t us) { struct timespec t; t.tv_sec = us / 1000000; t.tv_nsec = (us % 1000000) * 1000L; return nanosleep(&t, 0); }
pid_t fork(void) { return -1; }                 /* nao ha outros processos */
struct passwd *getpwent(void) { return 0; }     /* nao ha usuarios Unix */
void endpwent(void) {}
FIM
$CC360 $ARQ -std=gnu11 -w -c "$O/linux_no_360.c" -o "$O/obj/zz_linux.o"
R="$O/relatorio.txt"
{
  echo "arquivos: $(wc -l < "$O/lista")   com erro: $(ls "$O/log" | wc -l)"
  echo; echo "== erros mais comuns"
  cat "$O"/log/*.err 2>/dev/null | grep -E 'error' | sed -E 's/^[^ ]+:[0-9]+:[0-9]+: //' | sort | uniq -c | sort -rn | head -25
  echo; echo "== primeiro erro de cada arquivo"
  for f in "$O"/log/*.err; do [ -e "$f" ] && echo "$(basename "$f" .err) :: $(grep -m1 error "$f" | sed -E 's|^.*/fonte/||')"; done
} > "$R"
# o que falta: simbolos que o Blender usa e que nem ele nem as bibliotecas do compilador tem
echo "Procurando o que falta..."
export NM="${NM:-$(dirname "$CC360")/powerpc-xsdk-elf-nm}"
STUBS="$(dirname "$S")/../stubs.c"; STUBS="${STUBS_C:-$HOME/blender226-sem-python/stubs.c}"
[ -f "$STUBS" ] && $CC360 $ARQ -w -c "$STUBS" -o "$O/obj/zz_stubs.o"
{
  "$NM" --defined-only "$O"/obj/*.o
  for l in libc.a libm.a libgcc.a libstdc++.a libsupc++.a libpthread.a; do
    p=$($CXX360 $ARQ -print-file-name=$l); [ -f "$p" ] && "$NM" --defined-only "$p"
  done
  "$NM" --defined-only "$O"/lib/*.a
  [ -f "$HOME/xsdk/build/libxsdk.a" ] && "$NM" --defined-only "$HOME/xsdk/build/libxsdk.a"
} 2>/dev/null | awk 'NF==3 {print $3}' | sort -u > "$O/tem.txt"
"$NM" -u "$O"/obj/*.o 2>/dev/null | awk 'NF==2 && $1=="U" {print $2}' | sort -u > "$O/usa.txt"
comm -23 "$O/usa.txt" "$O/tem.txt" > "$O/falta.txt"
{
  echo; echo "== simbolos que faltam: $(wc -l < "$O/falta.txt")"
  for g in '^gl:OpenGL e GLU' '^GHOST_:janela e controles (GHOST)' '^jpeg_:libjpeg' '^png_:libpng' '^(inflate|deflate|gz|crc32|compress|uncompress|adler32):zlib'; do
    p=${g%%:*}; echo; echo "-- ${g#*:}: $(grep -cE "$p" "$O/falta.txt")"; grep -E "$p" "$O/falta.txt" | tr '\n' ' '; echo
  done
  echo; echo "-- outros"; grep -vE '^(gl|GHOST_|jpeg_|png_|inflate|deflate|gz|crc32|compress|uncompress|adler32)' "$O/falta.txt" | tr '\n' ' '; echo
} >> "$R"
head -40 "$R"
cp "$R" /mnt/l/relatorio.txt 2>/dev/null && echo "Copiado para L:\\relatorio.txt" || echo "Relatorio em $R"
