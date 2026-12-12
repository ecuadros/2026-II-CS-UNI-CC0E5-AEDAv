/**
 * @file demo_graph.cpp
 * @ingroup demos
 * @brief Grafo: BFS, DFS, Dijkstra y A* con distintas funciones de costo.
 */

#include "demo_utils.h"

/** @brief Imprime un valor seguido de un espacio (para `bfs` y `dfs`). */
template <typename T>
void PrintValue(const T& value, ostream& os) {
    os << value << " ";
}

/** @brief Recorridos BFS y DFS desde `start`. */
template <typename Graph>
void TestGraphTraversal(const Graph& graph, const typename Graph::Vertex& start) {
    cout << "BFS desde " << start << ": ";
    graph.bfs(start, PrintValue<typename Graph::Vertex>, cout);
    cout << "\nDFS desde " << start << ": ";
    graph.dfs(start, PrintValue<typename Graph::Vertex>, cout);
    cout << endl;
}

/** @brief Costo de una arista: su propio peso (para A*). */
template <typename T>
T Identidad(const T& edge) { return edge; }

/** @brief h = 0: con esta heurística A* es Dijkstra. */
template <typename V>
TX SinHeuristica(const V&, const V&) { return 0; }

/** @brief Posición de una ciudad, en km. */
struct Punto {
    double x;   ///< Este-oeste, en km.
    double y;   ///< Norte-sur, en km.
};

/** @brief Distancia en línea recta, truncada: nunca sobreestima (heurística admisible). */
TX DistanciaKm(const Punto& a, const Punto& b) {
    double dx = a.x - b.x, dy = a.y - b.y;
    return (TX)sqrt(dx * dx + dy * dy);  // se trunca: nunca sobreestima
}

/** @brief Arista con dos datos: la prioridad la decide la función de costo. */
struct Tramo {
    TX km;        ///< Distancia.
    TX minutos;   ///< Tiempo de viaje.
};
/** @brief Escribe `km/min`. */
ostream& operator<<(ostream& os, const Tramo& t) { return os << t.km << "km/" << t.minutos << "min"; }
TX PorKm(const Tramo& t)      { return t.km; }        ///< Costo = km.
TX PorMinutos(const Tramo& t) { return t.minutos; }   ///< Costo = minutos.

/** @brief Ejecuta A* e imprime el camino, el costo y cuántos vértices expandió. */
template <typename Graph, typename CostFunc, typename Heuristic>
void TestAStar(const Graph& graph, const typename Graph::Vertex& from, const typename Graph::Vertex& to,
               CostFunc costo, Heuristic h, const string& name) {
    Vector<VectorAscTraits<typename Graph::Vertex>> path;
    TX total = 0;
    size_t expanded = 0;
    cout << name << " " << from << " -> " << to << ": ";
    if (!graph.aStar(from, to, costo, h, path, total, &expanded)) {
        cout << "no hay camino (expandio " << expanded << " vertices)\n";
        return;
    }
    for (size_t i = 0; i < path.size(); ++i)
        cout << (i ? " -> " : "") << path[i].getValue();
    cout << "  | costo " << total << " | expandio " << expanded << " vertices\n";
}

/** @brief Información básica de un grafo: aristas, vértices, copia y lectura desde archivo. */
template <typename Graph>
void TestGraph(Graph& graph, const string& name, const string& filename) {
    cout << name << (graph.directed() ? " (dirigido)" : " (no dirigido)")
         << ": " << graph.size() << " vertices, " << graph.edges() << " aristas\n";
    graph.print_graph(cout);
    cout << "operator<<: " << graph << endl;
    TestReadFile(graph, name, filename);
    {
        Graph loaded(!graph.directed());  // se crea al revés: la lectura debe corregirlo
        ifstream in(OUTPUT_DIR_PATH / filename);
        in >> loaded;
        cout << "Leido conserva dirigido: " << (loaded.directed() == graph.directed() ? "si" : "no")
             << ", aristas " << loaded.edges() << endl;
    }

    Graph copy(graph);
    Graph moved(std::move(copy));
    cout << "Copia movida: " << moved.size() << " vertices, " << moved.edges()
         << " aristas; origen: " << copy.size() << " vertices\n\n";
}

