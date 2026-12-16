CC = ia16-elf-gcc
CFLAGS = -mcmodel=small -mmsdos -O2 -Wall -Wextra
LDLIBS = -li86

all: FAKEBSOD.EXE FAKEBSOD.PIF

FAKEBSOD.EXE: main.c
	$(CC) $(CFLAGS) -o $@ $< $(LDLIBS)

FAKEBSOD.PIF: make_pif.py FAKEBSOD.EXE
	python3 make_pif.py

clean:
	rm -f FAKEBSOD.EXE FAKEBSOD.PIF

.PHONY: all clean
