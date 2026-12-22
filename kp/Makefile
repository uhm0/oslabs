flags = -std=c11 -D_GNU_SOURCE -O2 -Wall -Wextra $(CFLAGS)
LDLIBS = -pthread -lrt

.PHONY: all clean
all: server client

server: server.c ipc.c fleet.c ipc.h fleet.h
	$(CC) $(flags) server.c ipc.c fleet.c -o $@ $(LDLIBS)

client: client.c ipc.c ipc.h
	$(CC) $(flags) client.c ipc.c -o $@ $(LDLIBS)

clean:
	rm -f server client
