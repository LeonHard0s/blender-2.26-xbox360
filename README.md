# Blender 2.26 no Xbox 360

Port não oficial (beta) do Blender 2.26, sem Python, como homebrew para Xbox 360, feito com o [xsdk](https://github.com/xenosworks/xsdk).

*Unofficial beta port of Blender 2.26 (no Python) to Xbox 360 homebrew. English summary at the bottom.*

![Blender rodando no Xbox 360](img/blender-no-360.png)

## O que funciona (testado num console com BadUpdate, via Rock Band Blitz)

- Interface, cursor pelo analógico, modelagem e modo de edição
- Abrir `.blend` feito no PC
- Render

## O que ainda falta ou não foi testado

- Salvar arquivos no console (não testado)
- Texturas e controles deslizantes (não testados no console)
- Teclado e mouse USB (sem suporte)

**Atenção:** é beta. Guarde cópia dos seus arquivos. Use o console destravado sempre offline, pelo risco de banimento.

## Controles

| Controle | Faz |
|---|---|
| Analógico direito | move o cursor |
| Analógico esquerdo | gira a vista |
| RT / LT | zoom |
| A | clique esquerdo |
| X | clique direito (seleciona) |
| LB | clique do meio |
| RB | mover (G) |
| D-pad ← / → | girar (R) / escala (S) |
| D-pad ↑ / ↓ | modo de edição (Tab) / selecionar tudo (A) |
| Y | espaço (menu) |
| B | cancelar (Esc) |
| Start | render (F12) |
| L3 / R3 | Shift / Z |
| Back + Start | sair |

## Como compilar

Precisa de Ubuntu (serve o WSL no Windows), internet e uns 10 GB livres. A primeira vez demora, porque o compilador é montado do zero.

```
bash compilar.sh
```

O resultado fica em `~/para-o-360/blender360.xex`. Copie para o pendrive e abra no console como qualquer homebrew.

## Como funciona

- `xbox360/gl360.c`: as funções de OpenGL e GLU que o Blender usa, reescritas
- `xbox360/placa_360.c`: desenho na GPU e leitura do controle
- `xbox360/ghost360.cpp`: a "janela" do Blender, com o controle no lugar de mouse e teclado
- `xbox360/converte_dna.py`: ajusta a tabela de formato de arquivo para big-endian

## English

Blender 2.26 (no Python) running as Xbox 360 homebrew. UI, modelling, rendering and opening PC `.blend` files work on a BadUpdate console. Saving, textures and sliders are untested; no USB keyboard or mouse. Build with `bash compilar.sh` on Ubuntu/WSL; the output is `~/para-o-360/blender360.xex`. The right stick moves the pointer, the left stick orbits, triggers zoom, A/X are left/right click, Start renders, Back+Start quits. GPL v2 or later. Not affiliated with the Blender Foundation or Microsoft. Stay offline on a modded console.
