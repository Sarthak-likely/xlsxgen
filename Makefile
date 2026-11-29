CC ?= cc
CFLAGS ?= -std=gnu11 -O2 -Wall -Wextra

all: xlsxgen

xlsxgen: xlsxgen.c core_zip.c core_build.c
	$(CC) $(CFLAGS) -o $@ xlsxgen.c core_zip.c core_build.c

clean:
	rm -f xlsxgen output.xlsx

.PHONY: all clean
