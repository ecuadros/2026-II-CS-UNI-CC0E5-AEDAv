CXX        := g++
CXXFLAGS   := -std=c++23
TARGET     := main
SRCS       := main.cpp explorer.cpp $(wildcard demos/*.cpp)
PR_OUT     := tmp/pr_comment.md
PR_SCRIPT  := scripts/gen_pr_comment.sh
DOCS_PORT  ?= 8000

# VTK (objetivo aparte: make vtk / make vtk-run)
VTK_VER    ?= 9.5
VTK_INC    := -I/usr/include/vtk-$(VTK_VER)
VTK_MODS   := CommonCore vtksys CommonDataModel CommonExecutionModel FiltersSources \
              RenderingCore RenderingOpenGL2 RenderingFreeType InteractionStyle IOImage \
              InfovisCore InfovisLayout ViewsCore ViewsInfovis \
              RenderingLabel RenderingContextOpenGL2 FiltersGeneral FiltersCore IOLegacy IOCore
VTK_LIBS   := $(foreach m,$(VTK_MODS),$(if $(filter vtksys,$(m)),-lvtksys-$(VTK_VER),-lvtk$(m)-$(VTK_VER)))
VTK_TARGET := vtk_main
VTK_SRCS   := vtk_main.cpp

.PHONY: all run explorar pr docs clean vtk vtk-run paraview paraview-cubos paraview-grafo paraview-astar paraview-bfs paraview-dfs

all: clean $(TARGET) run

$(TARGET): $(SRCS) $(wildcard demos/*.h)
	$(CXX) $(CXXFLAGS) $(SRCS) -o $(TARGET)

run: $(TARGET)
	./$(TARGET)

explorar: $(TARGET)
	./$(TARGET) --explorar

$(VTK_TARGET): $(VTK_SRCS) utilities/vtk_graph.h utilities/vtk_rtree.h
	$(CXX) $(CXXFLAGS) $(VTK_INC) $(VTK_SRCS) -o $(VTK_TARGET) $(VTK_LIBS)

vtk: $(VTK_TARGET)

vtk-run: $(VTK_TARGET)
	./$(VTK_TARGET)

# R-Tree 3D en ParaView, ya con los colores del archivo (sin MPI y por X11: así abre en Wayland)
paraview: $(VTK_TARGET)
	./$(VTK_TARGET) --vtk carpeta > /dev/null
	QT_QPA_PLATFORM=xcb paraview --no-mpi --script=scripts/paraview_rtree.py

# Grafo con el camino de A* en ParaView (vista de arriba, con nombres)
paraview-grafo: $(VTK_TARGET)
	./$(VTK_TARGET) --vtk carpeta > /dev/null
	QT_QPA_PLATFORM=xcb paraview --no-mpi --script=scripts/paraview_grafo.py

# A*, BFS o DFS paso a paso en ParaView: un archivo por ciudad; ▶ (Play) reproduce el recorrido
paraview-astar paraview-bfs paraview-dfs: $(VTK_TARGET)
	./$(VTK_TARGET) --vtk carpeta > /dev/null
	GRAFO_VTK="carpeta/$(subst paraview-,,$@)_*.vtk" QT_QPA_PLATFORM=xcb paraview --no-mpi --script=scripts/paraview_grafo.py

# R-Tree 3D de verdad (cubos con x, y, z) en ParaView
paraview-cubos: $(VTK_TARGET)
	./$(VTK_TARGET) --vtk carpeta > /dev/null
	RTREE_VTK=carpeta/rtree_cubos.vtk QT_QPA_PLATFORM=xcb paraview --no-mpi --script=scripts/paraview_rtree.py

pr:
	@bash $(PR_SCRIPT) README.md $(PR_OUT)

docs:
	@mkdir -p build/docs
	doxygen Doxyfile
	@echo ""
	@echo "Documentacion generada. Abre: http://localhost:$(DOCS_PORT)"
	@echo "Presiona Ctrl+C para detener el servidor."
	@python3 -m http.server $(DOCS_PORT) -d build/docs/html

clean:
	rm -rf $(TARGET) $(VTK_TARGET) tmp build/docs
	@clear 2>/dev/null || printf "\033c"
