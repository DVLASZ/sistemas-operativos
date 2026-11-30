# Proyecto final: visualizador de particiones MBR/GPT

Autores: Edward Esteban Dávila Salazar, Miguel Angel Perez Mera

Laboratorio de Sistemas Operativos. Programa en C que imprime la tabla de particiones de un disco, MBR o GPT, en Linux y en Windows. El proyecto está en `listpart_edwarddavila_miguelperez/`, con su propio `README.md` donde se explica cómo compilarlo y usarlo.

Lo demás de esta carpeta:

- `bitacora.md`: qué se hizo, qué se corrigió del código base y cómo se probó.
- `pruebas.sh`: arma imágenes de disco con `sfdisk` y comprueba la salida contra la de `sfdisk -d`. Se corre con `./pruebas.sh` después de compilar.

Para entregar se borran los ejecutables y se comprime la carpeta del proyecto:

```bash
make -C listpart_edwarddavila_miguelperez clean
zip -r listpart_edwarddavila_miguelperez.zip listpart_edwarddavila_miguelperez
```
