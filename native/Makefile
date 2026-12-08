# Copyright (c) 2026 Thought LLC
# Build native Cuckoo v2 solver library (libthought_cuckoo.so) and optional JNI wrapper.

CXX ?= g++
CC  ?= gcc

# Set AVX2=0 for non-AVX2 CPUs (falls back to scalar NSIPHASH=1)
AVX2 ?= 1

COMMON_FLAGS = -O3 -fPIC -Wall -Wno-format -D_POSIX_C_SOURCE=200112L -DPREFETCH -pthread
CXXFLAGS     = -std=c++11 $(COMMON_FLAGS)

ifeq ($(AVX2),1)
MEAN_SIMD_FLAGS = -mavx2 -DNSIPHASH=8
else
MEAN_SIMD_FLAGS = -DNSIPHASH=1
endif

UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
  SHLIB_EXT = dylib
  JNI_OS    = darwin
else
  SHLIB_EXT = so
  JNI_OS    = linux
endif

CORE_LIB = libthought_cuckoo.$(SHLIB_EXT)
JNI_LIB  = libthought_cuckoo_jni.$(SHLIB_EXT)

all: $(CORE_LIB)

blake2b-ref.o: vendor/cuckoo/crypto/blake2b-ref.c
	$(CC) $(COMMON_FLAGS) -c $< -o $@

mean28_solver.o: mean28_solver.cpp thought_cuckoo.h vendor/cuckoo/cuckoo/mean.hpp
	$(CXX) $(CXXFLAGS) $(MEAN_SIMD_FLAGS) -DEDGEBITS=28 -c $< -o $@

thought_cuckoo.o: thought_cuckoo.cpp thought_cuckoo.h
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(CORE_LIB): mean28_solver.o thought_cuckoo.o blake2b-ref.o
	$(CXX) -shared -pthread $^ -o $@

jni: $(CORE_LIB)
	@if [ -z "$(JAVA_HOME)" ] || [ ! -f "$(JAVA_HOME)/include/jni.h" ]; then \
		echo "ERROR: JAVA_HOME with include/jni.h is required to build $(JNI_LIB)"; \
		exit 1; \
	fi
	$(CXX) $(CXXFLAGS) -I"$(JAVA_HOME)/include" -I"$(JAVA_HOME)/include/$(JNI_OS)" \
		-shared cuckoo_jni.cpp mean28_solver.o thought_cuckoo.o blake2b-ref.o -pthread -o $(JNI_LIB)

test: $(CORE_LIB) test_native.cpp
	$(CXX) $(CXXFLAGS) test_native.cpp -L. -Wl,-rpath,. -lthought_cuckoo -pthread -o test_native
	./test_native

clean:
	rm -f *.o $(CORE_LIB) $(JNI_LIB) test_native

.PHONY: all jni test clean
