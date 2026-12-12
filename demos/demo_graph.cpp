/**
 * @file demo_graph.cpp
 * @brief Pruebas modulares de `BaseGraph` (`GraphTag`): A*, persistencia `.txt`, `.vtk` y concurrencia.
 */

#include "demo_common.h"
#include "../containers/graph.h"
#include "../utilities/vtk_exporter.h"
#include "../Demos.h"

using namespace std;

void DemoGraph() {
    static_assert(demo::GraphLike<DirectedGraph<string>>);
    static_assert(std::is_same_v<demo::ContainerTagT<DirectedGraph<string>>, demo::GraphTag>);

    cout << "\n";
    PrintColored(cout, "=== PRUEBAS Grafo 3D Ponderado (Directed/Undirected, A*, .txt, .vtk y Concurrencia) ===", Color::Yellow);

    PrintColored(cout, "\n[Prueba 1 - Grafo Dirigido y A*] Ruta optima (A -> D) y destino inexistente (A -> Z):", Color::Red);
    DirectedGraph<string> dg;
    const size_t nA = dg.addVertex("A", 0.0, 0.0, 0.0, 1);
    const size_t nB = dg.addVertex("B", 3.0, 0.0, 0.0, 2);
    const size_t nC = dg.addVertex("C", 3.0, 4.0, 0.0, 3);
    const size_t nD = dg.addVertex("D", 6.0, 4.0, 2.0, 4);
    dg.addEdge(nA, nD, 15.0);
    dg.addEdge(nA, nB, 3.0);
    dg.addEdge(nB, nC, 4.0);
    dg.addEdge(nC, nD, 3.61);

    auto pathDir = dg.aStar("A", "D");
    assert(pathDir.found);
    assert(pathDir.vertexIndices == vector<size_t>({nA, nB, nC, nD}));
    assert(pathDir.totalCost > 10.60 && pathDir.totalCost < 10.62);
    cout << "A* Dirigido (A -> D): costo = " << pathDir.totalCost << " | pasos = " << pathDir.vertexIndices.size() << endl;

    auto missingPath = dg.aStar("A", "Z");
    assert(!missingPath.found);
    cout << "A* Dirigido (A -> Z): inalcanzable detectado correctamente" << endl;

    PrintColored(cout, "\n[Prueba 2 - Recorrido Forward y FirstThat] call(), iteradores y FirstThat en DirectedGraph:", Color::Red);
    TestForwardTraversal(dg, "DirectedGraph");

    PrintColored(cout, "\n[Prueba 3 - Persistencia .txt y VTK Dirigido] Roundtrip, rechazo de modo incompatible y graph_directed.vtk:", Color::Red);
    TestPersistenceByTag(dg, "graph_directed.txt", "DirectedGraph");

    UndirectedGraph<string> wrongModeGraph;
    wrongModeGraph.addVertex("KEEP", 1.0, 2.0, 3.0, 99);
    {
        ifstream in("graph_directed.txt");
        assert(!(in >> wrongModeGraph));
        assert(in.fail());
    }
    assert(wrongModeGraph.vertexCount() == 1 && wrongModeGraph.hasVertex("KEEP"));

    assert(utilities::ExportGraphVTK(dg, "graph_directed.vtk", pathDir.vertexIndices));
    {
        ifstream vtkIn("graph_directed.vtk");
        string content((istreambuf_iterator<char>(vtkIn)), istreambuf_iterator<char>());
        assert(content.find("# vtk DataFile Version 3.0") != string::npos);
        assert(content.find("DATASET POLYDATA") != string::npos);
        assert(content.find("POINT_DATA 4") != string::npos);
        assert(content.find("SCALARS vertex_ref double 1") != string::npos);
        assert(content.find("SCALARS in_path_vertex int 1") != string::npos);
        assert(content.find("LINES 4 12") != string::npos);
        assert(content.find("SCALARS in_path int 1") != string::npos);
        assert(content.find("LOOKUP_TABLE default") != string::npos);
    }
    cout << "Rechazo Directed->Undirected OK | Export graph_directed.vtk OK" << endl;

    PrintColored(cout, "\n[Prueba 4 - Grafo No Dirigido, A*, .txt y VTK] Ruta (3 -> 0), roundtrip y graph_undirected.vtk:", Color::Red);
    UndirectedGraph<TX> ug;
    const size_t u0 = ug.addVertex(0, 0.0, 0.0, 0.0, 10);
    const size_t u1 = ug.addVertex(1, 2.0, 0.0, 0.0, 20);
    const size_t u2 = ug.addVertex(2, 2.0, 2.0, 0.0, 30);
    const size_t u3 = ug.addVertex(3, 5.0, 2.0, 1.0, 40);
    ug.addEdge(u0, u1, 2.0);
    ug.addEdge(u1, u2, 2.0);
    ug.addEdge(u2, u3, 3.2);
    ug.addEdge(u0, u3, 12.0);

    auto pathUndir = ug.aStar(3, 0);
    assert(pathUndir.found);
    assert(pathUndir.vertexIndices == vector<size_t>({u3, u2, u1, u0}));
    assert(utilities::ExportGraphVTK(ug, "graph_undirected.vtk", pathUndir.vertexIndices));
    TestPersistenceByTag(ug, "graph_undirected.txt", "UndirectedGraph");
    cout << "A* No Dirigido (3 -> 0): costo = " << pathUndir.totalCost
         << " | pasos = " << pathUndir.vertexIndices.size() << " | graph_undirected.vtk OK" << endl;

    PrintColored(cout, "\n[Prueba 5 - Concurrencia en Graph] Insercion paralela (4 hilos x 25 vertices):", Color::Red);
    UndirectedGraph<TX> concurrentGraph;
    vector<thread> workers;
    for (size_t tId = 0; tId < 4; ++tId) {
        workers.emplace_back([&, tId]() {
            for (size_t k = 0; k < 25; ++k) {
                concurrentGraph.addVertex(static_cast<TX>(tId * 100 + k),
                                          static_cast<Real>(tId),
                                          static_cast<Real>(k),
                                          Real{0.0},
                                          static_cast<Ref>(k));
            }
        });
    }
    for (auto& w : workers) w.join();
    assert(concurrentGraph.vertexCount() == 100);
    cout << "Concurrencia en Graph (4 hilos x 25 vertices): " << concurrentGraph.vertexCount() << " vertices OK" << endl;

    PrintColored(cout, "\n[Prueba 6 - Grafo 3D Grande y VTK] Malla 4x4x3, ruta optima A* y graph_3d_large.vtk:", Color::Red);
    UndirectedGraph<TX> largeGraph;
    constexpr size_t nx = 4, ny = 4, nz = 3;
    auto idxOf = [&](size_t x, size_t y, size_t z) -> size_t {
        return (z * ny + y) * nx + x;
    };
    for (size_t z = 0; z < nz; ++z) {
        for (size_t y = 0; y < ny; ++y) {
            for (size_t x = 0; x < nx; ++x) {
                const Real px = static_cast<Real>(x) * 2.0;
                const Real py = static_cast<Real>(y) * 2.0;
                const Real pz = static_cast<Real>(z) * 2.5 + 0.45 * std::sin(px * 0.7 + py * 0.5);
                largeGraph.addVertex(static_cast<TX>(idxOf(x, y, z)), px, py, pz, static_cast<Ref>(z));
            }
        }
    }
    auto dist3D = [&](size_t a, size_t b) {
        const auto& va = largeGraph.vertexAt(a);
        const auto& vb = largeGraph.vertexAt(b);
        const Real dx = va.x - vb.x;
        const Real dy = va.y - vb.y;
        const Real dz = va.z - vb.z;
        return std::sqrt(dx * dx + dy * dy + dz * dz);
    };
    for (size_t z = 0; z < nz; ++z) {
        for (size_t y = 0; y < ny; ++y) {
            for (size_t x = 0; x < nx; ++x) {
                const size_t u = idxOf(x, y, z);
                if (x + 1 < nx) largeGraph.addEdge(u, idxOf(x + 1, y, z), dist3D(u, idxOf(x + 1, y, z)) * (1.0 + 0.1 * ((x + y) % 3)));
                if (y + 1 < ny) largeGraph.addEdge(u, idxOf(x, y + 1, z), dist3D(u, idxOf(x, y + 1, z)) * (1.0 + 0.15 * ((y + z) % 2)));
                if (z + 1 < nz) largeGraph.addEdge(u, idxOf(x, y, z + 1), dist3D(u, idxOf(x, y, z + 1)) * 1.1);
                if (x + 1 < nx && y + 1 < ny) largeGraph.addEdge(u, idxOf(x + 1, y + 1, z), dist3D(u, idxOf(x + 1, y + 1, z)) * 1.05);
                if (x + 1 < nx && z + 1 < nz && (x + y) % 2 == 0) largeGraph.addEdge(u, idxOf(x + 1, y, z + 1), dist3D(u, idxOf(x + 1, y, z + 1)));
            }
        }
    }
    auto largePath = largeGraph.aStar(size_t(0), idxOf(nx - 1, ny - 1, nz - 1));
    assert(largePath.found);
    assert(utilities::ExportGraphVTK(largeGraph, "graph_3d_large.vtk", largePath.vertexIndices));
    cout << "Grafo 3D grande (graph_3d_large.vtk): " << largeGraph.vertexCount()
         << " vertices, " << largeGraph.edgeCount() << " aristas | A* costo = "
         << largePath.totalCost << endl;

    PrintColored(cout, "\n[Prueba 7 - Eliminacion de arista (removeEdge) y VTK post-corte] Desvio de ruta A* en graph_3d_after_cut.vtk:", Color::Red);
    assert(largePath.vertexIndices.size() >= 3);
    const size_t cutU = largePath.vertexIndices[1];
    const size_t cutV = largePath.vertexIndices[2];
    const size_t prevEdges = largeGraph.edgeCount();
    assert(largeGraph.removeEdge(cutU, cutV));
    assert(largeGraph.edgeCount() == prevEdges - 1);
    assert(!largeGraph.hasEdge(cutU, cutV));

    auto reroutedPath = largeGraph.aStar(size_t(0), idxOf(nx - 1, ny - 1, nz - 1));
    assert(reroutedPath.found);
    assert(reroutedPath.vertexIndices != largePath.vertexIndices);
    assert(reroutedPath.totalCost >= largePath.totalCost);
    assert(utilities::ExportGraphVTK(largeGraph, "graph_3d_after_cut.vtk", reroutedPath.vertexIndices));
    cout << "Arista (" << cutU << " <-> " << cutV << ") eliminada | aristas=" << largeGraph.edgeCount()
         << " | Nueva ruta A* costo=" << reroutedPath.totalCost
         << " (antes=" << largePath.totalCost << ") -> graph_3d_after_cut.vtk OK" << endl;
}
