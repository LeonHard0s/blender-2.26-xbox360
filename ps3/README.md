# Blender 2.26 no PS3

Port não oficial (beta) do Blender 2.26, sem Python, como homebrew para PS3 com HEN ou CFW, feito com o [PSL1GHT](https://github.com/ps3dev/PSL1GHT). O desenho é feito direto na GPU (RSX).

## Onde foi testado

- PS3 Super Slim 4.92 com HEN: abre e mostra a interface, com mouse USB
- RPCS3: interface, mouse, teclado e render

No console real, o teclado e o render ainda não foram confirmados. Salvar e abrir `.blend` também não foi testado.

## Controles

Use mouse e teclado USB. O controle também funciona:

| Controle | Faz |
|---|---|
| Analógico direito | move o cursor |
| Analógico esquerdo | gira a vista |
| R2 / L2 | zoom |
| X (cruz) | clique esquerdo |
| Quadrado | clique direito (seleciona) |
| L1 | clique do meio |
| R1 | mover (G) |
| D-pad ← / → | girar (R) / escala (S) |
| D-pad ↑ / ↓ | modo de edição (Tab) / selecionar tudo (A) |
| Triângulo | espaço (menu) |
| Círculo | cancelar (Esc) |
| Start | render (F12) |
| L3 / R3 | Shift / Z |
| Select + Start | sair |

Os arquivos `.blend` ficam no pendrive.

## Instalar

Copie o `blender-ps3.pkg` para o pendrive e instale pelo Package Manager do console.

No RPCS3: renderizador Vulkan, resolução 720p, "Write Color Buffers" (Gravar Buffers de Cores) marcado e teclado e mouse em "Basic".

## Como compilar

Precisa de Ubuntu 24.04 ou mais novo (serve o WSL no Windows) e internet. Na pasta do repositório:

```
bash ps3/compilar_ps3.sh
```

O resultado fica em `~/para-o-ps3/blender-ps3.pkg`.

## Como funciona

- `placa_ps3.c`: desenho na RSX, controle, mouse e teclado
- `gl360.c`: as funções de OpenGL e GLU que o Blender usa, reescritas (o mesmo do Xbox 360)
- `ghost360.cpp`: a "janela" do Blender
- `main_ps3.c`: abre o vídeo e chama o Blender
- `faltas_ps3.c`: funções que o Blender pede e o PS3 não tem
- `dna_ps3.c`: tabela do formato `.blend` para 64 bits big-endian, gerada pelo `makesdna` do Blender
- `basico.vcg` / `basico.fcg`: os shaders
- `fonte.h`: letras da tela de status, geradas da fonte DejaVu Sans Mono Bold

Se der problema, o programa grava um `blender_ps3_log.txt` no pendrive ou em `/dev_hdd0/tmp/`.
