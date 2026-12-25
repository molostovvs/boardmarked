XML = protocol/wlr-layer-shell-unstable-v1.xml
XDG = $(shell pkg-config --variable=pkgdatadir wayland-protocols)/stable/xdg-shell/xdg-shell.xml
CFLAGS ?= -O2
CFLAGS += -Wall -Wextra -Wno-unused-parameter

all: terrain-waves terrain.bin

terrain-waves: main.c layer-shell.h layer-shell.c xdg-shell.c
	$(CC) $(CFLAGS) -o $@ main.c layer-shell.c xdg-shell.c -lwayland-client -lwayland-egl -lEGL -lOpenGL -lm

layer-shell.h: $(XML)
	wayland-scanner client-header $< $@
layer-shell.c: $(XML)
	wayland-scanner private-code $< $@
xdg-shell.c:
	wayland-scanner private-code $(XDG) $@

terrain.bin: bake.py
	python3 bake.py 21 $@

clean:
	rm -f terrain-waves layer-shell.h layer-shell.c xdg-shell.c

.PHONY: all clean
