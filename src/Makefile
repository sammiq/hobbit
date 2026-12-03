CC ?= cc
CFLAGS ?= -O2 -g -Wall -Wextra -std=c99 -D_POSIX_C_SOURCE=200809L
CORE = main.o db.o interp.o actions.o text.o objects.o parser.o pictures.o game.o
HDRS = mem.h hobbit.h game.h records.h platform.h
SDL_CFLAGS = $(shell pkg-config --cflags sdl3 sdl3-ttf)
SDL_LIBS = $(shell pkg-config --libs sdl3 sdl3-ttf)

all: hobbit hobbit-sdl

hobbit: $(CORE) console.o
	$(CC) $(CFLAGS) -o $@ $(CORE) console.o

hobbit-sdl: $(CORE) sdl.o
	$(CC) $(CFLAGS) -o $@ $(CORE) sdl.o $(SDL_LIBS)

sdl.o: sdl.c $(HDRS)
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -c $<

%.o: %.c $(HDRS)
	$(CC) $(CFLAGS) -c $<

clean:
	rm -f hobbit hobbit-sdl $(CORE) console.o sdl.o
