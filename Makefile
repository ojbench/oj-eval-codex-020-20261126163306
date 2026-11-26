.PHONY: all clean
CC = gcc
CFLAGS = -O2 -std=c11 -Wall -Wextra
all: code

code: main.c buddy.c buddy.h utils.h
	$(CC) $(CFLAGS) -o $@ main.c buddy.c

clean:
	rm -f code
