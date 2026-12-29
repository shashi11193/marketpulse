CXX ?= c++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Werror
PYTHON ?= python3

.PHONY: test historical clean
test: reference replay depth/recover
	./reference
	cd depth && $(PYTHON) -m unittest -v

historical: test
	$(PYTHON) prepare.py > quotes.txt
	./replay < quotes.txt
	cd depth && $(PYTHON) multi.py

reference: marketpulse.cpp
	$(CXX) $(CXXFLAGS) $< -o $@

replay: trace.cpp marketpulse.cpp
	$(CXX) $(CXXFLAGS) $< -o $@

depth/recover: depth/recovery.cpp marketpulse.cpp
	$(CXX) $(CXXFLAGS) $< -o $@

clean:
	rm -f reference replay depth/recover quotes.txt
