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


int main(int argc, char *argv[]) {
	mbr boot;

	if (argc != 2) {
		fprintf(stderr, "uso: %s dispositivo\n", argv[0]);
		return 1;
	}

	if (!read_lba_sector(argv[1], 0, (char *)&boot)) {
		report_read_error(argv[1], 0);
		return 1;
	}

	if (!is_mbr(&boot)) {
		fprintf(stderr, "listpart: %s no tiene la firma 0xAA55 en el sector 0, no es MBR ni GPT\n", argv[1]);
		return 1;
	}

	return 0;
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
