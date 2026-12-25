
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

.PHONY: all run clean deney3 deney5 deneyler

# Projeyi derle
all: $(TARGET)

$(TARGET): $(SRCS) $(HEADERS)
	$(CC) $(CFLAGS) $(SRCS) -o $(TARGET)

# Projeyi calistir
run: $(TARGET)
	./$(TARGET)

# --- Kilitlenme deneyleri (Kisi 2) ---
# Yapilandirma ayristiricisi hazir olana kadar tests/deney.c kullanilir.
LIB_SRCS = $(filter-out src/main.c,$(SRCS))

deney: tests/deney.c $(LIB_SRCS) $(HEADERS)
	$(CC) $(CFLAGS) -Isrc tests/deney.c $(LIB_SRCS) -o deney

# Her deney 60 sn surer; terminal ciktisi logs/ altina da kaydedilir
deney3: deney
	mkdir -p logs
	./deney 3 60 --sessiz | tee logs/experiment3_terminal.txt

deney5: deney
	mkdir -p logs
	./deney 5 60 --sessiz | tee logs/experiment5_terminal.txt

deneyler: deney3 deney5

# Derlenen dosyalari temizle
clean:
	rm -f $(TARGET) deney *.o
