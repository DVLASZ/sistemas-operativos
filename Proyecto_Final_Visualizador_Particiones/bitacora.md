# Bitácora: visualizador de particiones MBR/GPT

Autores: Edward Esteban Dávila Salazar, Miguel Angel Perez Mera

Todo se probó en la máquina virtual Debian 13 del laboratorio (gcc 14.2.0, util-linux 2.41), con imágenes de disco y con el disco real de la máquina. Para Windows se cruzó con `x86_64-w64-mingw32-gcc` y el `.exe` se probó en Windows 11.

## Punto de partida

El zip del docente trae `main.c`, `mbr.c/h` y `gpt.c/h`. Ya vienen hechas la tabla de tipos MBR, la de 272 tipos GPT, `guid_to_str`, `gpt_decode_partition_name` y los volcados hexadecimal y ASCII. Había que escribir las cuatro estructuras (descriptor MBR, MBR, encabezado GPT, descriptor GPT), `is_mbr`, `mbr_partition_type`, `is_protective_mbr`, `is_valid_gpt_header`, `get_gpt_partition_type`, `read_lba_sector` y todo `main`.

## Diseño

Las estructuras salen de las figuras del enunciado. El descriptor MBR mide 16 bytes (arranque, C/H/S inicial, tipo, C/H/S final, LBA inicial y tamaño en sectores) y el MBR completo suma 446 + 64 + 2 = 512. El encabezado GPT son 92 bytes más 420 reservados y el descriptor GPT son 128. Todas son `packed` y se leen directo del disco, que guarda los enteros en little endian como el procesador donde se prueba.

Cada lectura de `read_lba_sector` abre el disco, lee un sector con `pread` y lo cierra. Si el desplazamiento no cabe en 64 bits con signo, o el disco termina antes del sector, devuelve error en vez de leer basura.

El esquema se decide con el sector 0: sin la firma `0xAA55` no es ni MBR ni GPT, y si tiene una sola entrada de tipo `0xEE` es un MBR de protección y se sigue con el encabezado del sector 1. Del encabezado no se confía en nada antes de reservar memoria: se rechazan cero entradas, entradas de menos de 128 bytes y arreglos de más de 16 MiB. La tabla se lee entera antes de imprimir.

Para las lógicas se sigue la cadena de EBR. El primer EBR está en el inicio de la extendida. En cada uno, la primera entrada es una lógica con inicio relativo a ese EBR y la segunda apunta al siguiente EBR con inicio relativo al comienzo de la extendida. La cadena se corta con un mensaje si retrocede o pasa de 128 particiones.

Para MBR el PDF no trae ejemplo de salida, así que usé las columnas del GPT más el tamaño. Las lógicas llevan `(logical)` al final del tipo. La opción `-v` agrega el volcado hexadecimal de la tabla, el indicador de arranque, el C/H/S de cada entrada y, en GPT, el GUID del tipo, el GUID único y los atributos.

El programa termina con 0 si imprimió la tabla y con 1 si no pudo leer el disco o la tabla está dañada.

## Correcciones al código base

| Dónde | Problema | Cambio |
|---|---|---|
| `gpt.c`, comparación de tipos | `guid_to_str` escribe en minúsculas y la tabla trae los GUID en mayúsculas, así que un `strcmp` no habría encontrado ningún tipo | `same_guid` compara sin distinguir mayúsculas |
| `gpt.c`, tabla de tipos | algunos GUID se repiten (el de la partición EFI sale dos veces, la segunda como "fuchsia-esp") | gana la primera entrada |
| `gpt.c`, `get_gpt_partition_type` | para un GUID desconocido devolvía el primer elemento, que es "Unused / Invalid partition" | devuelve un tipo "Unknown" |
| `gpt.c`, `is_null_descriptor` | devolvía siempre 0 y no estaba marcada como pendiente. Habría impreso las 128 entradas, vacías incluidas | comprueba que los 16 bytes del GUID de tipo sean cero |
| `gpt.c`, `gpt_decode_partition_name` | se quedaba con un byte de cada par, así que un nombre con tilde salía mal | convierte de UTF-16 a UTF-8, con pares suplentes y un suplente suelto como `?` |
| `main.c`, `read_lba_sector` | estaba después de `main` y sin prototipo | prototipo arriba e implementación completa |
| `Makefile` | compilaba sin `-Wall`, no permitía cambiar el compilador, `doc` llamaba a doxygen sin tener `Doxyfile` y `clean` no borraba `listpart.exe` | `-Wall -Wextra`, variable `CC`, `Doxyfile` nuevo y `clean` completo |
| Todos los archivos | venían con saltos de línea de Windows | pasados a los de Linux. `ListPart.zpr` se dejó como venía |
| Cabeceras de los archivos | solo figuraba el docente | se agregaron los dos autores |

