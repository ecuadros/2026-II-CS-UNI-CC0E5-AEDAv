CXX      := g++
CXXFLAGS := -std=c++23 -Wall -Wextra -Wno-unused-parameter
TARGET   := main
SRCS     := main.cpp \
            demos/demo_linear.cpp \
            demos/demo_trees.cpp \
            demos/demo_bplus.cpp \
            demos/demo_graph.cpp \
            demos/demo_rtree.cpp \
            demos/demo_audit.cpp

.PHONY: all run clean

all: $(TARGET)

$(TARGET): $(SRCS)
	$(CXX) $(CXXFLAGS) $(SRCS) -o $(TARGET)

run: all
	./$(TARGET)

clean:
	rm -f $(TARGET)
