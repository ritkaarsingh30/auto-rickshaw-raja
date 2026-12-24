# AUTO RICKSHAW RAJA - Xbox 360 (libxenon) build
DEVKITXENON ?= $(HOME)/xenon
PREFIX  := $(DEVKITXENON)/bin/xenon-
CC      := $(PREFIX)gcc
OBJCOPY := $(PREFIX)objcopy
STRIP   := $(PREFIX)strip

MACHDEP := -DXENON -m32 -maltivec -fno-pic -mpowerpc64 -mhard-float
CFLAGS  := -O2 -ffast-math -Wall -Wno-unused-function $(MACHDEP) -I$(DEVKITXENON)/usr/include
LDFLAGS := $(MACHDEP) -L$(DEVKITXENON)/xenon/lib/32 -L$(DEVKITXENON)/usr/lib -Wl,--gc-sections -n -T $(DEVKITXENON)/app.lds
LIBS    := -lxenon -lm

SRC := src/gfx.c src/world.c src/game.c src/audio.c platform/xenon_main.c
OBJ := $(patsubst %.c,build/%.o,$(SRC))

all: out/xenon.elf

build/%.o: %.c src/*.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/autoraja.elf: $(OBJ)
	$(CC) $(OBJ) $(LDFLAGS) $(LIBS) -o $@

out/xenon.elf: build/autoraja.elf
	@mkdir -p out
	$(OBJCOPY) -O elf32-powerpc --adjust-vma 0x80000000 $< $@
	$(STRIP) $@

pc: 
	@mkdir -p build
	gcc -O2 -Wall -o build/autoraja_test src/*.c platform/pc_main.c -lm

clean:
	rm -rf build out

# Browser build (WebAssembly). Needs Emscripten: source ~/emsdk/emsdk_env.sh
EMCC ?= emcc
.PHONY: web
web:
	$(EMCC) -O3 -ffast-math -Wall -Wno-unused-function -o web/game.js src/*.c platform/web_main.c \
		-sENVIRONMENT=web -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=33554432 \
		-sEXPORTED_FUNCTIONS=_main,_web_audio,_web_info -sEXPORTED_RUNTIME_METHODS=callMain,HEAPF32,UTF8ToString
