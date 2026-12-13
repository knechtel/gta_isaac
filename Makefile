CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -std=c11 -D_DEFAULT_SOURCE
LIBS = $(shell pkg-config --cflags --libs sdl2) -lGL -lGLU -lm

cidade: main.c
	$(CC) $(CFLAGS) main.c -o cidade $(LIBS)

run: cidade
	./cidade

clean:
	rm -f cidade

.PHONY: run clean
