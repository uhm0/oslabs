targets = parent child
flags = -O2 -Wall -Wextra -MMD -MP

.PHONY: all clean
all: $(targets)

%: %.c
	$(CC) -std=c11 -D_GNU_SOURCE $(CFLAGS) $(flags) $< -o $@

clean:
	rm -f $(targets) *.d

-include $(wildcard *.d)
