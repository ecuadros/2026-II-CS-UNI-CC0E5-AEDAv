/**
 * @file demo_bplus.cpp
 * @brief Pruebas modulares de `BPlusTree` (`OrderedTreeTag` + `RangeTreeLike`).
 */

#include "demo_common.h"
#include "../containers/bplustree.h"
#include "../Demos.h"

using namespace std;

void DemoBPlusTree() {
    static_assert(demo::RangeTreeLike<AscendingBPlusTree<TX, 3>>);
    static_assert(std::is_same_v<demo::ContainerTagT<AscendingBPlusTree<TX, 3>>, demo::OrderedTreeTag>);

    cout << "\n";
    PrintColored(cout, "=== PRUEBAS BPlusTree (Order = 3 y Order = 4, datos solo en hojas enlazadas) ===", Color::Yellow);

    PrintColored(cout, "\n[Prueba 1 - BPlusTree Asc Order=3] Insercion general (17 claves, hojas con carga parcial) y visualizacion vertical:", Color::Red);
    AscendingBPlusTree<TX, 3> bp;
    Ref refId = 1;
    for (TX k : {5, 12, 18, 25, 31, 40, 47, 53, 60, 68, 74, 82, 90, 95, 105, 112, 120}) {
        bp.insert(k, refId++);
        assert(bp.isBalanced());
    }
    assert(bp.size() == 17);
    assert(bp.contains(25) && bp.contains(90) && !bp.contains(999));

    bp.PrintVertical();
    cout << " -> Altura: " << bp.height() << " | Balanceado: " << boolalpha << bp.isBalanced()
         << " | Tamano: " << bp.size() << endl;

    PrintColored(cout, "\n[Prueba 2 - Recorridos en hojas enlazadas] Forward, Backward y FirstThat:", Color::Red);
    TestTraversal(bp);

    PrintColored(cout, "\n[Prueba 3 - Busqueda por rango] rangeSearch(25, 75):", Color::Red);
    auto rangeRes = bp.rangeSearch(25, 75);
    assert(rangeRes.size() == 8);
    cout << "rangeSearch(25, 75): [";
    for (size_t i = 0; i < rangeRes.size(); ++i) {
        if (i > 0) cout << ", ";
        cout << rangeRes[i];
    }
    cout << "]" << endl;

    PrintColored(cout, "\n[Prueba 4 - ApplyFunction] AddOne y ModX(35) con rebalanceo atomico:", Color::Red);
    bp.ApplyFunction(AddOne);
    assert(bp.isBalanced() && bp.size() == 17);
    bp.ApplyFunction(ModX<TX>, TX(35));
    assert(bp.isBalanced() && bp.size() == 17);
    cout << "Tras ApplyFunction(ModX(35)) [" << bp.size() << " elementos]: " << bp << endl;
    bp.PrintVertical();
    cout << " -> Altura post-ApplyFunction: " << bp.height() << endl;

    PrintColored(cout, "\n[Prueba 5 - Persistencia .txt] Roundtrip del arbol grande bp (17 claves, Order=3) y Desc Order=4:", Color::Red);
    assert(bp.isBalanced() && bp.size() == 17);
    TestPersistenceByTag(bp, "bplustree_asc.txt", "BPlusTree Asc Order=3 (17 claves)");

    DescendingBPlusTree<TX, 4> bpDesc;
    for (TX k : {10, 20, 30, 40, 50, 60}) bpDesc.insert(k, k);
    assert(bpDesc.isBalanced());
    TestPersistenceByTag(bpDesc, "bplustree_desc.txt", "BPlusTree Desc Order=4");

    PrintColored(cout, "\n[Prueba 6 - Move, erase vs remove y colapso en arbol grande] std::move(bp), erase (bool) vs remove (excepcion):", Color::Red);
    auto movedTree = std::move(bp);
    assert(bp.empty() && movedTree.isBalanced() && movedTree.size() == 17);
    vector<TX> currentKeys;
    for (const auto& entry : movedTree) currentKeys.push_back(entry.getValue());

    assert(!movedTree.erase(9999));
    bool threwMissing = false;
    try {
        movedTree.remove(9999);
    } catch (const std::out_of_range&) {
        threwMissing = true;
    }
    assert(threwMissing);

    for (size_t i = 0; i < 10; ++i) {
        if (i % 2 == 0) assert(movedTree.erase(currentKeys[i]));
        else            movedTree.remove(currentKeys[i]);
        assert(movedTree.isBalanced());
    }
    assert(movedTree.size() == 7);
    cout << "\nArbol grande tras eliminar 10 claves (erase/remove) [size=" << movedTree.size()
         << ", altura=" << movedTree.height() << "]:" << endl;
    movedTree.PrintVertical();

    for (size_t i = 10; i < currentKeys.size(); ++i) {
        movedTree.remove(currentKeys[i]);
        assert(movedTree.isBalanced());
    }
    assert(movedTree.empty() && movedTree.size() == 0);
    cout << "Move(bp) OK | erase(9999)=false | remove(9999) out_of_range OK | Vaciado completo (17 -> 0) OK" << endl;

    PrintColored(cout, "\n[Prueba 7 - Concurrencia en BPlusTree] Insercion paralela (4 hilos x 50 claves):", Color::Red);
    AscendingBPlusTree<TX, 4> concurrentBp;
    TestConcurrentInsertByTag(concurrentBp, 4, 50, "BPlusTree Order=4");
}
