/**
 * @file vtk_main.cpp
 * @ingroup demos
 * @brief Visualización con VTK de los grafos y del R-Tree.
 *
 * Compilar: make vtk    Ejecutar: make vtk-run
 * Sin ventana: ./vtk_main --png carpeta   (guarda un PNG por dibujo)
 * Para ParaView: ./vtk_main --vtk carpeta  (guarda un archivo .vtk por dibujo)
 */

#include <vtkAutoInit.h>
VTK_MODULE_INIT(vtkRenderingOpenGL2);
VTK_MODULE_INIT(vtkInteractionStyle);
VTK_MODULE_INIT(vtkRenderingFreeType);
VTK_MODULE_INIT(vtkRenderingContextOpenGL2);

#include <iostream>
#include <string>
#include <filesystem>
#include "containers/graphs/graph.h"
#include "utilities/vtk_graph.h"
#include "containers/trees/r_tree.h"
#include "utilities/vtk_rtree.h"

using namespace std;

TX Identidad(const TX& edge) { return edge; }
template <typename V>
TX SinHeuristica(const V&, const V&) { return 0; }

// Calcula el camino con A* (h = 0) e imprime su costo
template <typename Graph>
Vector<VectorAscTraits<typename Graph::Vertex>> Camino(const Graph& graph, const typename Graph::Vertex& from,
                                                      const typename Graph::Vertex& to) {
    Vector<VectorAscTraits<typename Graph::Vertex>> path;
    TX total = 0;
    if (graph.aStar(from, to, Identidad, SinHeuristica<typename Graph::Vertex>, path, total))
        cout << "Camino " << from << " -> " << to << ": costo " << total << "\n";
    return path;
}

// Grafos con el camino de A* resaltado
void VtkGraphs(const string& mode, const string& folder) {
    Graph<GraphTraits<string, TX>> peru;
    peru.addEdge("Lima", "Ica", 300);
    peru.addEdge("Lima", "Huancayo", 310);
    peru.addEdge("Ica", "Arequipa", 700);
    peru.addEdge("Huancayo", "Cusco", 600);
    peru.addEdge("Arequipa", "Cusco", 500);
    peru.addEdge("Arequipa", "Puno", 290);
    peru.addEdge("Cusco", "Puno", 390);
    peru.addVertex("San Martin");
    auto caminoPeru = Camino(peru, string("Lima"), string("Puno"));
    if (mode == "--vtk") SaveGraphVtk(peru, folder + "graph_string.vtk", caminoPeru);
    else DrawGraphVtk(peru, "Graph<string, int>: Lima -> Puno", folder.empty() ? "" : folder + "graph_string.png",
                      caminoPeru);

    Graph<GraphTraits<TX, TX>> numbers(true);
    numbers.addEdge(1, 2, 7);
    numbers.addEdge(1, 3, 9);
    numbers.addEdge(2, 4, 10);
    numbers.addEdge(3, 4, 2);
    numbers.addEdge(4, 1, 5);
    auto caminoNumbers = Camino(numbers, 4, 3);
    if (mode == "--vtk") SaveGraphVtk(numbers, folder + "graph_int.vtk", caminoNumbers);
    else DrawGraphVtk(numbers, "Graph<int, int>: 4 -> 3", folder.empty() ? "" : folder + "graph_int.png",
                      caminoNumbers);
}

// R-Tree: mapa de 100 x 100 con puntos y rectángulos (M = 4)
void VtkRTree(const string& mode, const string& folder) {
    using Tree = RTree<RTreeTraits<string, double>>;
    using Box  = Tree::Box;
    Tree tree(4);
    tree.insert(Box(10, 80), "Colegio");     tree.insert(Box(25, 70), "Hospital");
    tree.insert(Box(40, 85), "Mercado");     tree.insert(Box(15, 55), "Banco");
    tree.insert(Box(70, 80), "Comisaria");   tree.insert(Box(85, 90), "Biblioteca");
    tree.insert(Box(60, 60), "Cine");        tree.insert(Box(90, 65), "Farmacia");
    tree.insert(Box(20, 20), "Grifo");       tree.insert(Box(35, 30), "Panaderia");
    tree.insert(Box(75, 25), "Museo");       tree.insert(Box(50, 5, 70, 20), "Estadio");
    tree.insert(Box(45, 35, 60, 50), "Parque");      tree.insert(Box(5, 30, 18, 45), "Lago");
    tree.insert(Box(78, 40, 95, 55), "Universidad"); tree.insert(Box(50, 75), "Plaza");
    tree.insert(Box(55, 78), "Iglesia");     tree.insert(Box(30, 50), "Teatro");
    tree.insert(Box(80, 10), "Hotel");       tree.insert(Box(88, 5, 99, 30), "Aeropuerto");
    cout << "RTree: " << tree.size() << " lugares, altura " << tree.height() << "\n";
    tree.print_tree(cout);

    Box zona(0, 50, 50, 100);
    if (mode == "--vtk") SaveRTreeVtk(tree, folder + "rtree.vtk", &zona);
    else DrawRTreeVtk(tree, "RTree (M = 4): niveles y busqueda", folder.empty() ? "" : folder + "rtree.png", &zona);
}

int main(int argc, char** argv) {
    // --png carpeta: un PNG por dibujo · --vtk carpeta: un .vtk por dibujo · sin nada: ventanas
    string mode   = argc > 2 ? string(argv[1]) : "";
    string folder = (mode == "--png" || mode == "--vtk") ? string(argv[2]) + "/" : "";
    if (!folder.empty()) filesystem::create_directories(folder);
    VtkGraphs(mode, folder);
    VtkRTree(mode, folder);
    if (mode == "--vtk") cout << "Archivos .vtk en " << folder << " (abrir con: paraview archivo.vtk)\n";
    return 0;
}
