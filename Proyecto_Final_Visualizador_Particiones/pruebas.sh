#!/bin/bash
# Pruebas de listpart sobre imagenes de disco creadas con sfdisk. No necesita root.
# Uso: ./pruebas.sh [ruta de listpart]
# Hace falta sfdisk (util-linux), truncate y sha256sum. Con strace tambien comprueba que el
# programa solo abre el disco en modo lectura.

LP=${1:-"$(dirname "$0")/listpart_edwarddavila_miguelperez/listpart"}
export PATH=$PATH:/sbin:/usr/sbin
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
fallos=0

if [ ! -x "$LP" ]; then
	echo "no encuentro $LP, compila primero con make"
	exit 1
fi
LP=$(realpath "$LP")
cd "$T" || exit 1

ok() { echo "ok     $1"; }
falla() { echo "FALLA  $1"; fallos=$((fallos + 1)); }

# imagenes
truncate -s 300M mbr.img
sfdisk -q mbr.img <<'EOF'
label: dos
,20M,L
,40M,S
,20M,7
,,E
,30M,L
,30M,L
,,c
EOF

truncate -s 300M gpt.img
sfdisk -q gpt.img <<'EOF'
label: gpt
size=20M, type=U, name="EFI system partition"
size=16M, type=L, name="Recuperación"
size=64M, type=S, name="swap"
type=L, name="datos"
EOF

# 3 TiB dispersos: una particion termina despues del sector 2^32
truncate -s 3T gpt_big.img
sfdisk -q gpt_big.img <<'EOF'
label: gpt
size=1G, type=L, name="primera"
size=2T, type=L, name="grande"
EOF

# 10 GiB: los C/H/S de la segunda particion quedan saturados en FE FF FF
truncate -s 10G mbr_big.img
sfdisk -q mbr_big.img <<'EOF'
label: dos
2048,4G,L
,5G,7
EOF

# 1. inicio, fin y tamano contra lo que dice sfdisk
for img in mbr gpt gpt_big mbr_big; do
	sfdisk -d $img.img | grep -E '^[^ ]+ : start=' |
		sed -E 's/.*start= *([0-9]+), size= *([0-9]+).*/\1 \2/' |
		awk '{ printf "%d %d %d\n", $1, $1 + $2 - 1, $2 * 512 }' | sort -n > esperado.txt
	"$LP" $img.img | awk '$1 ~ /^[0-9]+$/ && $2 ~ /^[0-9]+$/ && $3 ~ /^[0-9]+$/ { print $1, $2, $3 }' | sort -n > obtenido.txt
	if [ -s esperado.txt ] && diff -q esperado.txt obtenido.txt > /dev/null; then
		ok "$img.img coincide con sfdisk ($(wc -l < obtenido.txt) particiones)"
	else
		falla "$img.img no coincide con sfdisk"
		diff esperado.txt obtenido.txt
	fi
done

# 2. esquema y tipos
"$LP" mbr.img | grep -q '^Disk initialized as MBR\.$' && ok "mbr.img se reconoce como MBR" || falla "mbr.img no se reconoce como MBR"
"$LP" gpt.img | grep -q '^Disk initialized as GPT\.$' && ok "gpt.img se reconoce como GPT" || falla "gpt.img no se reconoce como GPT"
"$LP" mbr.img | grep -q 'Extended partition' && "$LP" mbr.img | grep -q '(logical)' && ok "mbr.img muestra la extendida y las logicas" || falla "mbr.img no muestra las logicas"
"$LP" gpt.img | grep -q 'EFI System partition  *EFI system partition' && ok "gpt.img muestra tipo y nombre" || falla "gpt.img no muestra tipo y nombre"
"$LP" gpt.img | grep -q 'Recuperación' && ok "el nombre con tilde sale bien" || falla "el nombre con tilde sale mal"
"$LP" gpt_big.img | grep -q ' 1 *4294967295 GPT Protective MBR' && ok "gpt_big.img: el MBR de proteccion termina en 0xFFFFFFFF" || falla "gpt_big.img: MBR de proteccion"
"$LP" -v mbr_big.img | grep -q 'FE FF FF (usa LBA)' && ok "mbr_big.img marca el C/H/S FE FF FF" || falla "mbr_big.img no marca FE FF FF"
"$LP" -v mbr_big.img | grep -q 'C/H/S inicial 0/32/33' && ok "el C/H/S 20 21 00 se decodifica como 0/32/33" || falla "decodificacion de C/H/S"

