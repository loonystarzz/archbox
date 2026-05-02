CC = gcc
CFLAGS = -Wall -Wextra -O2 -std=c11
TARGET = archbox
SRCS = archbox.c json.c
OBJS = $(SRCS:.c=.o)

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)

install: $(TARGET)
	sudo ./install.sh

.PHONY: all clean install
