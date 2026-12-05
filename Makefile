SHELL := /bin/bash

.PHONY: all clean

all:
	bash scripts/build.sh

clean:
	rm -rf build
