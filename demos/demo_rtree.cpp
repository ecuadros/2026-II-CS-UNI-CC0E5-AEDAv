/**
 * @file demo_rtree.cpp
 * @brief Pruebas modulares de `RTree` 3D (`SpatialTreeTag`): Linear/Quadratic, MBR, `.txt` y `.vtk`.
 */

#include "demo_common.h"
#include "../containers/rtree.h"
#include "../utilities/vtk_exporter.h"
#include "../Demos.h"

using namespace std;

void DemoRTree() {
    static_assert(demo::SpatialTreeLike<QuadraticRTree<4, 2>>);
    static_assert(std::is_same_v<demo::ContainerTagT<QuadraticRTree<4, 2>>, demo::SpatialTreeTag>);

    cout << "\n";
    PrintColored(cout, "=== PRUEBAS R-Tree 3D (Linear/Quadratic, Consultas MBR, .txt y .vtk) ===", Color::Yellow);

    PrintColored(cout, "\n[Prueba 1 - Construccion e invariantes MBR 3D] QuadraticRTree vs LinearRTree (28 cajas):", Color::Red);
    QuadraticRTree<4, 2> quadTree;
    LinearRTree<4, 2>    linTree;

    const vector<pair<AABB3D, Ref>> boxes = {
        {AABB3D(0, 0, 0, 2, 2, 2), 1},
        {AABB3D(1, 1, 1, 3, 3, 3), 2},
        {AABB3D(5, 5, 5, 7, 7, 7), 3},
        {AABB3D(6, 5, 5, 8, 6, 7), 4},
        {AABB3D(10, 0, 0, 12, 2, 2), 5},
        {AABB3D(11, 1, 0, 13, 3, 2), 6},
        {AABB3D(4, 4, 4, 4, 4, 4), 7},
        {AABB3D(0, 10, 0, 2, 10, 2), 8},
        {AABB3D(2, 2, 8, 4, 4, 10), 9},
        {AABB3D(20, 20, 20, 22, 22, 22), 10},
        {AABB3D(7, 6, 6, 9, 8, 8), 11},
        {AABB3D(5, 8, 5, 7, 10, 7), 12},
        {AABB3D(8, 8, 7, 10, 10, 9), 13},
        {AABB3D(12, 2, 1, 14, 4, 3), 14},
        {AABB3D(14, 0, 2, 16, 2, 4), 15},
        {AABB3D(13, 3, 3, 15, 5, 5), 16},
        {AABB3D(1, 12, 1, 3, 14, 3), 17},
        {AABB3D(3, 11, 2, 5, 13, 4), 18},
        {AABB3D(0, 14, 3, 2, 16, 5), 19},
        {AABB3D(4, 13, 4, 6, 15, 6), 20},
        {AABB3D(18, 18, 18, 20, 20, 20), 21},
        {AABB3D(21, 19, 20, 23, 21, 22), 22},
        {AABB3D(23, 22, 21, 25, 24, 23), 23},
        {AABB3D(19, 22, 23, 21, 24, 25), 24},
        {AABB3D(14, 12, 10, 16, 14, 12), 25},
        {AABB3D(16, 13, 11, 18, 15, 13), 26},
        {AABB3D(18, 15, 12, 20, 17, 14), 27},
        {AABB3D(20, 16, 14, 22, 18, 16), 28}
    };

    for (const auto& item : boxes) {
        quadTree.insert(item.first, item.second);
        linTree.insert(item.first, item.second);
        assert(quadTree.isValid());
        assert(linTree.isValid());
    }
    assert(quadTree.size() == boxes.size() && linTree.size() == boxes.size());
    cout << "QuadraticRTree altura=" << quadTree.height() << " | LinearRTree altura=" << linTree.height()
         << " | size=" << quadTree.size() << endl;
    cout << "\nArbol R-Tree vertical (QuadraticRTree):" << endl;
    quadTree.PrintVertical();
    cout << "\nJerarquia de encajonamiento MBR (QuadraticRTree):" << endl;
    quadTree.PrintHierarchy();

    PrintColored(cout, "\n[Prueba 2 - Consultas espaciales MBR] overlapQuery(0.5..4.5) y pointQuery:", Color::Red);
    const AABB3D queryBox(0.5, 0.5, 0.5, 4.5, 4.5, 4.5);
    auto qRes = quadTree.overlapQuery(queryBox);
    auto lRes = linTree.overlapQuery(queryBox);
    size_t expectedHits = 0;
    for (const auto& item : boxes) {
        if (item.first.intersects(queryBox)) ++expectedHits;
    }
    assert(qRes.size() == expectedHits && lRes.size() == expectedHits);
    auto ptA = quadTree.pointQuery(1.5, 1.5, 1.5);
    auto ptB = quadTree.pointQuery(4.0, 4.0, 4.0);
    assert(ptA.size() == 2);
    assert(ptB.size() == 1);
    cout << "overlapQuery coincidencias=" << qRes.size()
         << " | pointQuery(1.5,1.5,1.5)=" << ptA.size()
         << " | pointQuery(4,4,4)=" << ptB.size() << endl;

    PrintColored(cout, "\n[Prueba 3 - Recorrido Forward y FirstThat] call() y primer volumen > 0:", Color::Red);
    cout << "Forward traversal (RTree): [";
    quadTree.call(PrintNode<QuadraticRTree<4, 2>::Node>, cout);
    cout << "]" << endl;
    auto& firstNonZero = quadTree.FirstThat([](QuadraticRTree<4, 2>::Node& n) {
        return n.getValue().volume() > 0.0;
    });
    assert(firstNonZero.getValue().volume() > 0.0);
    cout << "FirstThat (volumen > 0): " << firstNonZero << endl;

    PrintColored(cout, "\n[Prueba 4 - Persistencia multiset .txt] Roundtrip rtree_quadratic.txt y rtree_linear.txt:", Color::Red);
    TestPersistenceByTag(quadTree, "rtree_quadratic.txt", "QuadraticRTree");
    TestPersistenceByTag(linTree, "rtree_linear.txt", "LinearRTree");

    PrintColored(cout, "\n[Prueba 5 - Transformacion ApplyFunction] Desplazamiento (+1.0 en X) y re-consulta puntual:", Color::Red);
    quadTree.ApplyFunction([](GeneralNode<AABB3D>& node) {
        AABB3D& b = node.value();
        b.minX += 1.0; b.maxX += 1.0;
    });
    assert(quadTree.isValid());
    auto ptShifted = quadTree.pointQuery(5.0, 4.0, 4.0);
    assert(ptShifted.size() == 1);
    cout << "ApplyFunction (+1.0 en X) OK | MBR valido y pointQuery(5,4,4)=" << ptShifted.size() << endl;

    PrintColored(cout, "\n[Prueba 6 - Exportacion VTK 3D] Escritura y validacion de rtree_quadratic.vtk y rtree_linear.vtk:", Color::Red);
    assert(utilities::ExportRTreeVTK(quadTree, "rtree_quadratic.vtk"));
    assert(utilities::ExportRTreeVTK(linTree, "rtree_linear.vtk"));
    {
        ifstream vtkIn("rtree_quadratic.vtk");
        string content((istreambuf_iterator<char>(vtkIn)), istreambuf_iterator<char>());
        assert(content.find("# vtk DataFile Version 3.0") != string::npos);
        assert(content.find("DATASET UNSTRUCTURED_GRID") != string::npos);
        assert(content.find("CELL_TYPES") != string::npos);
        assert(content.find("SCALARS tree_level int 1") != string::npos);
        assert(content.find("SCALARS is_leaf int 1") != string::npos);
        assert(content.find("LOOKUP_TABLE default") != string::npos);
    }
    cout << "Export VTK OK -> rtree_quadratic.vtk y rtree_linear.vtk" << endl;

    PrintColored(cout, "\n[Prueba 7 - Eliminacion Guttman (erase/remove) y VTK post-cambio] Borrado de 10 cajas y rtree_after_erase.vtk:", Color::Red);
    for (size_t idx : {4, 5, 13, 14, 15, 9, 20, 21, 22, 23}) {
        AABB3D shifted = boxes[idx].first;
        shifted.minX += 1.0;
        shifted.maxX += 1.0;
        assert(quadTree.erase(shifted, boxes[idx].second));
        assert(quadTree.isValid());
    }
    assert(!quadTree.erase(AABB3D(500, 500, 500, 501, 501, 501)));
    assert(quadTree.size() == boxes.size() - 10);
    cout << "Tras eliminar 10 cajas -> altura=" << quadTree.height()
         << " | size=" << quadTree.size() << " | isValid=" << boolalpha << quadTree.isValid() << endl;
    quadTree.PrintVertical();
    quadTree.PrintHierarchy();
    assert(utilities::ExportRTreeVTK(quadTree, "rtree_after_erase.vtk"));
    cout << "Comparacion VTK lista -> antes: rtree_quadratic.vtk (28 cajas) | despues: rtree_after_erase.vtk ("
         << quadTree.size() << " cajas)" << endl;
}
