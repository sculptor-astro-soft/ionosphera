# Ionosphera — utilidades para el radioaficionado y el radioescucha.
# Por ahora, el núcleo y una herramienta de terminal; la ventana (GTK 2.24) viene después.
#
#   make            ionosphera-bandas
#   make test       pruebas del núcleo
#   make asan       las mismas con AddressSanitizer y UBSan

PREFIX   ?= /usr/local
DATADIR  ?= $(PREFIX)/share/ionosphera
DESTDIR  ?=
CC       ?= cc
CFLAGS   ?= -O2 -g
CFLAGS   += -std=gnu99 -Wall -Wextra
CPPFLAGS += -D_FILE_OFFSET_BITS=64

CORE = core/bandas.c

all: ionosphera-bandas

ionosphera-bandas: tools/bandas.c $(CORE) core/*.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -DDATADIR='"$(DATADIR)"' -o $@ tools/bandas.c $(CORE)

tests/test_core: tests/test_core.c $(CORE) core/*.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ tests/test_core.c $(CORE)

test: tests/test_core
	./tests/test_core

asan:
	$(CC) $(CPPFLAGS) -std=gnu99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
	    -o tests/test_core_asan tests/test_core.c $(CORE)
	./tests/test_core_asan

# Sin «install -D» (GNU): así también anda con el install de los BSD.
install: all
	mkdir -p $(DESTDIR)$(PREFIX)/bin $(DESTDIR)$(DATADIR)/bandas
	install -m 755 ionosphera-bandas $(DESTDIR)$(PREFIX)/bin/
	install -m 644 data/bandas/*.csv $(DESTDIR)$(DATADIR)/bandas/

clean:
	rm -f ionosphera-bandas tests/test_core tests/test_core_asan

.PHONY: all test asan install clean
