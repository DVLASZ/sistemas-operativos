# Visualizador de particiones MBR/GPT.
#
# make            compila listpart
# make clean      elimina los objetos, el ejecutable y la documentacion
# make doc        genera la documentacion con Doxygen en docs/html
# make install    copia listpart a /usr/local/bin
# make uninstall  lo borra de /usr/local/bin

CC = gcc
CFLAGS = -Wall -Wextra

.PHONY: all doc clean install uninstall

all: main.o mbr.o gpt.o
	$(CC) $(CFLAGS) -o listpart main.o mbr.o gpt.o -lm

main.o: main.c mbr.h gpt.h
	$(CC) $(CFLAGS) -c -o main.o main.c

mbr.o: mbr.c mbr.h
	$(CC) $(CFLAGS) -c -o mbr.o mbr.c

gpt.o: gpt.c gpt.h mbr.h
	$(CC) $(CFLAGS) -c -o gpt.o gpt.c

doc:
	doxygen Doxyfile

clean:
	rm -f main.o mbr.o gpt.o listpart listpart.exe
	rm -rf docs

install: all
	sudo cp listpart /usr/local/bin

uninstall:
	sudo rm -f /usr/local/bin/listpart