void DemoGraph() {
    cout << styled(" █ Pruebas para Graph ").pure_black().bg_bright_yellow() << "\n\n";
    Graph<GraphTraits<string, TX, int>> peru;
    peru.addEdge("Lima", "Ica", 300);
    peru.addEdge("Lima", "Huancayo", 310);
    peru.addEdge("Ica", "Arequipa", 700);
    peru.addEdge("Huancayo", "Cusco", 600);
    peru.addEdge("Arequipa", "Cusco", 500);
    peru.addEdge("Arequipa", "Puno", 290);
    peru.addEdge("Cusco", "Puno", 390);
    peru.addVertex("San Martin");  // vértice aislado: grafo no conexo
    TestGraph(peru, "Graph<string, int>", "graph_string.txt");
    TestGraphTraversal(peru, string("Lima"));
    TestGraphTraversal(peru, string("San Martin"));
    cout << "BFS desde Tacna (no existe): "
         << (peru.bfs(string("Tacna"), PrintValue<string>, cout) ? "true" : "false") << "\n\n";

    // Heurística euclidiana: coordenadas aproximadas en km (longitud * 108.6, latitud * 111)
    HashTable<HashTableTraits<string, Punto>> pos;
    pos["Lima"]       = Punto{-77.04 * 108.6, -12.05 * 111};
    pos["Ica"]        = Punto{-75.73 * 108.6, -14.07 * 111};
    pos["Huancayo"]   = Punto{-75.21 * 108.6, -12.07 * 111};
    pos["Arequipa"]   = Punto{-71.54 * 108.6, -16.41 * 111};
    pos["Cusco"]      = Punto{-71.97 * 108.6, -13.53 * 111};
    pos["Puno"]       = Punto{-70.02 * 108.6, -15.84 * 111};
    pos["San Martin"] = Punto{-76.36 * 108.6,  -6.49 * 111};
    auto euclidiana = [&pos](const string& a, const string& b) {
        Punto p{0, 0}, q{0, 0};
        pos.find(a, p);
        pos.find(b, q);
        return DistanciaKm(p, q);
    };
    TestAStar(peru, string("Lima"), string("Puno"), Identidad<TX>, SinHeuristica<string>, "Dijkstra");
    TestAStar(peru, string("Lima"), string("Puno"), Identidad<TX>, euclidiana, "A*      ");
    TestAStar(peru, string("Lima"), string("San Martin"), Identidad<TX>, euclidiana, "A*      ");
    TestAStar(peru, string("Lima"), string("Lima"), Identidad<TX>, euclidiana, "A*      ");
    cout << endl;

    Graph<GraphTraits<TX, TX, int>> numbers(true);
    numbers.addEdge(1, 2, 7);
    numbers.addEdge(1, 3, 9);
    numbers.addEdge(2, 4, 10);
    numbers.addEdge(3, 4, 2);
    numbers.addEdge(4, 1, 5);
    TestGraph(numbers, "Graph<int, int>", "graph_int.txt");
    TestGraphTraversal(numbers, 1);
    TestGraphTraversal(numbers, 4);
    TestAStar(numbers, 1, 4, Identidad<TX>, SinHeuristica<TX>, "Dijkstra");
    TestAStar(numbers, 4, 3, Identidad<TX>, SinHeuristica<TX>, "Dijkstra");
    cout << endl;

    // Mismo grafo, distinta prioridad: la ruta más corta no es la más rápida
    Graph<GraphTraits<string, Tramo, int>> rutas;
    rutas.addEdge("A", "B", Tramo{100, 120});
    rutas.addEdge("B", "D", Tramo{100, 120});
    rutas.addEdge("A", "C", Tramo{150, 60});
    rutas.addEdge("C", "D", Tramo{150, 60});
    cout << "Graph<string, Tramo>:\n";
    rutas.print_graph(cout);
    TestAStar(rutas, string("A"), string("D"), PorKm, SinHeuristica<string>, "Por km     ");
    TestAStar(rutas, string("A"), string("D"), PorMinutos, SinHeuristica<string>, "Por minutos");
}
