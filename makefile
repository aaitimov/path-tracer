CC = g++
CC_FLAGS = -std=c++17 -w
EXEC = bin/path-tracer
SRC_DIR := ./src
OBJ_DIR := ./obj
SRC_FILES := $(wildcard $(SRC_DIR)/*.cpp)
OBJ_FILES := $(patsubst $(SRC_DIR)/%.cpp,$(OBJ_DIR)/%.o,$(SRC_FILES))

all: $(EXEC)
debug: CC_FLAGS += -g
debug: $(EXEC)

$(EXEC): $(OBJ_FILES)
	$(CC) $(OBJ_FILES) -o $(EXEC)

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.cpp
	$(CC) -c $(CC_FLAGS) $< -o $@

clean:
	rm -f obj/*
	rm -f bin/*
