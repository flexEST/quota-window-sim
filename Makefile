CXX ?= c++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror

.PHONY: all demo test clean
all: quota-window-sim

quota-window-sim: main.cpp
	$(CXX) $(CXXFLAGS) $< -o $@

demo: quota-window-sim
	./quota-window-sim examples/burst.csv 2

test: quota-window-sim
	bash tests/cli.sh

clean:
	rm -f quota-window-sim
