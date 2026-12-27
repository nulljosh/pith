CXX ?= c++
PREFIX ?= /usr/local
CXXFLAGS ?= -O2 -std=c++17 -Wall -Wextra -pthread

all: pith

pith: src/main.cpp src/*.hpp
	$(CXX) $(CXXFLAGS) -o $@ src/main.cpp -lz

build/test: tests/test.cpp src/*.hpp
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
	python3 tests/tui.py
	python3 tests/bindings.py
	python3 tools/gen-book.py --check

install: pith
	mkdir -p $(DESTDIR)$(PREFIX)/bin $(DESTDIR)$(PREFIX)/share/man/man1
	install -m 755 pith $(DESTDIR)$(PREFIX)/bin/pith
	install -m 644 docs/pith.1 $(DESTDIR)$(PREFIX)/share/man/man1/pith.1

clean:
	rm -rf pith build

.PHONY: all lib test install clean
