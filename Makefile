XML = protocol/wlr-layer-shell-unstable-v1.xml
XDG = $(shell pkg-config --variable=pkgdatadir wayland-protocols)/stable/xdg-shell/xdg-shell.xml
CFLAGS ?= -O2
CFLAGS += -Wall -Wextra -Wno-unused-parameter
SPIRV = scene.vert.inc scene.frag.inc full.vert.inc post.frag.inc composite.frag.inc

all: terrain-waves terrain.bin

terrain-waves: main.c terrain.c vk.c terrain.h vk.h grid.h $(SPIRV) layer-shell.h layer-shell.c xdg-shell.c
	$(CC) $(CFLAGS) -o $@ main.c terrain.c vk.c layer-shell.c xdg-shell.c -lwayland-client -lvulkan -lm

%.inc: % grid.h light.glsl
	glslc -O --target-env=vulkan1.3 -mfmt=num -o $@ $<

layer-shell.h: $(XML)
	wayland-scanner client-header $< $@
layer-shell.c: $(XML)
	wayland-scanner private-code $< $@
xdg-shell.c:
	wayland-scanner private-code $(XDG) $@

terrain.bin: bake.py
	python3 bake.py 21 $@

clean:
	rm -f terrain-waves *.inc layer-shell.h layer-shell.c xdg-shell.c

.PHONY: all clean
