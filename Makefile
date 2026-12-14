CC = gcc
CFLAGS = -Wall -Wextra
TARGET = enseash
SRC = enseash.c

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) $(SRC) -o $(TARGET)

clean:
	rm -f $(TARGET)