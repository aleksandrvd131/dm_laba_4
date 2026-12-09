CC = gcc
CFLAGS = -std=c99 -Wall -Wextra -O2

SRCS = main.c expr.c trie.c zeta.c
TARGET = dm_lab4

$(TARGET): $(SRCS) expr.h trie.h zeta.h
	$(CC) $(CFLAGS) $(SRCS) -o $(TARGET) -lm

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET)
