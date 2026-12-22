flags = $(CFLAGS) -std=c11 -D_GNU_SOURCE -O2 -Wall -Wextra
LDLIBS = -pthread -lrt

.PHONY: all clean
all: parent child

parent child: %: %.c channel.c channel.h
	$(CC) $(flags) $< channel.c -o $@ $(LDLIBS)

clean:
	rm -f parent child
