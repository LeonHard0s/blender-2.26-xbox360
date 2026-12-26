#!/bin/bash
# Monta o compilador do Xbox 360 (xsdk) e os programas de exemplo, no WSL/Ubuntu.
# Passos tirados de docs/GETTING_STARTED.md do projeto. Precisa de ~10 GB livres e internet.
# Passo 1. Pode ser rodado sozinho; o compilar.sh ja chama.
set -e
sudo apt-get update
sudo apt-get install -y build-essential bison flex texinfo libgmp-dev libmpfr-dev libmpc-dev \
  curl xz-utils patch python3 cmake ninja-build git

# xsdk, sempre na mesma versao que foi olhada
[ -d ~/xsdk ] || git clone https://github.com/xenosworks/xsdk.git ~/xsdk
cd ~/xsdk && git checkout -q 9e6de98f6b5d737bce0fecd2864edae94bdd2637

# compilador (a parte demorada)
[ -x ~/xsdk-gcc/bin/powerpc-xsdk-elf-gcc ] || PREFIX=$HOME/xsdk-gcc WORK=$HOME/xsdk-gcc-work tools/toolchain/build.sh

# compilador de shaders
if [ ! -x ~/xsdk-gcc/bin/glslang ]; then
  [ -d ~/glslang-xenon ] || git clone --depth 1 --branch xenon https://github.com/xenosworks/glslang-xenon.git ~/glslang-xenon
  (cd ~/glslang-xenon && python3 update_glslang_sources.py)
  cmake -S ~/glslang-xenon -B ~/glslang-xenon/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DENABLE_OPT=ON \
    -DSPIRV_SKIP_EXECUTABLES=ON -DGLSLANG_TESTS=OFF
  cmake --build ~/glslang-xenon/build
  cp ~/glslang-xenon/build/StandAlone/glslang ~/xsdk-gcc/bin/
fi

make -j$(nproc)
make samples

# junta os dois testes numa pasta facil de achar
mkdir -p ~/para-o-360
cp build/samples/hello/hello.xex build/samples/triangle/triangle.xex ~/para-o-360/
echo "Pronto! Arquivos em ~/para-o-360"
