CXX = g++
CXXFLAGS = -std=c++17 -pthread 
EXEC = bin/path-tracer
SRC_DIR := ./src
OBJ_DIR := ./obj
SRC_FILES := $(wildcard $(SRC_DIR)/*.cpp)
OBJ_FILES := $(patsubst $(SRC_DIR)/%.cpp,$(OBJ_DIR)/%.o,$(SRC_FILES))

all: CXXFLAGS += -O2
all: $(EXEC)
debug: CXXFLAGS += -g
debug: $(EXEC)

$(EXEC): $(OBJ_FILES)
	$(CXX) $(CXXFLAGS) $(OBJ_FILES) -o $(EXEC)

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.cpp
	$(CXX) -c $(CXXFLAGS) $< -o $@

clean:
	rm -f obj/*
	rm -f bin/*
