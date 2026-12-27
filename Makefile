CXX ?= c++
PREFIX ?= /usr/local
CXXFLAGS ?= -O2 -std=c++17 -Wall -Wextra -pthread

all: pith

pith: src/main.cpp src/*.hpp
	$(CXX) $(CXXFLAGS) -o $@ src/main.cpp -lz

build/test: tests/test.cpp src/*.hpp joshuatree/archive.hpp
	mkdir -p build
	$(CXX) $(CXXFLAGS) -o $@ tests/test.cpp

test: pith build/test
	./build/test
	sh tests/cli.sh
	python3 tests/folder.py
	python3 tests/tui.py
	python3 tools/gen-book.py --check

# The self-checks again with the compiler watching every read and write.
build/test-san: tests/test.cpp src/*.hpp joshuatree/archive.hpp
	mkdir -p build
	$(CXX) -O1 -g -std=c++17 -pthread -fsanitize=address,undefined -fno-sanitize-recover=all -o $@ tests/test.cpp

sanitize: build/test-san
	./build/test-san

install: pith
	mkdir -p $(DESTDIR)$(PREFIX)/bin $(DESTDIR)$(PREFIX)/share/man/man1
	install -m 755 pith $(DESTDIR)$(PREFIX)/bin/pith
	install -m 644 docs/pith.1 $(DESTDIR)$(PREFIX)/share/man/man1/pith.1

clean:
	rm -rf pith build

.PHONY: all test sanitize install clean
