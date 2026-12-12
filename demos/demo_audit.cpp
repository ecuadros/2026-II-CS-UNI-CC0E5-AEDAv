/**
 * @file demo_audit.cpp
 * @brief Suite general por etiquetas (`TestPersistenceByTag`) para validar lectura `.txt` (`Readable`) de Vector..AVL hasta B+/RTree/Graph.
 */

#include "demo_common.h"
#include "../containers/vector.h"
#include "../containers/linkedlist.h"
#include "../containers/doublelinkedlist.h"
#include "../containers/circularlinkedlist.h"
#include "../containers/circulardoublelinkedlist.h"
#include "../containers/Heap.h"
#include "../containers/binarytree.h"
#include "../containers/avltree.h"
#include "../containers/bplustree.h"
#include "../containers/rtree.h"
#include "../containers/graph.h"
#include "../Demos.h"

using namespace std;

void DemoContainersFileRead() {
    cout << "\n";
    PrintColored(cout, "=== AUDITORIA DE LECTURA DE ARCHIVOS .txt POR ETIQUETA (Vector..AVL, BPlus, RTree y Graph) ===", Color::Yellow);

    PrintColored(cout, "\n[Etiqueta SequenceTag] Vector, Listas y Heaps:", Color::Red);
    Vector<VectorAscTraits<TX>> v({{10, 1}, {20, 2}, {30, 3}});
    TestPersistenceByTag(v, "audit_vector.txt", "Vector");

    LinkedList<LinkedListAscTraits<TX>> l;
    CircularLinkedList<LinkedListAscTraits<TX>> cl;
    DoubleLinkedList<DoubleLinkedListAscTraits<TX>> dl;
    CircularDoubleLinkedList<DoubleLinkedListAscTraits<TX>> cdl;
    for (TX x : {10, 20, 30}) {
        l.push_back(x, x);
        cl.push_back(x, x);
        dl.push_back(x, x);
        cdl.push_back(x, x);
    }
    TestPersistenceByTag(l, "audit_ll.txt", "LinkedList");
    TestPersistenceByTag(cl, "audit_cll.txt", "CircularLinkedList");
    TestPersistenceByTag(dl, "audit_dll.txt", "DoubleLinkedList");
    TestPersistenceByTag(cdl, "audit_cdll.txt", "CircularDoubleLinkedList");

    MinHeap minh;
    MaxHeap maxh;
    for (TX x : {40, 10, 30, 20}) {
        minh.push(x, x);
        maxh.push(x, x);
    }
    TestPersistenceByTag(minh, "audit_minheap.txt", "MinHeap");
    TestPersistenceByTag(maxh, "audit_maxheap.txt", "MaxHeap");

    PrintColored(cout, "\n[Etiqueta OrderedTreeTag] BinaryTree, AVLTree y BPlusTree:", Color::Red);
    BinaryTree<BinaryTreeAscTraits<TX>> bt;
    AVLTree<AVLTreeAscTraits<TX>> avl;
    AscendingBPlusTree<TX, 4> bplus;
    for (TX x : {50, 20, 80, 10, 30}) {
        bt.push_back(x, x);
        avl.push_back(x, x);
        bplus.insert(x, x);
    }
    TestPersistenceByTag(bt, "audit_bt.txt", "BinaryTree");
    TestPersistenceByTag(avl, "audit_avl.txt", "AVLTree");
    TestPersistenceByTag(bplus, "audit_bplus.txt", "BPlusTree");

    PrintColored(cout, "\n[Etiqueta SpatialTreeTag y GraphTag] RTree y Graph:", Color::Red);
    LinearRTree<4, 2> rt;
    rt.insert(AABB3D(0, 0, 0, 1, 1, 1), 1);
    rt.insert(AABB3D(2, 2, 2, 4, 4, 4), 2);
    TestPersistenceByTag(rt, "audit_rtree.txt", "RTree");

    DirectedGraph<TX> g;
    const size_t a = g.addVertex(1, 0, 0, 0, 1);
    const size_t b = g.addVertex(2, 1, 1, 1, 2);
    g.addEdge(a, b, 2.5);
    TestPersistenceByTag(g, "audit_graph.txt", "DirectedGraph");

    PrintColored(cout, "\n[Validacion Readable] Flujos corruptos y vacio []:", Color::Red);
    Vector<VectorAscTraits<TX>> guardVec({{7, 70}, {8, 80}});
    for (const string& bad : {string(""), string("(7,70)"), string("[(7,70),]"), string("[(7;70)]"), string("[(7,70)(8,80)]")}) {
        istringstream badIn(bad);
        assert(!(badIn >> guardVec));
        assert(badIn.fail());
        assert(guardVec.size() == 2 && guardVec[0].getValue() == 7 && guardVec[1].getValue() == 8);
    }
    istringstream emptyIn("  [   ]  ");
    assert(static_cast<bool>(emptyIn >> guardVec));
    assert(guardVec.size() == 0);
    cout << "Validacion Readable (flujos corruptos y vacio []): OK" << endl;
}
