CXX ?= c++
PREFIX ?= /usr/local
CXXFLAGS ?= -O2 -std=c++17 -Wall -Wextra -pthread

all: pith

pith: src/main.cpp src/*.hpp
	$(CXX) $(CXXFLAGS) -o $@ src/main.cpp -lz

# A packed folder shown as a folder. Linux, with libfuse3, so not part of all.
pithfs: src/mount.cpp src/*.hpp
	$(CXX) $(CXXFLAGS) $$(pkg-config --cflags fuse3) -o $@ src/mount.cpp $$(pkg-config --libs fuse3)

build/test: tests/test.cpp src/*.hpp joshuatree/archive.hpp
	mkdir -p build
	$(CXX) $(CXXFLAGS) -o $@ tests/test.cpp

# The library the bindings call. A release is built with -static, which a shared library cannot be.
ifeq ($(shell uname),Darwin)
LIB = build/libpith.dylib
LIBNAME = -Wl,-install_name,@rpath/libpith.dylib
else
LIB = build/libpith.so
LIBNAME = -Wl,-soname,libpith.so
endif

lib: $(LIB)

$(LIB): bindings/pith.cpp bindings/pith.h src/*.hpp
	mkdir -p build
	$(CXX) $(filter-out -static,$(CXXFLAGS)) -fPIC -shared $(LIBNAME) -o $@ bindings/pith.cpp

test: pith build/test $(LIB)
	./build/test
	sh tests/cli.sh
	python3 tests/folder.py
	python3 tests/mount.py
	python3 tests/tui.py
	python3 tests/bindings.py
	python3 tests/spec.py
	python3 tools/gen-book.py --check

# The self-checks again with the compiler watching every read and write.
build/test-san: tests/test.cpp src/*.hpp joshuatree/archive.hpp
	mkdir -p build
	$(CXX) -O1 -g -std=c++17 -pthread -fsanitize=address,undefined -fno-sanitize-recover=all -o $@ tests/test.cpp

sanitize: build/test-san
	./build/test-san

# libFuzzer with the same checks, for a week unless FUZZ_TIME (seconds) says
# otherwise. Needs a clang that has libFuzzer: Apple's does not.
FUZZ_CXX ?= clang++
FUZZ_TIME ?= 604800

build/fuzz: tests/fuzz.cpp src/*.hpp
	mkdir -p build
	$(FUZZ_CXX) -O1 -g -std=c++17 -pthread -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=all -o $@ tests/fuzz.cpp

# New inputs and any crash stay in build/. The seeds are the frozen files, the
# small JPEGs, a PNG, a gzip file, a ZIP and a small folder as a tar file.
fuzz: build/fuzz
	mkdir -p build/corpus
	cp site/icon-64.png build/corpus/seed.png
	gzip -c tests/fuzz.cpp > build/corpus/seed.gz
	python3 -m zipfile -c build/corpus/seed.zip tests/fuzz.cpp
	tar --format=ustar -cf build/corpus/seed.tar tests/bindings
	./build/fuzz -max_total_time=$(FUZZ_TIME) -max_len=65536 -timeout=300 -artifact_prefix=build/ build/corpus tests/frozen tests/jpeg

# Measures the results in docs/whitepaper.md again. Fetches about 1.7 GB the first time and takes hours.
# The 30 GB file at the end needs 42 GB free in PITH_WORK, or TMPDIR if that is not set, and is skipped without it.
paper: test
	python3 tools/check-paper.py

install: pith
	mkdir -p $(DESTDIR)$(PREFIX)/bin $(DESTDIR)$(PREFIX)/share/man/man1
	install -m 755 pith $(DESTDIR)$(PREFIX)/bin/pith
	install -m 644 docs/pith.1 $(DESTDIR)$(PREFIX)/share/man/man1/pith.1

clean:
	rm -rf pith pithfs build

.PHONY: all lib test sanitize fuzz paper install clean
