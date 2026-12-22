CXX ?= c++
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
	python3 tests/tui.py
	python3 tools/gen-book.py --check

clean:
	rm -rf pith build

.PHONY: all test clean
