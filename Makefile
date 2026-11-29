# Compiler
CC = gcc

# Compiler flags
CFLAGS = -Wall -O3

# Directories
SRC_DIR = src
TEST_DIR = tests
BUILD_DIR = build

# Source files
SRCS = $(SRC_DIR)/Attack.c \
       $(SRC_DIR)/Board.c \
       $(SRC_DIR)/Evaluate.c \
       $(SRC_DIR)/Magic.c \
       $(SRC_DIR)/Main.c \
       $(SRC_DIR)/MoveGen.c \
       $(SRC_DIR)/MovePicker.c \
       $(SRC_DIR)/PieceSquareTable.c \
       $(SRC_DIR)/Search.c \
       $(SRC_DIR)/Transposition.c \
       $(SRC_DIR)/Utils.c \
       $(SRC_DIR)/Zobrist.c \
       $(SRC_DIR)/uci.c \
       $(TEST_DIR)/Perft.c

# Object files placed under build
OBJS = $(SRCS:%.c=$(BUILD_DIR)/%.o)

# Output executable
TARGET = viaje_engine

all: $(TARGET)

$(TARGET): $(OBJS)
	@$(CC) $(CFLAGS) $(OBJS) -o $(TARGET) -lm

# Compile *.c → build/*.o
$(BUILD_DIR)/%.o: %.c | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@

# Ensure build exists
$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

# Test executable: every engine object except Main.o, plus the test runner's own main()
TEST_TARGET = run_tests
TEST_OBJS = $(filter-out $(BUILD_DIR)/$(SRC_DIR)/Main.o,$(OBJS)) $(BUILD_DIR)/$(TEST_DIR)/TestPerft.o

$(TEST_TARGET): $(TEST_OBJS)
	@$(CC) $(CFLAGS) $(TEST_OBJS) -o $(TEST_TARGET) -lm

test: $(TEST_TARGET)
	./$(TEST_TARGET)

clean:
	@rm -rf $(BUILD_DIR) $(TARGET) $(TEST_TARGET)

run: $(TARGET)
	./$(TARGET)

.PHONY: all clean run test
