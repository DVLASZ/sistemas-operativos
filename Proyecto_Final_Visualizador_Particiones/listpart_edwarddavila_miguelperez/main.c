/**
 * @file
 * @author Erwin Meza Vega <emezav@unicauca.edu.co>
 * @author Edward Esteban Dávila Salazar
 * @author Miguel Angel Perez Mera
 * @brief Listar particiones de discos duros MBR/GPT
 * @copyright MIT License
*/

#define _FILE_OFFSET_BITS 64
#ifdef _WIN32
#define __USE_MINGW_ANSI_STDIO 1
#endif

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

#include "mbr.h"
#include "gpt.h"

/** @brief Maximo de particiones logicas que se siguen en la cadena de EBR */
#define MAX_LOGICAL 128

/** @brief Maximo de bytes del arreglo de descriptores GPT que se acepta leer (16 MiB) */
#define MAX_GPT_ARRAY (16ULL * 1024 * 1024)

/** @brief Codigo de error de la ultima lectura fallida (errno, o GetLastError en Windows) */
static unsigned long read_error = 0;

/**
* @brief Hex dumps a buffer
* @param buf Pointer to buffer
* @param size Buffer size
*/
void hex_dump(char * buf, size_t size);

/**
* @brief ASCII dumps a buffer
* @param buf Pointer to buffer
* @param size Buffer size
*/
void ascii_dump(char * buf, size_t size);

/**
* @brief Lee un sector de 512 bytes de un disco, solo en modo lectura
*
* Abre el dispositivo con O_RDONLY (GENERIC_READ en Windows), lee el sector y lo cierra.
* Nunca escribe en el dispositivo.
*
* @param disk Ruta del dispositivo o de una imagen de disco
* @param lba Numero del sector a leer
* @param buf Buffer de 512 bytes donde queda el sector
* @return 1 si se leyo el sector completo, 0 si hubo un error
*/
int read_lba_sector(char * disk, unsigned long long lba, char buf[512]);


int read_lba_sector(char * disk, unsigned long long lba, char buf[512]) {
	read_error = 0;

	//el desplazamiento en bytes tiene que caber en un entero con signo de 64 bits
	if (lba > (unsigned long long)(LLONG_MAX / SECTOR_SIZE)) {
		read_error = ERANGE;
		return 0;
	}

#ifdef _WIN32
	HANDLE h;
	LARGE_INTEGER pos;
	DWORD got = 0;

	h = CreateFileA(disk, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
			OPEN_EXISTING, 0, NULL);
	if (h == INVALID_HANDLE_VALUE) {
		read_error = GetLastError();
		return 0;
	}
	pos.QuadPart = (LONGLONG)(lba * SECTOR_SIZE);
	if (!SetFilePointerEx(h, pos, NULL, FILE_BEGIN) ||
			!ReadFile(h, buf, SECTOR_SIZE, &got, NULL)) {
		read_error = GetLastError();
		CloseHandle(h);
		return 0;
	}
	CloseHandle(h);
	return got == SECTOR_SIZE;
#else
	int fd;
	size_t total = 0;
	ssize_t n;
	off_t offset = (off_t)(lba * SECTOR_SIZE);

	fd = open(disk, O_RDONLY);
	if (fd == -1) {
		read_error = errno;
		return 0;
	}
	while (total < SECTOR_SIZE) {
		n = pread(fd, buf + total, SECTOR_SIZE - total, offset + (off_t)total);
		if (n < 0 && errno == EINTR) {
			continue;
		}
		if (n <= 0) {
			//n == 0: el dispositivo termina antes de completar el sector
			read_error = (n < 0) ? (unsigned long)errno : 0;
			close(fd);
			return 0;
		}
		total += n;
	}
	close(fd);
	return 1;
#endif
}


/**
* @brief Imprime en el error estandar por que fallo la lectura de un sector
* @param disk Ruta del dispositivo
* @param lba Sector que se queria leer
*/
static void report_read_error(char * disk, unsigned long long lba) {
	fprintf(stderr, "listpart: no se pudo leer el sector %llu de %s: ", lba, disk);
#ifdef _WIN32
	if (read_error == ERROR_ACCESS_DENIED) {
		fprintf(stderr, "acceso denegado, hay que ejecutar como administrador\n");
	} else if (read_error == ERROR_FILE_NOT_FOUND || read_error == ERROR_PATH_NOT_FOUND) {
		fprintf(stderr, "no existe esa ruta o ese dispositivo\n");
	} else if (read_error != 0) {
		fprintf(stderr, "error %lu de Windows\n", read_error);
	} else {
		fprintf(stderr, "el dispositivo termina antes\n");
	}
#else
	if (read_error == EACCES || read_error == EPERM) {
		fprintf(stderr, "%s, hay que ejecutar con sudo\n", strerror((int)read_error));
	} else if (read_error != 0) {
		fprintf(stderr, "%s\n", strerror((int)read_error));
	} else {
		fprintf(stderr, "el dispositivo termina antes\n");
	}
#endif
}