No cambié `hex_dump` ni `ascii_dump`: ahora se usan con `-v`. El `-lm` del `Makefile` no hace falta, pero lo dejé como venía.

## Pruebas

`pruebas.sh` arma cuatro imágenes con `sfdisk` y no necesita root. Las 26 pruebas pasan.

- Comparación con `sfdisk -d`: inicio, fin y tamaño de cada partición en un MBR con tres primarias, una extendida y tres lógicas; un GPT con cuatro particiones; un GPT disperso de 3 TiB con una partición que pasa del sector 2^32; y un MBR de 10 GiB con C/H/S en `FE FF FF`.
- Contenido: esquema detectado, tipo y nombre (incluido uno con tilde), MBR de protección que termina en 4294967295 en el disco grande, marca `FE FF FF` y decodificación de `20 21 00` como 0/32/33, igual que la figura del enunciado.
- Errores: sin argumentos, ruta que no existe, una carpeta, archivo vacío, sector 0 sin firma, encabezado GPT en ceros, encabezado con 4294967295 entradas, disco cortado antes de la tabla (sin salida a medias) y cadena de EBR en ciclo. Todos terminan con código 1 y un mensaje.
- Solo lectura: las huellas de las imágenes no cambian y con `strace` el único `openat` sobre el disco es `O_RDONLY`, sin escrituras fuera de la salida estándar.
- C/H/S: un programa pequeño llama a las funciones con los bytes del ejemplo del enunciado.

Fuera del script: el mismo programa compilado con AddressSanitizer y UndefinedBehaviorSanitizer pasa todas las pruebas sin avisos. Sobre `/dev/sda` de la máquina (una primaria, una extendida y una lógica, como el `lsblk` del enunciado) coincide con `sfdisk -d`, y sobre dispositivos loop de solo lectura (`losetup -r`) da lo mismo que sobre las imágenes. El `.exe` de Windows da una salida idéntica a la de Linux, byte a byte, sobre una imagen MBR y una GPT. Con un cmd de administrador, el `.exe` lee `\\.\PHYSICALDRIVE0`, un NVMe de 1 TB con GPT y seis particiones, y el inicio, el fin, el tamaño y el GUID único de cada una coinciden con `Get-Partition`. Sin permisos de administrador responde "acceso denegado, hay que ejecutar como administrador".

Para `/dev/nvme0n1` en Linux agregué a la máquina virtual un controlador NVMe de VirtualBox con un disco vacío de 2 GB (lo quité al terminar). Con el disco vacío responde que no hay firma, y con un GPT de cuatro particiones y con un MBR con extendida y tres lógicas coincide con `sfdisk -d`. La huella del disco no cambia y todos los `openat` de `strace` sobre el disco son `O_RDONLY` y no hay escrituras fuera de la salida estándar.

## Errores y hallazgos

- La imagen GPT la armé con `,20M,U,name="..."` y `sfdisk` respondió "unsupported command". En GPT se escribe `size=20M, type=U, name="..."`.
- Mi primer parche para provocar un ciclo de EBR dejó el inicio relativo en 0, que el programa trata como fin de cadena, así que no probaba nada. Lo rehice apuntando el segundo EBR a sí mismo.
- Con el disco cortado antes de la tabla GPT, la primera versión imprimía el encabezado y recién después fallaba al leer las entradas. Ahora lee todo antes de imprimir.
- La fórmula de C/H/S a LBA del enunciado usa 16 cabezas. Al probarla con una partición de 20 MiB, el C/H/S final (2/172/42) da LBA 12893, y el real es 43007, que sale con 255 cabezas: es la geometría que escriben los programas de hoy. Por eso `mbr_chs_to_lba` sigue la fórmula del enunciado pero la salida no convierte C/H/S a LBA, solo lo muestra, y las posiciones salen siempre de los campos LBA.
