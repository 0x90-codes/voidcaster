# VOIDCASTER
# A dependency-free software raycaster for truecolor terminals.

CC       ?= cc
CFLAGS   ?= -O2
CPPFLAGS ?= -Isrc
LDFLAGS  ?=
LDLIBS   ?= -lm

CFLAGS += -std=c11 -Wall -Wextra -Wpedantic
BIN     = voidcaster
SRC     = src/main.c src/world.c src/render.c src/textures.c src/terminal.c
HDR     = $(wildcard src/*.h)
OBJ     = $(SRC:src/%.c=build/%.o)
DEP     = $(OBJ:.o=.d)
SINGLE  = voidcaster.c
SINGLE_BIN = build/voidcaster-single
PREFIX  ?= /usr/local

.PHONY: all run snapshot bench test asan amalgamate single clean install uninstall

all: $(BIN)

$(BIN): $(OBJ)
	$(CC) $(LDFLAGS) $(OBJ) $(LDLIBS) -o $@

build/%.o: src/%.c
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

run: $(BIN)
	./$(BIN)

snapshot: $(BIN)
	./$(BIN) --snapshot preview.ppm --width 960 --height 540

bench: $(BIN)
	./$(BIN) --bench 120 --width 640 --height 360

# Regenerate the standalone single-file edition from the modular sources.
amalgamate: $(SINGLE)

$(SINGLE): $(SRC) $(HDR) tools/amalgamate.py
	python3 tools/amalgamate.py

single: $(SINGLE_BIN)

$(SINGLE_BIN): $(SINGLE)
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(SINGLE) $(LDLIBS) -o $@

test: $(BIN) $(SINGLE_BIN)
	./$(BIN) --snapshot build/test-modular.ppm --width 320 --height 180
	./$(SINGLE_BIN) --snapshot build/test-single.ppm --width 320 --height 180
	cmp build/test-modular.ppm build/test-single.ppm
	./$(BIN) --bench 10 --width 320 --height 180

asan:
	@mkdir -p build
	$(CC) $(CPPFLAGS) -std=c11 -Wall -Wextra -Wpedantic -O1 -g \
		-fsanitize=address,undefined -fno-omit-frame-pointer \
		$(SRC) $(LDLIBS) -o build/voidcaster-asan

clean:
	rm -rf build $(BIN) preview.ppm

install: $(BIN)
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 755 $(BIN) $(DESTDIR)$(PREFIX)/bin/$(BIN)

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/$(BIN)

-include $(DEP)
