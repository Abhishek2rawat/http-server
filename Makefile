# Compiler
CC = clang

# Compiler flags
CFLAGS = -Wall -Wextra -g

# Source files
SRC = src/server.c

TARGET = server

# Default target
all: $(TARGET)

# Compile the project
$(TARGET): $(SRC)
	$(CC) $(CFLAGS) $(SRC) -o $(TARGET)

# Clean generated files
clean:
	rm -f $(TARGET)
	rm -rf $(TARGET).dSYM

.PHONY: all clean