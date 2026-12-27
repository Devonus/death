LLVM_CONFIG := /opt/homebrew/opt/llvm/bin/llvm-config
CXX := clang++
CXXFLAGS := -g -O2 $(shell $(LLVM_CONFIG) --cxxflags) -std=c++17
LDFLAGS := $(shell $(LLVM_CONFIG) --ldflags) -lLLVM

MHTTPD_CFLAGS := $(shell PKG_CONFIG_PATH=/opt/homebrew/lib/pkgconfig pkg-config --cflags libmicrohttpd)
MHTTPD_LIBS   := $(shell PKG_CONFIG_PATH=/opt/homebrew/lib/pkgconfig pkg-config --libs libmicrohttpd)

all: deathc

deathc: deathc.cpp md.o md.h
	$(CXX) $(CXXFLAGS) -o $@ deathc.cpp md.o $(LDFLAGS)

md.o: md.c md.h
	clang -c -o $@ $<

site: site.ll runtime.o
	clang++ -o $@ site.ll runtime.o $(MHTTPD_LIBS)

site.ll: site.dth deathc
	./deathc site.dth site

runtime.o: runtime.c
	clang -c $(MHTTPD_CFLAGS) -o $@ $<

dist: site.dth deathc
	./deathc site.dth dist --static

deploy: dist
	wrangler pages deploy dist/ --project-name=longlivedeath

clean:
	rm -f deathc *.ll *.o site
	rm -rf dist