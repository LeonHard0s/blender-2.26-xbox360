# O dna.c (a descricao das estruturas do Blender) foi gerado no PC, com os bytes na ordem do PC.
# O Xbox 360 usa a ordem contraria: aqui os numeros da tabela sao virados.
import re, sys

entrada, saida = sys.argv[1], sys.argv[2]
texto = open(entrada, encoding="latin-1").read()
d = bytearray(int(n) & 255 for n in re.findall(r"-?\d+", texto[texto.index("{") + 1:texto.index("}")]))

def marca(p, nome):
    assert d[p:p + 4] == nome, "dna.c inesperado: faltou %r na posicao %d" % (nome, p)
    return p + 4

def vira(p, n):                     # vira um numero de n bytes e devolve o valor
    valor = int.from_bytes(d[p:p + n], "little")
    d[p:p + n] = valor.to_bytes(n, "big")
    return valor

def nomes(p, quantos):
    for _ in range(quantos):
        p = d.index(0, p) + 1
    return (p + 3) & ~3

assert int.from_bytes(d[8:12], "little") < 0x10000, "este dna.c ja parece estar convertido"
p = marca(marca(0, b"SDNA"), b"NAME")
p = nomes(p + 4, vira(p, 4))
p = marca(p, b"TYPE")
tipos = vira(p, 4)
p = nomes(p + 4, tipos)
p = marca(p, b"TLEN")
for i in range(tipos):
    vira(p, 2)
    p += 2
p += 2 * (tipos & 1)
p = marca(p, b"STRC")
estruturas = vira(p, 4)
p += 4
for _ in range(estruturas):
    vira(p, 2)
    campos = vira(p + 2, 2)
    p += 4
    for _ in range(2 * campos):
        vira(p, 2)
        p += 2

with open(saida, "w") as f:
    f.write("unsigned char DNAstr[]= {\n")
    for i in range(0, len(d), 20):
        f.write(",".join(map(str, d[i:i + 20])) + ",\n")
    f.write("};\nint DNAlen= sizeof(DNAstr);\n")
print("tabela DNA convertida: %d tipos, %d estruturas" % (tipos, estruturas))
