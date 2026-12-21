
# Derleyici ve derleme ayarlari
CC = gcc
CFLAGS = -Wall -Wextra -pthread -g

# Calistirilabilir dosyanin adi
TARGET = proje

# Kaynak kod dosyalari
SRCS = src/main.c \
       src/buffer.c \
       src/producer.c \
       src/consumer.c \
       src/monitor.c \
       src/deadlock.c \
       src/logger.c \
       src/common/utils.c

HEADERS = src/buffer.h \
          src/worker.h \
          src/monitor.h \
          src/deadlock.h \
          src/logger.h \
          src/common/utils.h

.PHONY: all run clean

# Projeyi derle
all: $(TARGET)

$(TARGET): $(SRCS) $(HEADERS)
	$(CC) $(CFLAGS) $(SRCS) -o $(TARGET)

# Projeyi calistir
run: $(TARGET)
	./$(TARGET)

# Derlenen dosyalari temizle
clean:
	rm -f $(TARGET) *.o
