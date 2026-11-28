# ListPart

Autores: Edward Esteban Dávila Salazar, Miguel Angel Perez Mera

Laboratorio de Sistemas Operativos, proyecto final. Programa en C que recibe la ruta de un disco e imprime su tabla de particiones, ya sea MBR o GPT. Parte del código base de Erwin Meza Vega (licencia MIT, ver `LICENSE`).

Por cada partición muestra el sector inicial, el sector final, el tamaño en bytes y el tipo. En GPT también muestra el encabezado de la tabla y el nombre de la partición. En MBR recorre también las particiones lógicas de una extendida.

El programa solo lee. Abre el dispositivo en modo lectura y no tiene ninguna ruta de código que escriba en él.

## Compilar

```bash
make
```

Compila con `-Wall -Wextra` y deja el ejecutable `listpart`. `make clean` borra los objetos, el ejecutable y la documentación. `make doc` genera la documentación con Doxygen en `docs/html/index.html`.

Para Windows el mismo código se compila con MinGW. Desde Linux, con el paquete `gcc-mingw-w64-x86-64`:

```bash
make CC=x86_64-w64-mingw32-gcc
```

y queda `listpart.exe`.

## Usar

En Linux hay que ser superusuario para leer un disco:

```bash
lsblk
sudo ./listpart /dev/sda
sudo ./listpart /dev/nvme0n1
```

En Windows, desde un cmd con permisos de administrador:

```
listpart.exe \\.\PHYSICALDRIVE0
```

Los discos de Windows se ven con `Get-Wmiobject Win32_Diskdrive` en un PowerShell de administrador.

También sirve sobre una imagen de disco, sin permisos especiales:

```bash
./listpart disco.img
```

La opción `-v` agrega el volcado hexadecimal de la tabla MBR, el indicador de arranque y los C/H/S de cada entrada, y en GPT el GUID del tipo, el GUID único y los atributos de cada partición:

```bash
sudo ./listpart -v /dev/sda
```

El programa termina con código 0 si pudo imprimir la tabla y con 1 si no pudo leer el disco o la tabla está dañada (sin firma, encabezado GPT inválido, cadena de particiones lógicas en ciclo).

## Salida

Con un disco GPT:

```
Disk initialized as GPT.
MBR Partition Table
Start LBA    End LBA      Type
------------ ------------ ------------------------------------
           1       614399 GPT Protective MBR
------------ ------------ ------------------------------------
GPT header
Revision: 0x10000
First usable lba: 2048
Last usable lba: 614366
Disk GUID: f8c5ddb9-1c15-437b-a8d6-a4369f8f6742
Partition entry LBA: 2
Number of partition entries: 128
Size of a partition entry: 128
Total of partition table entries sectors: 32
Size of a partition descriptor: 128
Start LBA    End LBA      Size         Type                                  Partition name
------------ ------------ ------------ ------------------------------------  ------------------------------------
        2048        43007     20971520 EFI System partition                  EFI system partition
       43008        75775     16777216 Linux filesystem data                 Recuperación
       75776       206847     67108864 Swap partition                        swap
      206848       612351    207618048 Linux filesystem data                 datos
------------ ------------ ------------ ------------------------------------  ------------------------------------
```

Con un disco MBR, las particiones lógicas llevan `(logical)` al final del tipo:

```
Disk initialized as MBR.
MBR Partition Table
Start LBA    End LBA      Size         Type
------------ ------------ ------------ ------------------------------------
        2048        43007     20971520 Linux | GNU/Hurd
      165888       614399    229638144 Extended partition
      167936       229375     31457280 Linux | GNU/Hurd (logical)
------------ ------------ ------------ ------------------------------------
```

## Qué se asume

- Los sectores lógicos son de 512 bytes, como dice el enunciado.
- El tamaño de cada descriptor GPT se toma del encabezado. El programa acepta tamaños de 128 bytes o más.
- Las estructuras se leen directamente del disco, que guarda los enteros en little endian, como el procesador donde se prueba (x86).

## Archivos

- `main.c`: lectura de sectores, impresión de las tablas y `main`.
- `mbr.c`, `mbr.h`: estructuras MBR, tipos de partición y lectura del C/H/S.
- `gpt.c`, `gpt.h`: estructuras GPT, tabla de tipos por GUID y nombre de la partición.
