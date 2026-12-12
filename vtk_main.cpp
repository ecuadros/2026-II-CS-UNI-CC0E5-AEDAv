/**
 * @file vtk_main.cpp
 * @ingroup demos
 * @brief Visualización con VTK: grafo con A* y R-Tree en 2D y 3D.
 *
 * - Ventana: `make vtk-run`.
 * - Sin ventana: `./vtk_main --png carpeta` guarda un PNG por dibujo.
 * - Para ParaView: `./vtk_main --vtk carpeta` guarda un `.vtk` por dibujo;
 *   `make paraview-grafo`, `make paraview` y `make paraview-cubos` los abren ya configurados.
 */

#include <vtkAutoInit.h>
/// @cond
VTK_MODULE_INIT(vtkRenderingOpenGL2);
VTK_MODULE_INIT(vtkInteractionStyle);
VTK_MODULE_INIT(vtkRenderingFreeType);
VTK_MODULE_INIT(vtkRenderingContextOpenGL2);
/// @endcond

#include <iostream>
#include <string>
#include <filesystem>
#include <cmath>
#include "containers/graphs/graph.h"
#include "utilities/vtk_graph.h"
#include "containers/trees/r_tree.h"
#include "utilities/vtk_rtree.h"

using namespace std;

/** @brief Costo de una arista: su propio peso. */
TX Identidad(const TX& edge) { return edge; }
/** @brief h = 0: con esta heurística A* es Dijkstra. */
TX SinHeuristica(const string&, const string&) { return 0; }

/**
 * @brief Grafo de ciudades en una malla (1 cuadro = 100 km): A* de Lima a Puno con h = línea recta, y BFS y DFS
 *        desde Lima. En ventana, cada búsqueda se reproduce paso a paso.
 * @param mode `--png`, `--vtk` o vacío (ventana).
 * @param folder Carpeta de salida (con `/` al final) para `--png` y `--vtk`.
 */
void VtkGraphs(const string& mode, const string& folder) {
    Graph<GraphTraits<string, TX>> peru;
    peru.addEdge("Lima", "Ica", 300);           peru.addEdge("Lima", "Huancayo", 310);
    peru.addEdge("Ica", "Arequipa", 700);       peru.addEdge("Huancayo", "Cusco", 600);
    peru.addEdge("Arequipa", "Cusco", 500);     peru.addEdge("Arequipa", "Puno", 290);
    peru.addEdge("Cusco", "Puno", 390);         peru.addEdge("Lima", "Huaraz", 400);
    peru.addEdge("Huaraz", "Trujillo", 300);    peru.addEdge("Trujillo", "Chiclayo", 210);
    peru.addEdge("Trujillo", "San Martin", 500);
    const char* name[] = {"Lima", "Ica", "Huancayo", "Arequipa", "Cusco", "Puno", "Huaraz", "Trujillo", "Chiclayo", "San Martin"};
    const double x[] = {0, 1, 2, 6, 6, 8, 1, 0, 0, 2}, y[] = {5, 3, 5, 0, 3, 1, 8, 10, 12, 11};
    for (size_t i = 0; i < 10; ++i) peru.place(name[i], x[i], y[i]);

    // h = distancia en línea recta (nunca mayor que la carretera: A* sigue dando el camino óptimo)
    auto recta = [&peru](const string& a, const string& b) {
        double ax, ay, bx, by;
        if (!peru.position(a, ax, ay) || !peru.position(b, bx, by)) return TX(0);
        return TX(100 * sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by)));
    };
    Vector<VectorAscTraits<string>> camino, caminoD, cerrados;
    TX costo = 0, costoD = 0;
    size_t expA = 0, expD = 0;
    peru.aStar("Lima", "Puno", Identidad, SinHeuristica, caminoD, costoD, &expD);        // Dijkstra
    peru.aStar("Lima", "Puno", Identidad, recta, camino, costo, &expA, &cerrados);      // A*
    string nota = "Fin: " + to_string(costo) + " km, cerro " + to_string(expA) + " de " + to_string(peru.size()) +
                  " ciudades (Dijkstra cerraria " + to_string(expD) + ")";
    cout << "A* Lima -> Puno: " << nota << "\n";
    if (mode == "--vtk") {
        SaveGraphVtk(peru, folder + "graph_string.vtk", camino, cerrados);
        size_t pasos = SaveSearchStepsVtk(peru, folder + "astar", camino, cerrados);   // animación para ParaView
        cout << "A* paso a paso: " << pasos << " archivos " << folder << "astar_000.vtk ...\n";
    }
    else DrawGraphVtk(peru, "A* Lima -> Puno", folder.empty() ? "" : folder + "graph_string.png",
                      camino, cerrados, nota, 900);   // en ventana: paso a paso, una ciudad cada 0.9 s

    // BFS y DFS desde Lima: el orden en que visitan las ciudades es el guion de la animación
    Vector<VectorAscTraits<string>> ordenBfs, ordenDfs, sinCamino;
    auto anota = [](const string& ciudad, Vector<VectorAscTraits<string>>& orden) { orden.push_back(ciudad, orden.size()); };
    peru.bfs("Lima", anota, ordenBfs);
    peru.dfs("Lima", anota, ordenDfs);
    struct Recorrido {
        const char* name;                              ///< Nombre del archivo y del dibujo.
        string title;                                  ///< Título de la ventana.
        string note;                                   ///< Qué hace el recorrido.
        Vector<VectorAscTraits<string>>& order;        ///< Ciudades en el orden de visita.
        VtkTree tree;                                  ///< Cómo se halla su árbol.
    };
    Recorrido recorridos[] = {
        {"bfs", "BFS desde Lima", "Por niveles con una Queue: primero los vecinos, luego los vecinos de los vecinos", ordenBfs, kBfsTree},
        {"dfs", "DFS desde Lima", "En profundidad (recursivo): baja hasta no poder y recien ahi retrocede", ordenDfs, kDfsTree}};
    for (const Recorrido& r : recorridos) {
        string orden;
        for (size_t i = 0; i < r.order.size(); ++i) orden += (i ? " " : "") + r.order[i].getValue();
        cout << r.title << ": " << orden << "\n";
        if (mode == "--vtk") {
            size_t pasos = SaveSearchStepsVtk(peru, folder + r.name, sinCamino, r.order, r.tree);
            cout << r.title << " paso a paso: " << pasos << " archivos " << folder << r.name << "_000.vtk ...\n";
        }
        else DrawGraphVtk(peru, r.title, folder.empty() ? "" : folder + "graph_" + r.name + ".png",
                          sinCamino, r.order, r.note, 700, r.tree);   // en ventana: una ciudad cada 0.7 s
    }
}

