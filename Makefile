CXX      := g++
CXXFLAGS := -std=c++23 -Wall -Wextra
TARGET   := main
SRCS     := main.cpp Demos.cpp containers/visual/Tui.cpp

.PHONY: all run test clean doxygen view

all: $(TARGET)

$(TARGET): $(SRCS) $(wildcard demos/*.cpp) $(shell find . -name "*.h")
	$(CXX) $(CXXFLAGS) $(SRCS) -o $(TARGET)

run: all
	./$(TARGET)

test: all
	./$(TARGET)

view: all
	./$(TARGET) graph rtree
	paraview --script=view_vtk.py

doxygen:
	mkdir -p build/doxygen
	doxygen Doxyfile

clean:
	rm -f $(TARGET)
