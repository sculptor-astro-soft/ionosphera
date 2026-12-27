# Ionosphera — utilidades para el radioaficionado y el radioescucha.
# GTK 2.24 + Cairo. Compila en Slackware 15.0 (también 32 bits) y en cualquier Linux o BSD con GTK 2.24.
#
#   make            el programa y la herramienta de terminal
#   make nucleo     solo ionosphera-bandas, sin GTK
#   make test       pruebas del núcleo (no necesitan GTK)
#   make asan       las mismas con AddressSanitizer y UBSan
#   make install    PREFIX=/usr/local, DESTDIR para paquetes

PREFIX    ?= /usr/local
DATADIR   ?= $(PREFIX)/share/ionosphera
LOCALEDIR ?= $(PREFIX)/share/locale
DESTDIR   ?=
CC        ?= cc
CFLAGS    ?= -O2 -g
CFLAGS    += -std=gnu99 -Wall -Wextra -Wno-unused-parameter
CPPFLAGS  += -D_FILE_OFFSET_BITS=64 -D_LARGEFILE_SOURCE
LDLIBS    += -lz -lm

# FreeBSD y los otros BSD: gettext está en los paquetes (LOCALBASE), no en el sistema
include tools/sas-bsd.mk
CFLAGS  += $(SAS_CPPFLAGS)
LDLIBS  += $(SAS_LIBS)

# Se avisa antes de compilar si falta GTK 2 o msgfmt, solo para el programa (el núcleo y las pruebas no los usan).
ifneq ($(if $(MAKECMDGOALS),$(filter all ionosphera install,$(MAKECMDGOALS)),si),)
ifneq ($(shell pkg-config --exists gtk+-2.0 2>/dev/null && echo si),si)
$(error Faltan pkg-config o los archivos de desarrollo de GTK 2 (gtk+-2.0). Debian/Ubuntu: sudo apt install build-essential pkg-config libgtk2.0-dev zlib1g-dev gettext ; Fedora: sudo dnf install gcc make pkgconf-pkg-config gtk2-devel zlib-devel gettext ; Slackware 15: vienen con gtk+2 ; FreeBSD: pkg install gtk2 pkgconf gettext-tools gmake)
endif
ifeq ($(shell command -v msgfmt 2>/dev/null),)
$(error Falta msgfmt para compilar las traducciones. Debian/Ubuntu: sudo apt install gettext ; Fedora: sudo dnf install gettext ; Slackware 15: paquete gettext-tools ; FreeBSD: pkg install gettext-tools)
endif
endif

# En 32 bits con la coprocesadora vieja, P.533 no da lo mismo: hace falta SSE2 (Pentium 4 en adelante).
SSE2 := $(shell $(CC) -dM -E -x c /dev/null 2>/dev/null | grep -q '__i386__ 1' && echo -msse2 -mfpmath=sse)

GTK_CFLAGS := $(shell pkg-config --cflags gtk+-2.0 fontconfig 2>/dev/null)
GTK_LIBS   := $(shell pkg-config --libs gtk+-2.0 fontconfig 2>/dev/null)

LINGUAS = en fr pt
MO      = $(LINGUAS:%=locale/%/LC_MESSAGES/ionosphera.mo)
DEFS    = -DGETTEXT_PACKAGE='"ionosphera"' -DLOCALEDIR='"$(LOCALEDIR)"' -DDATADIR='"$(DATADIR)"'

# core/: sin GTK. bandas, estacion, geo, clima, contacto, antena, noticias, emisoras, escuchas y propagacion son propios; profile, json y sas_compat son los comunes de la familia.
NUCLEO = core/bandas.c core/estacion.c core/geo.c core/clima.c core/solar.c core/malla.c core/contacto.c core/antena.c core/noticias.c core/emisoras.c core/escuchas.c core/eventos.c core/fm.c core/meteoros.c core/propagacion.c core/json.c core/sas_compat.c
CORE   = core/bandas.o core/estacion.o core/geo.o core/clima.o core/solar.o core/malla.o core/contacto.o core/antena.o core/noticias.o core/emisoras.o core/escuchas.o core/eventos.o core/fm.o core/meteoros.o core/propagacion.o core/profile.o core/json.o core/sas_compat.o
SRC    = src/app.o src/vista.o src/climapag.o src/solargraf.o src/mapaspag.o src/dibujo.o src/contactos.o src/mapadx.o src/antenas.o src/noticiaspag.o src/ondacorta.o src/escuchaspag.o src/eventospag.o src/meteorospag.o src/buscarfm.o src/archivo.o src/mundo.o src/red.o src/dialogos.o src/ajustes.o src/textos.o src/iconos.o src/splash.o src/i18n.o src/app_icon.o src/sculptor_icons.o