# 3. errores: tienen que fallar con codigo 1 y un mensaje, sin colgarse
espera_error() {
	desc=$1; patron=$2; shift 2
	msg=$("$@" 2>&1 > /dev/null); codigo=$?
	if [ $codigo -eq 1 ] && echo "$msg" | grep -q -- "$patron"; then ok "$desc"; else falla "$desc (codigo $codigo: $msg)"; fi
}
espera_error "sin argumentos" "uso:" "$LP"
espera_error "ruta que no existe" "No such file" "$LP" /no/existe
espera_error "una carpeta" "Is a directory" "$LP" /tmp
: > vacio.img
espera_error "archivo vacio" "termina antes" "$LP" vacio.img
head -c 512 /dev/zero > ceros.img
espera_error "sector 0 sin firma" "0xAA55" "$LP" ceros.img
cp gpt.img g1.img; dd if=/dev/zero of=g1.img bs=512 seek=1 count=1 conv=notrunc 2> /dev/null
espera_error "MBR de proteccion con encabezado en ceros" "encabezado GPT" "$LP" g1.img
cp gpt.img g2.img; printf '\xff\xff\xff\xff' | dd of=g2.img bs=1 seek=$((512 + 80)) conv=notrunc 2> /dev/null
espera_error "encabezado con 4294967295 entradas" "no es razonable" "$LP" g2.img
head -c $((10 * 512)) gpt.img > g3.img
espera_error "GPT cortado antes de la tabla" "termina antes" "$LP" g3.img
salida=$("$LP" g3.img 2> /dev/null)
[ -z "$salida" ] && ok "GPT cortado: no imprime una salida a medias" || falla "GPT cortado: imprime una salida a medias"
# el segundo EBR apunta a si mismo (inicio relativo 63488 desde la extendida, que empieza en 165888)
cp mbr.img e2.img
printf '\x00\x00\x00\x00\x05\x00\x00\x00\x00\xf8\x00\x00\x01\x00\x00\x00' | dd of=e2.img bs=1 seek=$((229376 * 512 + 446 + 16)) conv=notrunc 2> /dev/null
espera_error "cadena de EBR en ciclo" "vuelve atras" "$LP" e2.img

# 4. funciones de C/H/S con el ejemplo del enunciado (20 21 00 es 0/32/33, que da LBA 2048)
SRC=$(dirname "$LP")
cat > chs.c <<'EOF'
#include <stdio.h>
#include "mbr.h"
int main(void) {
	unsigned char inicio[3] = {0x20, 0x21, 0x00};
	unsigned char fin[3] = {0xDF, 0x13, 0x0C};
	unsigned char marca[3] = {0xFE, 0xFF, 0xFF};
	unsigned char alto[3] = {0xFF, 0xFF, 0xFF};
	int bien = mbr_chs_cylinder(inicio) == 0 && mbr_chs_head(inicio) == 32 && mbr_chs_sector(inicio) == 33;
	bien = bien && mbr_chs_to_lba(inicio) == 2048;
	bien = bien && mbr_chs_cylinder(fin) == 12 && mbr_chs_head(fin) == 223 && mbr_chs_sector(fin) == 19;
	bien = bien && mbr_chs_is_lba_marker(marca) && !mbr_chs_is_lba_marker(inicio);
	bien = bien && mbr_chs_cylinder(alto) == 1023 && mbr_chs_sector(alto) == 63;
	bien = bien && mbr_is_extended(0x05) && mbr_is_extended(0x0F) && mbr_is_extended(0x85) && !mbr_is_extended(0x83);
	puts(bien ? "bien" : "mal");
	return !bien;
}
EOF
if command -v gcc > /dev/null && gcc -I"$SRC" -o chs chs.c "$SRC/mbr.c" 2> /dev/null; then
	./chs > /dev/null && ok "las funciones de C/H/S dan lo del enunciado" || falla "las funciones de C/H/S"
fi

# 5. solo lectura
sha256sum mbr.img gpt.img > antes.txt
for img in mbr gpt gpt_big mbr_big; do "$LP" -v $img.img > /dev/null; done
sha256sum mbr.img gpt.img > despues.txt
cmp -s antes.txt despues.txt && ok "las imagenes no cambian despues de ejecutar listpart" || falla "una imagen cambio"
if command -v strace > /dev/null; then
	strace -f -e trace=openat,open,write,pwrite64,ftruncate -o st.txt "$LP" gpt.img > /dev/null
	if grep gpt.img st.txt | grep -qv O_RDONLY; then
		falla "listpart abre el disco con algo distinto de O_RDONLY"
	else
		ok "listpart solo abre el disco con O_RDONLY"
	fi
	otros=$(grep -E '^[0-9]+ +(write|pwrite64)\(' st.txt | grep -vcE '(write|pwrite64)\((1|2),')
	[ "$otros" -eq 0 ] && ok "no hay escrituras fuera de la salida estandar" || falla "hay escrituras a otro descriptor"
fi

echo
if [ $fallos -eq 0 ]; then echo "todo bien"; else echo "$fallos pruebas fallaron"; fi
exit $((fallos > 0))
