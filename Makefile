# Compilation avec gcc (Linux, WSL ou MinGW sous Windows)
CC      = gcc
CFLAGS  = -std=c11 -Wall -Wextra -Wpedantic -O2
SRC     = $(wildcard src/*.c)
TARGET  = minios

all: $(TARGET)

$(TARGET): $(SRC) src/*.h
	$(CC) $(CFLAGS) $(SRC) -o $(TARGET)

clean:
	rm -f $(TARGET) $(TARGET).exe *_trace.txt *_graphique.html

.PHONY: all clean