# El cálculo de P.533 y P.372 de la UIT, tal como viene (ver tools/p533/traer.py). Sus avisos de compilación no son nuestros.
P533   = $(patsubst %.c,%.o,$(wildcard terceros/p533/*.c))

all: ionosphera nucleo $(MO)
nucleo: ionosphera-bandas

ionosphera: $(CORE) $(SRC) $(P533)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(GTK_LIBS) $(LDLIBS)

terceros/p533/%.o: terceros/p533/%.c terceros/p533/*.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(SSE2) -w -c -o $@ $<

core/%.o: core/%.c core/*.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

src/%.o: src/%.c src/*.h core/*.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -Wno-deprecated-declarations $(DEFS) $(GTK_CFLAGS) -c -o $@ $<

ionosphera-bandas: tools/bandas.c $(NUCLEO) $(P533) core/*.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -DDATADIR='"$(DATADIR)"' -o $@ tools/bandas.c $(NUCLEO) $(P533) -lz -lm

locale/%/LC_MESSAGES/ionosphera.mo: po/%.po
	@mkdir -p $(dir $@)
	msgfmt -c -o $@ $<

# po/ionosphera.pot desde las fuentes, y las traducciones al día con él
pot:
	xgettext --from-code=UTF-8 -k_ -kN_ --package-name=Ionosphera \
	  --msgid-bugs-address=https://github.com/sculptor-astro-soft/ionosphera/issues -o po/ionosphera.pot src/*.c
update-po: pot
	for l in $(LINGUAS); do msgmerge -q --backup=none -U po/$$l.po po/ionosphera.pot; msgattrib --no-obsolete -o po/$$l.po po/$$l.po; done

tests/test_core: tests/test_core.c $(NUCLEO) $(P533) core/*.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ tests/test_core.c $(NUCLEO) $(P533) -lz -lm

test: tests/test_core
	./tests/test_core

asan:
	$(CC) $(CPPFLAGS) -std=gnu99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
	    -o tests/test_core_asan -w tests/test_core.c $(NUCLEO) terceros/p533/*.c -lz -lm
	./tests/test_core_asan

# Sin «install -D» (GNU): así también anda con el install de los BSD.
SHARE = $(DESTDIR)$(PREFIX)/share
install: all
	mkdir -p $(DESTDIR)$(PREFIX)/bin $(DESTDIR)$(DATADIR)/bandas $(DESTDIR)$(DATADIR)/themes $(DESTDIR)$(DATADIR)/fonts $(DESTDIR)$(DATADIR)/map $(DESTDIR)$(DATADIR)/propagacion \
	  $(SHARE)/applications $(SHARE)/doc/ionosphera
	install -m 755 ionosphera ionosphera-bandas $(DESTDIR)$(PREFIX)/bin/
	install -m 644 data/bandas/*.csv $(DESTDIR)$(DATADIR)/bandas/
	install -m 644 data/themes/* $(DESTDIR)$(DATADIR)/themes/
	install -m 644 data/map/* $(DESTDIR)$(DATADIR)/map/
	install -m 644 data/propagacion/* $(DESTDIR)$(DATADIR)/propagacion/
	install -m 644 data/fonts/* $(DESTDIR)$(DATADIR)/fonts/
	for l in $(LINGUAS); do mkdir -p $(DESTDIR)$(LOCALEDIR)/$$l/LC_MESSAGES; \
	  install -m 644 locale/$$l/LC_MESSAGES/ionosphera.mo $(DESTDIR)$(LOCALEDIR)/$$l/LC_MESSAGES/; done
	install -m 644 ionosphera.desktop $(SHARE)/applications/
	for s in 16 22 24 32 48 64 128 256; do mkdir -p $(SHARE)/icons/hicolor/$${s}x$${s}/apps; \
	  install -m 644 art/icon/ionosphera-$$s.png $(SHARE)/icons/hicolor/$${s}x$${s}/apps/ionosphera.png; done
	mkdir -p $(SHARE)/icons/hicolor/scalable/apps
	install -m 644 art/icon/ionosphera.svg $(SHARE)/icons/hicolor/scalable/apps/
# si ya hay una caché de íconos en este PREFIX, se rehace: con una caché vieja el menú no ve el ícono nuevo
	if [ -z "$(DESTDIR)" ] && { [ -f $(PREFIX)/share/icons/hicolor/index.theme ] || \
	     [ -f $(PREFIX)/share/icons/hicolor/icon-theme.cache ]; }; then \
	  gtk-update-icon-cache -q -f -t $(PREFIX)/share/icons/hicolor || true; fi
	install -m 644 README.md $(SHARE)/doc/ionosphera/
	install -m 755 uninstall.sh $(DESTDIR)$(DATADIR)/uninstall.sh

# Lo instalado, sin preguntar y sin tocar los archivos del usuario (para eso, ./uninstall.sh).
uninstall:
	sh uninstall.sh --prefix $(DESTDIR)$(PREFIX) --keep-data --yes

clean:
	rm -rf locale
	rm -f ionosphera ionosphera-bandas core/*.o src/*.o terceros/p533/*.o tests/test_core tests/test_core_asan

.PHONY: all nucleo test asan pot update-po install uninstall clean
