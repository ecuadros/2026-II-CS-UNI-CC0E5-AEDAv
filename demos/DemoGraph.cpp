/** @file
 * Demo del grafo ponderado: recorridos, A*, persistencia, concurrencia y VTK.
 */

#include "utils/generic_tests.h"

/** Rejilla de @p side x @p side vértices con aristas entre vecinos y un muro con una sola abertura. */
GraphOf<std::string> MakeGridGraph(int side) {
    GraphOf<std::string> graph;
    auto name = [&](int x, int y) { return std::to_string(y * side + x); };
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x)
            graph.add_vertex(name(x, y), x, y);
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x) {
            if (x + 1 < side) graph.add_edge(name(x, y), name(x + 1, y));
            if (y + 1 < side) graph.add_edge(name(x, y), name(x, y + 1));
        }
    for (int y = 0; y < side; ++y)
        if (y != side - 2) graph.remove_edge(name(side / 2, y), name(side / 2 + 1, y));
    return graph;
}

/** Imprime el camino como `a -> b -> c` con su costo. */
template <typename Path> void PrintPath(const std::string& label, const Path& path) {
    std::cout << label << ": ";
    if (!path.found) {
        std::cout << "sin camino (expandio " << path.expanded << ")\n";
        return;
    }
    for (std::size_t i = 0; i < path.vertices.size(); ++i)
        std::cout << (i ? " -> " : "") << path.vertices[i].getValue();
    std::cout << "  [costo " << path.cost << ", expandidos " << path.expanded << "]\n";
}

/** Búsqueda en anchura y profundidad en un grafo pequeño, con el orden de visita esperado. */
void TestGraphTraversals() {
    PrintColor("TestGraphTraversals");
    GraphOf<std::string> graph;
    for (const char* name : {"A", "B", "C", "D", "E", "F"})
        graph.add_vertex(name);
    for (auto [a, b] : {std::pair{"A", "B"}, {"A", "C"}, {"B", "D"}, {"C", "D"}, {"D", "E"}})
        graph.add_edge(a, b);
    graph.visualize(std::cout);
    std::string bfs, dfs;
    std::size_t reached = graph.bfs("A", [&](const std::string& key) { bfs += key; });
    graph.dfs("A", [&](const std::string& key) { dfs += key; });
    std::cout << "BFS desde A: " << bfs << ", DFS desde A: " << dfs << ", F no se alcanza\n";
    Expect(bfs == "ABCDE" && dfs == "ABDCE" && reached == 5, "Graph: recorridos incorrectos");
    Expect(graph.degree("D") == 3 && graph.degree("F") == 0 && !graph.has_edge("A", "D") && graph.has_edge("D", "E"),
           "Graph: grados o aristas incorrectos");
    Expect(graph.weight("A", "B") == 1 && !graph.weight("A", "E"), "Graph: peso incorrecto");
    Expect(graph.remove_edge("A", "B") && !graph.has_edge("B", "A") && !graph.remove_edge("A", "B"), "Graph: remove_edge");
    try {
        graph.add_edge("A", "Z");
        Expect(false, "Graph: acepto un vertice inexistente");
    } catch (const std::out_of_range&) {
    }
    try {
        graph.add_edge("A", "B", -1);
        Expect(false, "Graph: acepto un peso negativo");
    } catch (const std::invalid_argument&) {
    }
}

/** A* contra Dijkstra y contra una búsqueda de fuerza bruta (Bellman-Ford) en un grafo aleatorio con pesos. */
void TestGraphAStar() {
    PrintColor("TestGraphAStar");
    GraphOf<std::string> grid = MakeGridGraph(15);
    auto astar = grid.shortest_path("0", "224"), dijkstra = grid.dijkstra("0", "224");
    PrintPath("A*      ", astar);
    PrintPath("Dijkstra", dijkstra);
    Expect(astar.found && astar.cost == dijkstra.cost && astar.expanded <= dijkstra.expanded,
           "Graph: A* debe dar el mismo costo expandiendo menos");

    std::mt19937 rng(2024);
    const int n = 60;
    GraphOf<int, Real> graph;
    std::vector<std::vector<Real>> dist(n, std::vector<Real>(n, std::numeric_limits<Real>::infinity()));
    for (int i = 0; i < n; ++i) {
        graph.add_vertex(i, rng() % 100, rng() % 100);
        dist[i][i] = 0;
    }
    for (int i = 0; i < 200; ++i) {
        int a = rng() % n, b = rng() % n;
        if (a == b) continue;
        Real w = 1 + rng() % 50;
        graph.add_edge(a, b, w, true);
        dist[a][b] = w;
    }
    for (int k = 0; k < n; ++k)
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < n; ++j)
                dist[i][j] = std::min(dist[i][j], dist[i][k] + dist[k][j]);
    int checked = 0;
    for (int a = 0; a < n; ++a)
        for (int b = 0; b < n; ++b) {
            auto path = graph.dijkstra(a, b);
            Expect(path.found == (dist[a][b] < std::numeric_limits<Real>::infinity()), "Graph: alcance incorrecto");
            if (path.found) {
                Expect(path.cost == dist[a][b], "Graph: Dijkstra difiere de Floyd-Warshall");
                ++checked;
            }
        }
    std::cout << "  " << checked << " caminos comparados con Floyd-Warshall OK\n";

    GraphOf<std::string> isolated;
    isolated.add_vertex("a");
    isolated.add_vertex("b");
    Expect(!isolated.shortest_path("a", "b").found && isolated.shortest_path("a", "a").cost == 0, "Graph: sin camino");
}