/**
* @brief Imprime el C/H/S de un descriptor MBR como cilindro/cabeza/sector
*
* No se convierte a LBA: los programas de particionado de hoy llenan el C/H/S con 255 cabezas y
* la formula del enunciado supone 16, asi que el resultado no coincidiria con el LBA real.
*
* @param chs Los tres bytes del campo
*/
static void print_chs(const unsigned char chs[3]) {
	if (mbr_chs_is_lba_marker(chs)) {
		printf("FE FF FF (usa LBA)");
		return;
	}
	printf("%u/%u/%u", mbr_chs_cylinder(chs), mbr_chs_head(chs), mbr_chs_sector(chs));
}


/**
* @brief Imprime la cabecera de la tabla de un MBR
* @param with_size 1 para incluir la columna de tamano
*/
static void print_mbr_header(int with_size) {
	if (with_size) {
		printf("%-12s %-12s %-12s %s\n", "Start LBA", "End LBA", "Size", "Type");
		printf("------------ ------------ ------------ ------------------------------------\n");
	} else {
		printf("%-12s %-12s %s\n", "Start LBA", "End LBA", "Type");
		printf("------------ ------------ ------------------------------------\n");
	}
}


/**
* @brief Imprime una fila de la tabla de un MBR
* @param p Descriptor
* @param first Sector inicial ya resuelto (en una logica es relativo al EBR)
* @param with_size 1 para incluir la columna de tamano
* @param verbose 1 para imprimir ademas el indicador de arranque y el C/H/S
* @param suffix Texto que se agrega al tipo, por ejemplo " (logical)"
*/
static void print_mbr_row(const mbr_partition_descriptor * p, unsigned long long first,
		int with_size, int verbose, const char * suffix) {
	char type[TYPE_NAME_LEN];
	unsigned long long last;

	mbr_partition_type(p->type, type);
	//si el tamano es cero no hay sector final: se deja igual al inicial
	last = (p->sectors > 0) ? first + p->sectors - 1 : first;

	if (with_size) {
		printf("%12llu %12llu %12llu %s%s\n", first, last,
			(unsigned long long)p->sectors * SECTOR_SIZE, type, suffix);
	} else {
		printf("%12llu %12llu %s%s\n", first, last, type, suffix);
	}

	if (verbose) {
		printf("             tipo 0x%02X, arranque 0x%02X, C/H/S inicial ", p->type, p->status);
		print_chs(p->first_chs);
		printf(", C/H/S final ");
		print_chs(p->last_chs);
		printf("\n");
	}
}


/**
* @brief Recorre la cadena de EBR de una particion extendida e imprime las logicas
*
* El primer EBR esta en el sector inicial de la extendida. En cada EBR la primera entrada
* describe una logica, con inicio relativo a ese EBR, y la segunda apunta al siguiente EBR,
* con inicio relativo al comienzo de la extendida.
*
* @param disk Ruta del dispositivo
* @param ext_start Sector inicial de la particion extendida
* @param verbose 1 para imprimir detalle del descriptor
* @return 1 si se recorrio la cadena, 0 si hubo un error de lectura o la cadena esta danada
*/
static int print_logical_partitions(char * disk, unsigned long long ext_start, int verbose) {
	mbr ebr;
	unsigned long long current = ext_start, next;
	int count;

	for (count = 0; count < MAX_LOGICAL; count++) {
		if (!read_lba_sector(disk, current, (char *)&ebr)) {
			report_read_error(disk, current);
			return 0;
		}
		if (!is_mbr(&ebr)) {
			fprintf(stderr, "listpart: el EBR del sector %llu no tiene la firma 0xAA55\n", current);
			return 0;
		}

		if (ebr.partitions[0].type != MBR_TYPE_UNUSED) {
			print_mbr_row(&ebr.partitions[0], current + ebr.partitions[0].first_lba, 1,
				verbose, " (logical)");
		}

		if (!mbr_is_extended(ebr.partitions[1].type) || ebr.partitions[1].first_lba == 0) {
			return 1;
		}
		next = ext_start + ebr.partitions[1].first_lba;
		//la cadena siempre avanza: si no, hay un ciclo
		if (next <= current) {
			fprintf(stderr, "listpart: la cadena de EBR vuelve atras en el sector %llu\n", next);
			return 0;
		}
		current = next;
	}
	fprintf(stderr, "listpart: se dejo de seguir la cadena de EBR tras %d particiones logicas\n", MAX_LOGICAL);
	return 0;
}


