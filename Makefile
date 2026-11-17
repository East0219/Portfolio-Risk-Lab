CXX := g++
CPPFLAGS := -Iinclude -Ithird_party/ftxui
CXXFLAGS := -std=c++20 -O2 -Wall -Wextra -Wpedantic -MMD -MP
CPPFLAGS += -DRISKTREE_BUILD_FLAGS='"$(CXXFLAGS)"'
LDFLAGS :=
LDLIBS := -pthread

ifeq ($(OS),Windows_NT)
EXEEXT := .exe
CPPFLAGS += -DUNICODE -D_UNICODE -DNOMINMAX
endif

TARGET := risktree$(EXEEXT)
BENCHMARK_TARGET := build/risktree_benchmark$(EXEEXT)
TEST_TARGET := build/risktree_tests$(EXEEXT)
CORE_SOURCES := $(filter-out src/main.cpp,$(wildcard src/*.cpp)) $(wildcard src/ui/*.cpp)
APP_SOURCES := $(filter-out src/BenchmarkRunner.cpp,$(wildcard src/*.cpp)) $(wildcard src/ui/*.cpp)
BENCHMARK_SOURCES := tools/benchmark_main.cpp src/BenchmarkRunner.cpp src/LinearRiskCalculator.cpp src/SegmentTree.cpp src/PriceSeries.cpp
BENCHMARK_OBJECTS := $(patsubst %.cpp,build/%.o,$(BENCHMARK_SOURCES))
APP_OBJECTS := $(patsubst %.cpp,build/%.o,$(APP_SOURCES))
FTXUI_OBJECT := build/third_party/ftxui/ftxui.o
CORE_OBJECTS := $(patsubst %.cpp,build/%.o,$(CORE_SOURCES))
TEST_OBJECTS := $(patsubst %.cpp,build/%.o,$(wildcard tests/*.cpp))
STUDENT_ID ?= STUDENT_ID
PACKAGE := Project_$(STUDENT_ID).tar.gz

.PHONY: all test benchmark clean package
all: $(TARGET)

$(TARGET): $(APP_OBJECTS) $(FTXUI_OBJECT)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

build/%.o: %.cpp
	mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(TEST_TARGET): $(CORE_OBJECTS) $(TEST_OBJECTS) $(FTXUI_OBJECT)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

test: $(TEST_TARGET)
	./$(TEST_TARGET)

$(BENCHMARK_TARGET): $(BENCHMARK_OBJECTS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

benchmark: $(BENCHMARK_TARGET)
	./$(BENCHMARK_TARGET)

clean:
	rm -rf build $(TARGET)

package:
	@test -f third_party/ftxui/ftxui.hpp || { echo "Missing FTXUI header"; exit 1; }
	@test -f third_party/ftxui/ftxui.cpp || { echo "Missing FTXUI source"; exit 1; }
	@test -f third_party/ftxui/LICENSE || { echo "Missing FTXUI license"; exit 1; }
	tar -czf "$(PACKAGE)" Makefile README.md src include tools tests data third_party
	@test $$(wc -c < "$(PACKAGE)") -le 10000000 || { echo "Package exceeds 10 MB"; exit 1; }

-include $(CORE_OBJECTS:.o=.d) $(BENCHMARK_OBJECTS:.o=.d) $(TEST_OBJECTS:.o=.d) $(FTXUI_OBJECT:.o=.d)
