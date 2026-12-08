CXXFLAGS = -O3 -std=c++17 -I.. -Wall -Wextra -Wshadow -Werror -pthread

# Rebuild when the library changes, not just the example.
HEADERS = $(wildcard ../*.h ../include/*.h)

all: basic server client debugging

basic : basic.cpp Makefile $(HEADERS)
	$(CXX) -o basic $(CXXFLAGS) basic.cpp

server : server.cpp Makefile $(HEADERS)
	$(CXX) -o server $(CXXFLAGS) server.cpp

client : client.cpp Makefile $(HEADERS)
	$(CXX) -o client $(CXXFLAGS) client.cpp

debugging: debugging.cpp Makefile $(HEADERS)
	$(CXX) -o debugging $(CXXFLAGS) debugging.cpp

clean:
	rm -f basic server client debugging