/**
* @brief Imprime la tabla de un disco con esquema MBR, con las particiones logicas
* @param disk Ruta del dispositivo
* @param boot Sector 0 ya leido
* @param verbose 1 para imprimir detalle
* @return 1 si todo salio bien, 0 si hubo un error al leer logicas
*/
static int print_mbr_disk(char * disk, mbr * boot, int verbose) {
	int i, ok = 1;
	unsigned long long extended_start = 0;
	int has_extended = 0;

	printf("Disk initialized as MBR.\n");
	printf("MBR Partition Table\n");
	print_mbr_header(1);

	for (i = 0; i < MBR_PARTITIONS; i++) {
		if (boot->partitions[i].type == MBR_TYPE_UNUSED) {
			continue;
		}
		print_mbr_row(&boot->partitions[i], boot->partitions[i].first_lba, 1, verbose, "");
		if (mbr_is_extended(boot->partitions[i].type) && !has_extended) {
			has_extended = 1;
			extended_start = boot->partitions[i].first_lba;
		}
	}

	if (has_extended) {
		ok = print_logical_partitions(disk, extended_start, verbose);
	}

	printf("------------ ------------ ------------ ------------------------------------\n");
	return ok;
}


/**
* @brief Imprime la tabla de un disco con esquema GPT: MBR de proteccion, encabezado y particiones
* @param disk Ruta del dispositivo
* @param boot Sector 0 ya leido, con el MBR de proteccion
* @param verbose 1 para imprimir detalle
* @return 1 si todo salio bien, 0 si el encabezado o la tabla no son validos o no se pudieron leer
*/
static int print_gpt_disk(char * disk, mbr * boot, int verbose) {
	gpt_header hdr;
	gpt_partition_descriptor d;
	unsigned long long total, sectors, i;
	unsigned char * array;
	char * guid_text, * type_guid, * name;
	const gpt_partition_type * type;
	unsigned long long size;

	if (!read_lba_sector(disk, 1, (char *)&hdr)) {
		report_read_error(disk, 1);
		return 0;
	}
	if (!is_valid_gpt_header(&hdr)) {
		fprintf(stderr, "listpart: el MBR es de proteccion pero el sector 1 no tiene un encabezado GPT valido\n");
		return 0;
	}

	//no se confia en los valores del encabezado antes de reservar memoria con ellos
	total = (unsigned long long)hdr.number_of_partition_entries * hdr.size_of_partition_entry;
	if (hdr.number_of_partition_entries == 0 || hdr.size_of_partition_entry < GPT_DESCRIPTOR_SIZE ||
			total > MAX_GPT_ARRAY) {
		fprintf(stderr, "listpart: el encabezado GPT declara %u entradas de %u bytes, que no es razonable\n",
			hdr.number_of_partition_entries, hdr.size_of_partition_entry);
		return 0;
	}
	sectors = (total + SECTOR_SIZE - 1) / SECTOR_SIZE;

	//la tabla se lee entera antes de imprimir nada, para no dejar una salida a medias si falla
	array = (unsigned char *)malloc((size_t)(sectors * SECTOR_SIZE));
	if (array == NULL) {
		fprintf(stderr, "listpart: no hay memoria para leer la tabla de particiones\n");
		return 0;
	}
	for (i = 0; i < sectors; i++) {
		if (!read_lba_sector(disk, hdr.partition_entry_lba + i, (char *)(array + i * SECTOR_SIZE))) {
			report_read_error(disk, hdr.partition_entry_lba + i);
			free(array);
			return 0;
		}
	}

	printf("Disk initialized as GPT.\n");
	printf("MBR Partition Table\n");
	print_mbr_header(0);
	for (i = 0; i < MBR_PARTITIONS; i++) {
		if (boot->partitions[i].type != MBR_TYPE_UNUSED) {
			print_mbr_row(&boot->partitions[i], boot->partitions[i].first_lba, 0, verbose, "");
		}
	}
	printf("------------ ------------ ------------------------------------\n");

	guid_text = guid_to_str(&hdr.disk_guid);
	printf("GPT header\n");
	printf("Revision: 0x%x\n", hdr.revision);
	printf("First usable lba: %llu\n", hdr.first_usable_lba);
	printf("Last usable lba: %llu\n", hdr.last_usable_lba);
	printf("Disk GUID: %s\n", guid_text);
	printf("Partition entry LBA: %llu\n", hdr.partition_entry_lba);
	printf("Number of partition entries: %u\n", hdr.number_of_partition_entries);
	printf("Size of a partition entry: %u\n", hdr.size_of_partition_entry);
	printf("Total of partition table entries sectors: %llu\n", sectors);
	printf("Size of a partition descriptor: %zu\n", sizeof(gpt_partition_descriptor));
	free(guid_text);

	printf("%-12s %-12s %-12s %-36s  %s\n", "Start LBA", "End LBA", "Size", "Type", "Partition name");
	printf("------------ ------------ ------------ ------------------------------------  ------------------------------------\n");

	for (i = 0; i < hdr.number_of_partition_entries; i++) {
		memcpy(&d, array + i * hdr.size_of_partition_entry, sizeof(d));
		if (is_null_descriptor(&d)) {
			continue;
		}

		type_guid = guid_to_str(&d.partition_type_guid);
		type = get_gpt_partition_type(type_guid);
		name = gpt_decode_partition_name(d.name);
		size = (d.last_lba >= d.first_lba) ? (d.last_lba - d.first_lba + 1) * SECTOR_SIZE : 0;

		printf("%12llu %12llu %12llu %-36s  %s\n", d.first_lba, d.last_lba, size,
			type->description, (name != NULL) ? name : "");

		if (verbose) {
			guid_text = guid_to_str(&d.unique_partition_guid);
			printf("             tipo %s, GUID %s, atributos 0x%llx\n", type_guid, guid_text, d.attributes);
			free(guid_text);
		}
		free(type_guid);
		free(name);
	}
	printf("------------ ------------ ------------ ------------------------------------  ------------------------------------\n");

	free(array);
	return 1;
}


