CC      ?= gcc
CFLAGS  = -g -Wall -Wextra -O1
# SQLite flags: no threads / extension loading, so no extra libraries are needed
SQLFLAGS = -O2 -DSQLITE_THREADSAFE=0 -DSQLITE_OMIT_LOAD_EXTENSION

all: hospital

build/sqlite3.o: src/sqlite3.c src/sqlite3.h
	mkdir -p build
	$(CC) $(SQLFLAGS) -c src/sqlite3.c -o build/sqlite3.o

hospital: src/main.c build/sqlite3.o
	$(CC) $(CFLAGS) src/main.c build/sqlite3.o -o hospital

run: hospital
	./hospital

clean:
	rm -rf build hospital hospital.exe
