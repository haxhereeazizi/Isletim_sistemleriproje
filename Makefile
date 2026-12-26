# Derleyici ve derleme ayarlari
CC = gcc
CFLAGS = -Wall -Wextra -pthread -g

# Calistirilabilir dosyanin adi
TARGET = proje

# Ana program disindaki moduller (test surucusu de bunlari kullanir)
LIB_SRCS = src/config.c \
           src/buffer.c \
           src/producer.c \
           src/consumer.c \
           src/monitor.c \
           src/deadlock.c \
           src/logger.c \
           src/performance.c \
           src/common/utils.c

HEADERS = $(wildcard src/*.h src/common/*.h)

# Deney sonuclarinin toplandigi dosya
CSV = logs/performance.csv

.PHONY: all run clean deneyler deney1 deney2 deney3 deney4 deney5 deney5x

# Projeyi derle
all: $(TARGET)

$(TARGET): src/main.c $(LIB_SRCS) $(HEADERS)
	$(CC) $(CFLAGS) src/main.c $(LIB_SRCS) -o $(TARGET)

# Ornek yapilandirmayla calistir. Baska dosya icin: make run CONFIG=dosya
CONFIG = configs/ornek.txt
run: $(TARGET)
	./$(TARGET) $(CONFIG)

# Her deney 60 sn surer; terminal ciktisi logs/ altina da kaydedilir
deney1 deney2 deney3 deney4 deney5: deney%: $(TARGET)
	mkdir -p logs
	./$(TARGET) configs/experiment$*.txt --sessiz --csv $(CSV) > logs/experiment$*_terminal.txt
	cat logs/experiment$*_terminal.txt

# Bes deneyi sirayla calistirir (yaklasik 5 dakika)
deneyler: $(TARGET)
	rm -f $(CSV)
	$(MAKE) deney1
	$(MAKE) deney2
	$(MAKE) deney3
	$(MAKE) deney4
	$(MAKE) deney5

# Tespit dogrulama testi: Deney 5'in saf A tuketicisi olmayan hali
deney: tests/deney.c $(LIB_SRCS) $(HEADERS)
	$(CC) $(CFLAGS) -Isrc tests/deney.c $(LIB_SRCS) -o deney

deney5x: deney
	mkdir -p logs
	./deney 5x 60 --sessiz > logs/experiment5x_terminal.txt
	cat logs/experiment5x_terminal.txt

# Derlenen dosyalari temizle
clean:
	rm -f $(TARGET) deney *.o
