CC = gcc
CFLAGS = -Wall -Wextra -std=gnu11
LDFLAGS = -lpthread -lrt

TARGET = terminal
SRC = terminal.c utils.c scheduler.c
OBJ = $(SRC:.c=.o)

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CC) $(CFLAGS) -o $(TARGET) $(OBJ) $(LDFLAGS)

%.o: %.c terminal.h
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(TARGET) $(OBJ) *.txt

run: $(TARGET)
	./$(TARGET) -n 10 -e 3 -m 3 -q 3
