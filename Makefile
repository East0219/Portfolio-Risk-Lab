CXX := g++
CPPFLAGS := -Iinclude
CXXFLAGS := -std=c++20 -O2 -Wall -Wextra -Wpedantic -MMD -MP
CPPFLAGS += -DRISKTREE_BUILD_FLAGS='"$(CXXFLAGS)"'
LDFLAGS :=
LDLIBS :=

ifeq ($(OS),Windows_NT)
EXEEXT := .exe
endif

TARGET := risktree$(EXEEXT)
TEST_TARGET := build/risktree_tests$(EXEEXT)
CORE_SOURCES := $(filter-out src/main.cpp src/AppController.cpp,$(wildcard src/*.cpp))
APP_SOURCES := $(wildcard src/*.cpp) $(wildcard src/ui/*.cpp)
APP_OBJECTS := $(patsubst %.cpp,build/%.o,$(APP_SOURCES))
CORE_OBJECTS := $(patsubst %.cpp,build/%.o,$(CORE_SOURCES))
TEST_OBJECTS := $(patsubst %.cpp,build/%.o,$(wildcard tests/*.cpp))
STUDENT_ID ?= STUDENT_ID
PACKAGE := Project_$(STUDENT_ID).tar.gz

.PHONY: all test benchmark clean package
all: $(TARGET)

$(TARGET): $(APP_OBJECTS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

build/%.o: %.cpp
	mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(TEST_TARGET): $(CORE_OBJECTS) $(TEST_OBJECTS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

test: $(TEST_TARGET)
	./$(TEST_TARGET)

benchmark: $(TARGET)
	./$(TARGET) --benchmark

clean:
	rm -rf build $(TARGET)

package:
	@test -f third_party/ftxui/ftxui.hpp || { echo "Missing FTXUI header"; exit 1; }
	@test -f third_party/ftxui/ftxui.cpp || { echo "Missing FTXUI source"; exit 1; }
	@test -f third_party/ftxui/LICENSE || { echo "Missing FTXUI license"; exit 1; }
	tar -czf "$(PACKAGE)" Makefile README.md src include tests data third_party
	@test $$(wc -c < "$(PACKAGE)") -le 10000000 || { echo "Package exceeds 10 MB"; exit 1; }

-include $(APP_OBJECTS:.o=.d) $(TEST_OBJECTS:.o=.d)
