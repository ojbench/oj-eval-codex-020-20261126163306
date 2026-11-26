.PHONY: all clean
CC = gcc
# The supplied driver passes integer return codes to PTR_ERR(const void *).
CFLAGS = -O2 -std=c11 -Wall -Wextra -Wno-error=int-conversion
all: code

code: main.c buddy.c buddy.h utils.h
	$(CC) $(CFLAGS) -o $@ main.c buddy.c

clean:
	rm -f code