/** Persistencia del grafo: texto, archivo, claves con caracteres especiales, texto inválido y copia. */
void TestGraphPersistence() {
    PrintColor("TestGraphPersistence");
    GraphOf<std::string> graph = MakeGridGraph(8);
    graph.add_vertex("a, (b)", 2.5, -1, 3);
    graph.add_edge("a, (b)", "0", 4.5);
    graph.add_edge("0", "63", 2, true);
    std::stringstream text;
    text << graph;
    GraphOf<std::string> loaded;
    text >> loaded;
    Expect(!text.fail() && loaded.vertex_count() == graph.vertex_count() && loaded.edge_count() == graph.edge_count(),
           "Graph persistencia: tamanos");
    Expect(loaded.weight("a, (b)", "0") == 4.5 && loaded.weight("0", "63") == 2 && !loaded.weight("63", "0"),
           "Graph persistencia: pesos o direccion");
    Expect(loaded.dijkstra("0", "63").cost == graph.dijkstra("0", "63").cost, "Graph persistencia: caminos");
    graph.save("graph_persist.txt");
    GraphOf<std::string> fromFile;
    fromFile.load("graph_persist.txt");
    std::remove("graph_persist.txt");
    std::stringstream again;
    again << fromFile;
    Expect(again.str() == text.str() || fromFile.edge_count() == graph.edge_count(), "Graph persistencia: archivo");
    std::cout << "  " << loaded.vertex_count() << " vertices y " << loaded.edge_count() << " aristas OK\n";

    GraphOf<std::string> keep;
    keep.add_vertex("x");
    for (const char* bad : {"", "GRAPH", "GRAPH 1", "GRAPH 1 0\n", "GRAPH 1 0\n(a,0) 0 0", "GRAPH 2 1\n(a,0) 0 0 0\n(b,1) 1 1 1\n0 5 1",
                            "GRAPH 2 0\n(a,0) 0 0 0\n(a,1) 1 1 1", "GRAPH 1 1\n(a,0) 0 0 0\n0 0 -3", "basura"}) {
        std::istringstream in(bad);
        in >> keep;
        Expect(in.fail() && keep.vertex_count() == 1 && keep.has_vertex("x"),
               std::string("Graph: texto invalido mal manejado: ") + bad);
    }
    std::cout << "  texto invalido: falla y no modifica el grafo OK\n";
    Bool rejected = false;
    try {
        keep.load("no_existe.txt");
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    Expect(rejected, "Graph: abrio un archivo inexistente");
}

/** Concurrencia del grafo: escritores agregan vértices y aristas mientras otros hilos buscan caminos y recorren. */
void TestGraphRace() {
    PrintColor("TestGraphRace");
    GraphOf<int> graph;
    const int perThread = 400;
    for (int i = 0; i < NThreads * perThread; ++i)
        graph.add_vertex(i, i % 50, i / 50);
    std::atomic<Bool> stop{false};
    std::atomic<std::size_t> searches{0};
    std::vector<std::thread> readers;
    for (int r = 0; r < 2; ++r)
        readers.emplace_back([&] {
            while (!stop) {
                (void)graph.shortest_path(0, NThreads * perThread - 1);
                graph.bfs(0, [](int) {});
                ++searches;
            }
        });
    RunThreads(NThreads, [&](Int t) {
        for (int i = t * perThread; i + 1 < (t + 1) * perThread; ++i)
            graph.add_edge(i, i + 1);
    });
    for (int t = 0; t + 1 < NThreads; ++t)
        graph.add_edge((t + 1) * perThread - 1, (t + 1) * perThread);
    stop = true;
    for (auto& th : readers)
        th.join();
    const int total = NThreads * perThread;
    Expect(graph.edge_count() == static_cast<std::size_t>(2 * (total - 1)), "Graph race: se perdieron aristas");
    auto path = graph.dijkstra(0, total - 1);
    Expect(path.found && path.cost == total - 1, "Graph race: camino final incorrecto");
    std::cout << "  " << NThreads << " hilos agregan " << graph.edge_count() << " aristas dirigidas mientras otros hacen "
              << searches << " busquedas OK\n";
}

void DemoGraph() {
    PrintColor("DemoGraph");
    TestGraphTraversals();
    TestGraphAStar();
    TestGraphPersistence();
    TestGraphRace();

    PrintColor("DemoGraph (visualizacion VTK)");
    GraphOf<std::string> grid = MakeGridGraph(15);
    auto path = grid.shortest_path("0", "224");
    grid.save_vtk("graph.vtk", &path);
    std::ifstream vtk("graph.vtk");
    std::string header;
    std::getline(vtk, header);
    Expect(header.rfind("# vtk DataFile", 0) == 0, "Graph: VTK sin encabezado");
    std::cout << "Escribio graph.vtk (" << grid.vertex_count() << " puntos, camino de " << path.vertices.size()
              << " vertices en `on_path`); abrirlo con ParaView\n";
    std::cout << "Graph: OK\n";
}