/**
 * @brief R-Tree 2D: mapa de 100 x 100 con puntos y rectángulos (M = 4), vista por niveles y en 3D.
 * @param mode `--png`, `--vtk` o vacío (ventana).
 * @param folder Carpeta de salida (con `/` al final) para `--png` y `--vtk`.
 */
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

    // El mismo árbol en 3D: cada dato es un bloque y cada MBR una caja que envuelve a sus hijos (girar con el mouse)
    if (mode == "--vtk") SaveRTreeBoxesVtk(tree, folder + "rtree_3d.vtk", &zona);
    else DrawRTreeBoxes(tree, "RTree (M = 4) en 3D", folder.empty() ? "" : folder + "rtree_3d.png", &zona);
}

/**
 * @brief R-Tree 3D: objetos de un almacén de 3 pisos (60 x 40 x 30); cada objeto es una caja (M = 4).
 * @param mode `--png`, `--vtk` o vacío (ventana).
 * @param folder Carpeta de salida (con `/` al final) para `--png` y `--vtk`.
 */
void VtkRTree3D(const string& mode, const string& folder) {
    using Tree = RTree<RTreeTraits<string, double, 3>>;
    using Box  = Tree::Box;
    struct Item { const char* name; double x, y, z, dx, dy, dz; };
    const Item almacen[] = {
        // piso 0 (z = 0)
        {"Refri", 2, 2, 0, 6, 6, 10},     {"Lavadora", 12, 3, 0, 6, 6, 7}, {"Cocina", 22, 2, 0, 7, 6, 6},
        {"Sofa", 40, 25, 0, 14, 6, 6},    {"Mesa", 44, 4, 0, 10, 8, 5},    {"Colchon", 5, 27, 0, 14, 9, 3},
        // piso 1 (z = 12)
        {"TV", 3, 5, 12, 9, 2, 6},        {"Microondas", 15, 4, 12, 5, 4, 3}, {"Horno", 23, 5, 12, 6, 5, 5},
        {"Bicicleta", 40, 8, 12, 12, 3, 7}, {"Silla", 48, 28, 12, 4, 4, 6},
        // piso 2 (z = 24)
        {"Laptop", 4, 6, 24, 4, 3, 1},    {"Monitor", 12, 27, 24, 6, 2, 4}, {"Impresora", 22, 27, 24, 5, 4, 3},
        {"Consola", 34, 6, 24, 4, 3, 2},  {"Parlante", 45, 7, 24, 3, 3, 5}, {"Licuadora", 52, 28, 24, 3, 3, 5},
        {"Ventilador", 32, 30, 24, 4, 4, 6}};
    Tree tree(4);
    for (const Item& it : almacen)
        tree.insert(Box(it.x, it.y, it.z, it.x + it.dx, it.y + it.dy, it.z + it.dz), it.name);
    cout << "RTree 3D: " << tree.size() << " objetos, altura " << tree.height() << "\n";
    tree.print_tree(cout);

    Box zona(0, 0, 11, 30, 20, 20);   // piso 1 (z de 11 a 20), lado izquierdo
    cout << "Busqueda en " << zona << ": ";
    tree.search(zona, [](const Tree::value_type& e) { cout << e.value << " "; });
    cout << "\n";
    if (mode == "--vtk") SaveRTreeBoxesVtk(tree, folder + "rtree_cubos.vtk", &zona);
    else DrawRTreeBoxes(tree, "RTree 3D (M = 4): almacen de 3 pisos", folder.empty() ? "" : folder + "rtree_cubos.png", &zona);
}

/** @brief Dibuja el grafo y los R-Tree; `argv[1]` = `--png` o `--vtk`, `argv[2]` = carpeta de salida. */
int main(int argc, char** argv) {
    // --png carpeta: un PNG por dibujo · --vtk carpeta: un .vtk por dibujo · sin nada: ventanas
    string mode   = argc > 2 ? string(argv[1]) : "";
    string folder = (mode == "--png" || mode == "--vtk") ? string(argv[2]) + "/" : "";
    error_code error;
    if (!folder.empty() && !filesystem::create_directories(folder, error) && error) {
        cout << "no se puede crear " << folder << ": " << error.message() << "\n";
        return 1;
    }
    VtkGraphs(mode, folder);
    VtkRTree(mode, folder);
    VtkRTree3D(mode, folder);
    if (mode == "--vtk") cout << "Archivos .vtk en " << folder << " (abrir con: paraview archivo.vtk)\n";
    return 0;
}