int main(int argc, char *argv[]) {
	mbr boot;
	char * disk;
	int verbose = 0;
	int ok;

	if (argc == 3 && strcmp(argv[1], "-v") == 0) {
		verbose = 1;
		disk = argv[2];
	} else if (argc == 2 && strcmp(argv[1], "-v") != 0) {
		disk = argv[1];
	} else {
		fprintf(stderr, "uso: %s [-v] dispositivo\n", argv[0]);
		fprintf(stderr, "  -v  muestra tambien C/H/S, atributos y el volcado hexadecimal de la tabla MBR\n");
		return 1;
	}

#ifdef _WIN32
	SetConsoleOutputCP(CP_UTF8);
#endif

	if (!read_lba_sector(disk, 0, (char *)&boot)) {
		report_read_error(disk, 0);
		return 1;
	}

	if (!is_mbr(&boot)) {
		fprintf(stderr, "listpart: %s no tiene la firma 0xAA55 en el sector 0, no es MBR ni GPT\n", disk);
		return 1;
	}

	if (verbose) {
		printf("Partition table bytes (offset 446 of sector 0):\n");
		hex_dump((char *)boot.partitions, sizeof(boot.partitions));
		printf("\n");
	}

	if (is_protective_mbr(&boot)) {
		ok = print_gpt_disk(disk, &boot, verbose);
	} else {
		ok = print_mbr_disk(disk, &boot, verbose);
	}

	return ok ? 0 : 1;
}


void ascii_dump(char * buf, size_t size) {
	for (size_t i = 0; i < size; i++) {
		if (buf[i] >= 0x20 && buf[i] < 0x7F) {
			printf("%c", buf[i]);
		}else {
			printf(".");
		}
	}
}

void hex_dump(char * buf, size_t size) {
	int cols;
	cols = 0;
	for (size_t i=0; i < size; i++) {
		printf("%02x ", buf[i] & 0xff);
		if (++cols % 16 == 0) {
			ascii_dump(&buf[cols - 16], 16);
			printf("\n");
		}
	}
}
