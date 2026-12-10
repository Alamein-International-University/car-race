CC      = gcc
CFLAGS  = -std=c11 -Wall -Wextra -pedantic -O2 -Iinclude -pthread
LDFLAGS = -pthread

COMMON_SRCS = src/race_state.c src/car_thread.c src/weather_thread.c src/renderer.c
BIN_DIR     = bin

.PHONY: all run test clean

all: $(BIN_DIR)/race $(BIN_DIR)/test_suite

$(BIN_DIR):
	mkdir -p $(BIN_DIR)

$(BIN_DIR)/race: $(COMMON_SRCS) src/main.c include/race.h | $(BIN_DIR)
	$(CC) $(CFLAGS) $(COMMON_SRCS) src/main.c -o $@ $(LDFLAGS)

$(BIN_DIR)/test_suite: $(COMMON_SRCS) src/test_suite.c include/race.h | $(BIN_DIR)
	$(CC) $(CFLAGS) $(COMMON_SRCS) src/test_suite.c -o $@ $(LDFLAGS)

run: $(BIN_DIR)/race
	./$(BIN_DIR)/race

test: $(BIN_DIR)/test_suite
	./$(BIN_DIR)/test_suite

clean:
	rm -rf $(BIN_DIR)