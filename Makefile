CXX ?= c++
PREFIX ?= /usr/local
CXXFLAGS ?= -O2 -std=c++17 -Wall -Wextra -pthread

all: pith

pith: src/main.cpp src/*.hpp
	$(CXX) $(CXXFLAGS) -o $@ src/main.cpp -lz

build/test: tests/test.cpp src/*.hpp
	mkdir -p build
	$(CXX) $(CXXFLAGS) -o $@ tests/test.cpp

test: pith build/test
	./build/test
	sh tests/cli.sh
	python3 tests/folder.py
	python3 tests/tui.py
	python3 tools/gen-book.py --check

# Measures the results in docs/whitepaper.md again. Fetches about 70 MB and takes a while.
paper: test
	python3 tools/check-paper.py

install: pith
	mkdir -p $(DESTDIR)$(PREFIX)/bin $(DESTDIR)$(PREFIX)/share/man/man1
	install -m 755 pith $(DESTDIR)$(PREFIX)/bin/pith
	install -m 644 docs/pith.1 $(DESTDIR)$(PREFIX)/share/man/man1/pith.1

clean:
	rm -rf pith build

.PHONY: all test paper install clean
