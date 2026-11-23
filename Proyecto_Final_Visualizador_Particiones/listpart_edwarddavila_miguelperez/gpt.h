/**
* @file
* @author Erwin Meza Vega <emezav@unicauca.edu.co>
* @author Edward Esteban Dávila Salazar
* @author Miguel Angel Perez Mera
* @brief Definiciones para discos inicializados con esquema GPT
* @copyright MIT License
*/

#ifndef GPT_H
#define GPT_H

#include "mbr.h"

/**
* @brief GUID
* @see https://uefi.org/specs/UEFI/2.10/Apx_A_GUID_and_Time_Formats.html
*/
typedef struct {
	unsigned int time_lo; /*!< Low field of the timestamp */
	unsigned short time_mid; /*!< Middle field of the timestamp */
	unsigned short time_hi_and_version; /*!< High field of the timestamp and version */
	unsigned char clock_seq_hi_and_reserved; /*!< High field of the clock sequence */
	unsigned char clock_seq_lo; /*!< Low field of the clock sequence */
	unsigned char node[6]; /*!< Spatially unique node identifier */
}__attribute__((packed))guid;

/** @brief Firma del encabezado GPT */
#define GPT_SIGNATURE "EFI PART"

/** @brief Tamano en bytes de los campos definidos del encabezado GPT, sin la parte reservada */
#define GPT_HEADER_MIN_SIZE 92

/** @brief Tamano de un descriptor de particion GPT */
#define GPT_DESCRIPTOR_SIZE 128

/** @brief GPT Partition Table Header. */
typedef struct {
	char signature[8]; /*!< Firma, "EFI PART" */
	unsigned int revision; /*!< Revision (0x00010000) */
	unsigned int header_size; /*!< Tamano del encabezado en bytes */
	unsigned int header_crc32; /*!< CRC32 del encabezado */
	unsigned int reserved; /*!< Reservado, en cero */
	unsigned long long my_lba; /*!< LBA de este encabezado */
	unsigned long long alternate_lba; /*!< LBA del encabezado de respaldo */
	unsigned long long first_usable_lba; /*!< Primer LBA usable por particiones */
	unsigned long long last_usable_lba; /*!< Ultimo LBA usable por particiones */
	guid disk_guid; /*!< GUID del disco */
	unsigned long long partition_entry_lba; /*!< LBA donde empieza el arreglo de descriptores */
	unsigned int number_of_partition_entries; /*!< Cantidad de descriptores del arreglo */
	unsigned int size_of_partition_entry; /*!< Tamano de cada descriptor */
	unsigned int partition_entry_array_crc32; /*!< CRC32 del arreglo de descriptores */
	unsigned char reserved2[420]; /*!< Resto del sector, en cero */
}__attribute__((packed)) gpt_header;

/**
* @brief GPT Partition Entry
*/
typedef struct {
	guid partition_type_guid; /*!< GUID del tipo de particion */
	guid unique_partition_guid; /*!< GUID unico de la particion */
	unsigned long long first_lba; /*!< Primer LBA de la particion */
	unsigned long long last_lba; /*!< Ultimo LBA de la particion */
	unsigned long long attributes; /*!< Atributos */
	char name[72]; /*!< Nombre en UTF-16LE terminado en cero */
}__attribute__((packed)) gpt_partition_descriptor;

/**
* @brief GPT Partition type
*/
typedef struct {
	const char * os; /*!< Operating system */
	const char * description; /*!< Description */
	const char * guid; /*!< GUID */
}gpt_partition_type;

/**
* @brief Returns the GPT partition type entry for a given GUID string
* @param guid_str GUID string of the partition type
* @return Pointer to the matching gpt_partition_type, or a generic unknown entry.
*/
const gpt_partition_type* get_gpt_partition_type(char * guid_str);

/**
* @brief Decodes a two-byte (UTF-16LE) encoded partition name
* @return New string in UTF-8, the caller must free it
* @param name two-byte encoded partition name
*/
char * gpt_decode_partition_name(char name[72]);

/**
* @brief Checks if a bootsector is Protective MBR.
* @param boot_record Bootsector read in memory]
* @return 1 If the bootsector is a Protective MBR, 0 otherwise.
*/
int is_protective_mbr(mbr * boot_record);

/**
* @brief Checks if a GPT header is valid.
* @param hdr Pointer to the GPT header
* @return 1 of hdr is a valid GPT header, 0 otherwise.
*/
int is_valid_gpt_header(gpt_header * hdr);


/**
* @brief Checks if the GPT partition descriptor is null (not used)
* @param desc Descriptor
* @return 1 if the descriptor is null (partition_type_guid = 0), 0 otherwise.
*/
int is_null_descriptor(gpt_partition_descriptor * desc);


/**
* @brief Creates a human-readable representation of a GUID
* @param buf Buffer containing the GUID
* @return New string with the text representation of the GUID
*/
char * guid_to_str(guid * buf);

#endif
