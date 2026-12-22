build = $(CC) -std=c11 -D_GNU_SOURCE $(CFLAGS) -O2 -Wall -Wextra

.PHONY: all clean
all: linked dynamic

lib%.so: %.c api.h
	$(build) -shared -fPIC $< -o $@

linked: main.c api.h libfirst.so
	$(build) $< -o $@ -L. -lfirst -Wl,-rpath,'$$ORIGIN'

dynamic: main.c api.h libfirst.so libsecond.so
	$(build) -DDYNAMIC $< -o $@ -ldl

clean:
	rm -f linked dynamic libfirst.so libsecond.so
