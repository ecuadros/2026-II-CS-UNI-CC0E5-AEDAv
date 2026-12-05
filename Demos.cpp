#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <cassert>
#include "foreach.h"
#include "containers/vector.h"
#include "containers/linkedlist.h"
#include "containers/doublelinkedlist.h"
#include "containers/circularlinkedlist.h"
#include "containers/circulardoublelinkedlist.h"
#include "containers/Heap.h"
#include "containers/binarytree.h"
#include "containers/avltree.h"
#include "containers/bplustree.h"
#include "containers/graph.h"
#include "containers/rtree.h"
#include "utilities/printcolored.h"
#include "utilities/vtk_exporter.h"
#include "Demos.h"
using namespace std;

template <typename Container>
void VerifyRoundtrip(const Container &src, const string &filename, const string &label) {
    ostringstream before;
    before << src;

    {
        ofstream out(filename, ios::trunc);
        assert(out.is_open());
        out << src << "\n";
    }

    Container restored;
    {
        ifstream in(filename);
        assert(in.is_open());
        assert(static_cast<bool>(in >> restored));
    }

    ostringstream after;
    after << restored;
    assert(before.str() == after.str());
    cout << "Roundtrip [" << label << "] (" << filename << "): OK -> " << after.str() << endl;
}

template <typename Container>
void VerifyMultisetRoundtrip(const Container &src, const string &filename, const string &label) {
    vector<string> expected;
    for (const auto &entry : src) {
        ostringstream itemSs;
        itemSs << entry;
        expected.push_back(itemSs.str());
    }
    sort(expected.begin(), expected.end());

    {
        ofstream out(filename, ios::trunc);
        assert(out.is_open());
        out << src << "\n";
    }

    Container restored;
    {
        ifstream in(filename);
        assert(in.is_open());
        assert(static_cast<bool>(in >> restored));
    }

    vector<string> actual;
    for (const auto &entry : restored) {
        ostringstream itemSs;
        itemSs << entry;
        actual.push_back(itemSs.str());
    }
    sort(actual.begin(), actual.end());

    assert(expected == actual);
    cout << "Roundtrip multiset [" << label << "] (" << filename << "): OK (" << actual.size() << " elementos)" << endl;
}

void AddOne(GeneralNode<TX> &node) {
    node.value() += 1;
}

template <typename T>
void AddX(GeneralNode<T> &node, T x) {
    node.value() += x;
}

void Square(GeneralNode<TX> &node) {
    node.value() *= node.value();
}

template <typename T>
void ModX(GeneralNode<T> &node, T x) {
    node.value() %= x;
}

// Predicado generico para FirstThat/call: true si el valor del nodo es
// mayor que 'threshold'. Generico en Node y T para servir tanto a
// Vector<VectorAscTraits<TX>> (int) como a Vector<VectorAscTraits<string>>.
template <typename Node, typename T>
bool IsGreaterThan(Node &node, T threshold) {
    return node.getValue() > threshold;
}

template <typename Node>
void PrintNode(Node &node, ostream &os) {
    os << node << " ";
}
const TX NThreads = 5;

// Inserta secuencialmente cada pareja (valor, ref) de 'values' en el
// Container, una por una. La insercion concurrente queda aislada en
// DemoRaceCondition(), que es donde se estudia esa problematica.
template <typename Container>
void InsertElements(Container &container,
                     const vector<pair<typename Container::value_type, Ref>> &values) {
    for (const auto &v : values)
        container.push_back(v.first, v.second);
}

template <typename Container>
void TestContainer(Container &container,
                    const vector<pair<typename Container::value_type, Ref>> &values,
                    const string &filename) {
    InsertElements(container, values);

    // Impresion usando operador de inserciÃ³n
    cout << "Container using operator<<: ";
    cout << container;
    cout << endl;

    // Escritura hacia un archivo, en modo append para acumular cada estado
    // (el archivo se deja vacio una vez al inicio, ver DemoVector)
    ofstream of(filename, ios::app);
    of << container;
    of << endl;
    of.close();

    // Escritura en pantalla usando cout directamente (operator<<)
    cout << "Container using cout directly: ";
    cout << container << endl;
}

// Prueba los recorridos del Container hacia adelante (begin/end) y hacia
// atras (rbegin/rend) solamente, imprimiendo los elementos en cada sentido.
template <typename Container>
void TestTraversal(Container &container) {
    using Node = typename Container::Node;

    cout << "Forward traversal:  [";
    container.call(PrintNode<Node>, cout);
    cout << "]" << endl;

    cout << "Backward traversal: [";
    container.rcall(PrintNode<Node>, cout);
    cout << "]" << endl;

    // Prueba de call()/FirstThat() con valor de retorno: busca el primer
    // nodo cuyo valor sea mayor que el del primer elemento del container.
    if (!container.empty()) {
        auto threshold = (*container.begin()).getValue();
        try {
            Node &found = container.FirstThat(IsGreaterThan<Node, decltype(threshold)>, threshold);
            cout << "FirstThat (primer valor > " << threshold << "): " << found << endl;
        } catch (const exception &e) {
            cout << "FirstThat: ningun valor es mayor que " << threshold << " (" << e.what() << ")" << endl;
        }
    }
}

// Prueba los recorridos unicamente hacia adelante para contenedores Forward-only
template <typename Container>
void TestForwardTraversal(Container &container, const string &label = "LinkedList"){
    using Node = typename Container::Node;

    cout << "Recorrido call (" << label << "): [";
    container.call(PrintNode<Node>, cout);
    cout << "]" << endl;

    cout << "Recorrido con iteradores (" << label << "): [";
    for (auto &&node : container)
        cout << node << " ";
    cout << "]" << endl;

    // Prueba de FirstThat(): primer nodo cuyo valor sea mayor que el primero
    if (container.begin() != container.end()) {
        auto threshold = (*container.begin()).getValue();
        try {
            Node &found = container.FirstThat(IsGreaterThan<Node, decltype(threshold)>, threshold);
            cout << "FirstThat (primer valor > " << threshold << "): " << found << endl;
        } catch (const exception &e) {
            cout << "FirstThat: ningun valor es mayor que " << threshold << " (" << e.what() << ")" << endl;
        }
    }
}

void DemoVector() {
    PrintColored(cout, "Pruebas del contenedor Vector", Color::Yellow);
    // Dejamos los archivos vacios para que TestContainer acumule (append)
    // el estado del container tras cada paso
    ofstream("vector.txt", ios::trunc).close();

    // Cada elemento es una pareja (valor, ref) que se guarda en un Node;
    // el constructor initializer_list arma el Vector inicial de una vez
    Vector<VectorAscTraits<TX>> vec({{0, 10}, {1, 11}, {2, 12}, {3, 13}, {4, 14}});
    TestContainer(vec, {{5, 15}, {6, 16}, {7, 17}, {8, 18}, {9, 19}}, "vector.txt");
    TestTraversal(vec);
    VerifyRoundtrip(vec, "vector.txt", "Vector<TX>");

    ofstream("vector_str.txt", ios::trunc).close();
    Vector<VectorAscTraits<string>> strVec;
    TestContainer(strVec, {{"Hello", 1}, {"World", 2}}, "vector_str.txt");
    TestTraversal(strVec);
    VerifyRoundtrip(strVec, "vector_str.txt", "Vector<string>");
}

void TestCustomVector() {
    BaseVector<VectorAscTraits<TX>, Callable, Applicable, Searchable, ReverseCallable> vec({{0, 10}, {1, 11}, {2, 12}, {3, 13}, {4, 14}});

}

void DemoCustomContainer() {
    TestCustomVector();
}

// Insertamos muchos elementos (generados en un loop, no a mano)
// concurrentemente y comparamos cuantos deberian haber entrado contra
// cuantos entraron realmente. Si push_back no estuviera sincronizado
// (sin el mutex/lock_guard actual) esto perderia inserciones o crashearia;
// con el mutex protegiendo push_back/resize, deberia dar siempre 0 perdidas.
void DemoRaceCondition() {
    const size_t N = 200000;

    vector<pair<TX, Ref>> values(N);
    for (size_t i = 0; i < N; ++i)
        values[i] = {static_cast<TX>(i), static_cast<Ref>(i)};

    Vector<VectorAscTraits<TX>> vec;

    // Insercion concurrente: NThreads workers insertando en paralelo sobre
    // el mismo Vector, cada uno con un subconjunto entrelazado (stride)
    size_t n = values.size();
    vector<thread> workers;
    for (size_t t = 0; t < NThreads; ++t) {
        workers.emplace_back([&vec, &values, n, t](){
            for (size_t i = t; i < n; i += NThreads)
                vec.push_back(values[i].first, values[i].second);
        });
    }
    for (auto &worker : workers)
        worker.join();

    TXX expectedSum = 0;
    for (auto &v : values) expectedSum += v.first;

    TXX actualSum = 0;
    for (size_t i = 0; i < vec.size(); ++i) actualSum += vec[i].getValue();

    cout << "DemoRaceCondition: se esperaban " << N << " elementos, "
         << "el Vector quedo con " << vec.size() << endl;
    cout << "  suma esperada = " << expectedSum
         << ", suma obtenida = " << actualSum << endl;

    if (vec.size() != N || actualSum != expectedSum)
        cout << "  *** Race condition detectada: se perdieron inserciones (push_back / resize sin sincronizar) ***" << endl;
    else
        cout << "  No se perdio ningun elemento: el mutex de push_back/resize "
             << "sincroniza correctamente las inserciones concurrentes" << endl;
}

template <typename Container>
void TestLinkedList(Container &list, const string &filename) {
    ofstream(filename, ios::trunc).close();

    // Pruebas de push_back
    TestContainer(list, {{5, 15}, {1, 11}, {8, 18}, {3, 13}}, filename);
    TestForwardTraversal(list);

    InsertElements(list, {{0, 10}, {1, 11}, {2, 12}, {3, 13}, {4, 14}});

    // Pruebas de insert
    list.insert(4, 12);
    list.insert(11, 20);
    list.insert(7, 6);
    cout << "Lista luego de hacer 3 inserts: " << list << endl;

    // Prueba de ApplyFunction
    list.ApplyFunction(AddOne);
    cout << "Lista tras usar AddOne a sus elementos: " << list << endl;
    list.ApplyFunction(AddX<TX>, TX(10));
    cout << "Lista tras usar AddX(10) a sus elementos: " << list << endl;

    // Prueba de clear
    list.clear();
    cout << "Lista luego de usar clear: " << list << endl;
    list.push_back(10, 2);
    cout << "Lista luego de un nuevo push_back: " << list << endl;

    // Prueba de lectura y asignacion (operator=)
    Container new_list;
    ifstream in(filename);
    in >> new_list;
    in.close();
    cout << "Lista leida desde archivo: " << new_list << endl;
    TestForwardTraversal(new_list);

    list = new_list;
}

template <typename DoubleContainer>
void TestDoubleLinkedListSpecifics(DoubleContainer &list) {
    TestTraversal(list);

    list.clear();
    list.insert(5, 50);
    list.insert(1, 10);
    list.insert(9, 90);
    list.insert(6, 60);
    cout << "Lista tras inserts en cabeza, cola y medio: " << list << endl;
    TestTraversal(list);
}

void DemoLinkedList()
{
    cout << "\n";
    PrintColored(cout, "Pruebas para LinkedList", Color::Yellow);
    LinkedList<LinkedListAscTraits<TX>> list;
    TestLinkedList(list, "linkedlist.txt");

    cout << "\n";
    PrintColored(cout, "Pruebas para DoubleLinkedList", Color::Yellow);
    DoubleLinkedList<DoubleLinkedListAscTraits<TX>> dlist;
    TestLinkedList(dlist, "doublelinkedlist.txt");
    TestDoubleLinkedListSpecifics(dlist);

    cout << "\n";
    PrintColored(cout, "Pruebas para CircularLinkedList", Color::Yellow);
    CircularLinkedList<LinkedListAscTraits<TX>> clist;
    TestLinkedList(clist, "circularlinkedlist.txt");

    cout << "\n";
    PrintColored(cout, "Pruebas para CircularDoubleLinkedList", Color::Yellow);
    CircularDoubleLinkedList<DoubleLinkedListAscTraits<TX>> cdlist;
    TestLinkedList(cdlist, "circulardoublelinkedlist.txt");
    TestDoubleLinkedListSpecifics(cdlist);
}

template <typename Heap>
void InitHeap(Heap &heap) {
    heap.push(50, 5);
    heap.push(20, 2);
    heap.push(80, 8);
    heap.push(10, 1);
    heap.push(30, 3);
    heap.push(70, 7);
    cout << "Tras inserciones: " << heap << endl;
}

template <typename Heap>
void ExtractHeap(Heap &heap) {
    cout << "Tras extracciÃ³n: ";
    while (!heap.empty()) {
        auto node = heap.pop();
        cout << node.getValue() << " ";
    }
    cout << endl;
}

template <typename Heap>
void TestHeap(Heap& heap) {
    InitHeap(heap);
    ExtractHeap(heap);
    InitHeap(heap);
    heap.ApplyFunction(AddOne);
    cout << "Tras aplicar AddOne: " << heap << endl;
    TX m = 13;
    heap.ApplyFunction(ModX<TX>, TX(m));
    cout << "Tras aplicar mod " << m << ": " << heap << endl;
    ExtractHeap(heap);
    cout << endl;
}

void DemoHeap() {
    cout << "\n";
    PrintColored(cout, "Pruebas para MinHeap", Color::Yellow);
    MinHeap minHeap;
    TestHeap(minHeap);
    VerifyRoundtrip(minHeap, "minheap.txt", "MinHeap");

    cout << "\n";
    PrintColored(cout, "Pruebas para MaxHeap", Color::Yellow);
    MaxHeap maxHeap;
    TestHeap(maxHeap);
    VerifyRoundtrip(maxHeap, "maxheap.txt", "MaxHeap");
}

template <typename TreeContainer>
void TestBinaryTree(TreeContainer &tree, const string &filename) {
    using Node = typename TreeContainer::Node;
    ofstream(filename, ios::trunc).close();

    // 1. Pruebas de insercion y persistencia
    TestContainer(tree, {{50, 5}, {20, 2}, {80, 8}, {10, 1}, {30, 3}, {70, 7}, {90, 9}}, filename);

    cout << "\nVisualizacion vertical del arbol:" << endl;
    tree.PrintVertical();

    // 2. Recorrido estandar In-Order
    TestTraversal(tree);

    // 3. Pruebas de los 6 recorridos en 1 sola clase de iterador
    cout << "\nPruebas de los 6 recorridos (6-en-1 iteradores):" << endl;
    cout << "1. InOrder   (Forward):  [ "; tree.in_order().call(PrintNode<Node>, cout); cout << "]" << endl;
    cout << "2. InOrder   (Backward): [ "; tree.reverse_in_order().call(PrintNode<Node>, cout); cout << "]" << endl;
    cout << "3. PreOrder  (Forward):  [ "; tree.pre_order().call(PrintNode<Node>, cout); cout << "]" << endl;
    cout << "4. PreOrder  (Backward): [ "; tree.reverse_pre_order().call(PrintNode<Node>, cout); cout << "]" << endl;
    cout << "5. PostOrder (Forward):  [ "; tree.post_order().call(PrintNode<Node>, cout); cout << "]" << endl;
    cout << "6. PostOrder (Backward): [ "; tree.reverse_post_order().call(PrintNode<Node>, cout); cout << "]" << endl;

    // 4. Modificaciones con ApplyFunction
    tree.ApplyFunction(AddOne);
    cout << "\nArbol tras usar AddOne: " << tree << endl;
    tree.PrintVertical();

    tree.ApplyFunction(AddX<TX>, TX(10));
    cout << "Arbol tras usar AddX(10): " << tree << endl;
    tree.PrintVertical();

    // 5. Limpieza
    tree.clear();
    cout << "Arbol luego de usar clear: " << tree << " (empty: " << boolalpha << tree.empty() << ")" << endl;

    // 6. Lectura y deserializacion desde archivo
    TreeContainer new_tree;
    ifstream in(filename);
    in >> new_tree;
    in.close();
    cout << "\nArbol leido desde archivo (" << filename << "): " << new_tree << endl;
    new_tree.PrintVertical();

    tree = new_tree;
    cout << "Arbol tras operator= (copia profunda en Pre-Order): " << tree << endl;

    // 7. Pruebas exhaustivas de remove (eliminacion)
    cout << "\n--- Pruebas de eliminacion (remove) ---" << endl;
    // Caso 1: Eliminar hoja (10)
    tree.remove(10);
    cout << "Tras eliminar 10 (nodo hoja): " << tree << endl;
    tree.PrintVertical();

    // Caso 2: Eliminar nodo con 1 hijo (20)
    tree.remove(20);
    cout << "Tras eliminar 20 (nodo con 1 hijo): " << tree << endl;
    tree.PrintVertical();

    // Caso 3: Eliminar raiz / nodo con 2 hijos (50)
    tree.remove(50);
    cout << "Tras eliminar 50 (raiz con 2 hijos): " << tree << endl;
    tree.PrintVertical();

    // Caso 4: Intentar eliminar un valor inexistente
    try {
        tree.remove(999);
    } catch (const out_of_range &e) {
        cout << "Excepcion esperada al eliminar 999: " << e.what() << endl;
    }
}

void DemoBinaryTree() {
    cout << "\n";
    PrintColored(cout, "Pruebas para BinaryTree ascendente", Color::Yellow);
    BinaryTree<BinaryTreeAscTraits<TX>> asc_tree;
    TestBinaryTree(asc_tree, "binarytree_asc.txt");

    cout << "\n";
    PrintColored(cout, "Pruebas para BinaryTree descendente", Color::Yellow);
    BinaryTree<BinaryTreeDescTraits<TX>> desc_tree;
    TestBinaryTree(desc_tree, "binarytree_desc.txt");
}

template <typename TreeContainer>
void DisplayTreeMetrics(const TreeContainer &tree) {
    cout << "  -> Altura: " << tree.height()
         << " | Balanceado: " << boolalpha << tree.isBalanced()
         << " | Total nodos: " << tree.size() << endl;
}

template <typename TreeContainer>
void RunRotationTest(const string &rotation_name, initializer_list<TX> values) {
    TreeContainer tree;
    cout << "\nProbando caso " << rotation_name << " con inserciones:";
    for (TX val : values) {
        cout << " " << val;
        tree.insert(val, Ref(val));
    }
    cout << endl;
    tree.PrintVertical();
    DisplayTreeMetrics(tree);
}

template <typename TreeContainer>
void TestAVLTree(TreeContainer &tree, const string &filename) {
    // 1. REUTILIZACION TOTAL: Ejecuta la suite completa de Binary Tree sobre AVL
    PrintColored(cout, ">>> Reutilizando suite de Binary Tree sobre AVLTree <<<", Color::Cyan);
    TestBinaryTree(tree, filename);

    // 2. Comprobacion visual de los 4 casos canonicos de rotacion AVL
    cout << "\n======================================================" << endl;
    cout << "   DEMOSTRACION DE LOS 4 CASOS DE ROTACION AVL" << endl;
    cout << "======================================================" << endl;
    RunRotationTest<TreeContainer>("Left-Left (LL) -> Rotacion Derecha Simple", {30, 20, 10});
    RunRotationTest<TreeContainer>("Right-Right (RR) -> Rotacion Izquierda Simple", {10, 20, 30});
    RunRotationTest<TreeContainer>("Left-Right (LR) -> Doble Rotacion (Izq-Der)", {30, 10, 20});
    RunRotationTest<TreeContainer>("Right-Left (RL) -> Doble Rotacion (Der-Izq)", {10, 30, 20});

    // 3. Insercion secuencial (1 al 7):
    // En un BST simple degeneraria en una lista de altura 7. En AVL mantiene altura logaritmica O(log N).
    cout << "\n======================================================" << endl;
    cout << "   INSERCION SECUENCIAL 1..7 (Degeneracion vs Balanceo)" << endl;
    cout << "======================================================" << endl;
    TreeContainer sequential;
    for (TX i = 1; i <= 7; ++i) sequential.insert(i, Ref(i));
    cout << "Arbol resultante: " << sequential << endl;
    sequential.PrintVertical();
    DisplayTreeMetrics(sequential);

    // 4. Pruebas de Semantica de Movimiento y Copia
    cout << "\n--- Semantica de Copia y Movimiento en AVL ---" << endl;
    TreeContainer copied(sequential);
    cout << "Copia profunda: " << copied << endl;
    DisplayTreeMetrics(copied);

    TreeContainer moved(std::move(copied));
    cout << "Tras mover la copia a 'moved': " << moved << endl;
    cout << "Estado de 'copied' post-move (empty): " << boolalpha << copied.empty() << endl;
    DisplayTreeMetrics(moved);

    // 5. Eliminaciones sucesivas que desencadenan rotaciones de rebalanceo
    cout << "\n--- Rebalanceo durante eliminaciones ---" << endl;
    moved.remove(1);
    moved.remove(3);
    moved.remove(2);
    cout << "Tras eliminar 1, 3 y 2: " << moved << endl;
    moved.PrintVertical();
    DisplayTreeMetrics(moved);

    // 6. Prueba de estres con 1,000 elementos
    cout << "\n======================================================" << endl;
    cout << "   PRUEBA DE ESTRES CON 1,000 ELEMENTOS CONCURRENTES" << endl;
    cout << "======================================================" << endl;
    TreeContainer large;
    for (TX i = 1; i <= 1000; ++i) large.insert(i, Ref(i));
    cout << "1,000 nodos insertados secuencialmente:" << endl;
    DisplayTreeMetrics(large);

    // Eliminamos los 500 numeros pares para provocar rebalanceos continuos
    for (TX i = 2; i <= 1000; i += 2) large.remove(i);
    cout << "Tras eliminar los 500 pares:" << endl;
    DisplayTreeMetrics(large);
}

void DemoAVLTree() {
    cout << "\n";
    PrintColored(cout, "Pruebas para AVLTree ascendente", Color::Yellow);
    AVLTree<AVLTreeAscTraits<TX>> asc_tree;
    TestAVLTree(asc_tree, "avltree_asc.txt");

    cout << "\n";
    PrintColored(cout, "Pruebas para AVLTree descendente", Color::Yellow);
    AVLTree<AVLTreeDescTraits<TX>> desc_tree;
    TestAVLTree(desc_tree, "avltree_desc.txt");
}

void DemoBPlusTree() {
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

    PrintColored(cout, "\n[Prueba 5 - Persistencia .txt] Roundtrip Asc Order=4 y Desc Order=4:", Color::Red);
    AscendingBPlusTree<TX, 4> bpCopy;
    bpCopy.insert(10, 1);
    bpCopy.insert(20, 2);
    bpCopy.insert(30, 3);
    bpCopy.insert(40, 4);
    bpCopy.insert(50, 5);
    bpCopy.insert(60, 6);
    assert(bpCopy.isBalanced());
    VerifyRoundtrip(bpCopy, "bplustree_asc.txt", "BPlusTree Asc Order=4");

    DescendingBPlusTree<TX, 4> bpDesc;
    for (TX k : {10, 20, 30, 40, 50, 60}) bpDesc.insert(k, k);
    assert(bpDesc.isBalanced());
    VerifyRoundtrip(bpDesc, "bplustree_desc.txt", "BPlusTree Desc Order=4");

    PrintColored(cout, "\n[Prueba 6 - Move, Eliminacion y Excepciones] std::move, erase, remove y out_of_range:", Color::Red);
    auto movedTree = std::move(bpCopy);
    assert(bpCopy.empty() && movedTree.isBalanced());
    assert(movedTree.erase(10) && movedTree.isBalanced());
    assert(!movedTree.erase(9999));
    bool threwMissing = false;
    try {
        movedTree.remove(9999);
    } catch (const std::out_of_range &) {
        threwMissing = true;
    }
    assert(threwMissing);
    for (TX k : {20, 30, 40, 50, 60}) {
        movedTree.remove(k);
        assert(movedTree.isBalanced());
    }
    assert(movedTree.empty() && movedTree.size() == 0);
    cout << "Move OK | erase(10) OK | erase(9999)=false | remove(9999) out_of_range OK | Vaciado completo OK" << endl;
}

void DemoGraph() {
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
    {
        ofstream out("graph_directed.txt", ios::trunc);
        assert(out.is_open());
        out << dg;
    }
    DirectedGraph<string> dgRestored;
    {
        ifstream in("graph_directed.txt");
        assert(in.is_open());
        assert(static_cast<bool>(in >> dgRestored));
    }
    assert(dgRestored.equals(dg));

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
    cout << "Roundtrip graph_directed.txt OK | Rechazo Directed->Undirected OK | Export graph_directed.vtk OK" << endl;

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

    {
        ofstream out("graph_undirected.txt", ios::trunc);
        assert(out.is_open());
        out << ug;
    }
    UndirectedGraph<TX> ugRestored;
    {
        ifstream in("graph_undirected.txt");
        assert(static_cast<bool>(in >> ugRestored));
    }
    assert(ugRestored.equals(ug));
    cout << "A* No Dirigido (3 -> 0): costo = " << pathUndir.totalCost << " | pasos = " << pathUndir.vertexIndices.size()
         << " | graph_undirected.txt y graph_undirected.vtk OK" << endl;

    PrintColored(cout, "\n[Prueba 5 - Concurrencia en Graph] Insercion paralela (4 hilos x 25 vertices):", Color::Red);
    UndirectedGraph<TX> concurrentGraph;
    vector<thread> workers;
    for (int tId = 0; tId < 4; ++tId) {
        workers.emplace_back([&, tId]() {
            for (int k = 0; k < 25; ++k) {
                concurrentGraph.addVertex(tId * 100 + k, double(tId), double(k), 0.0, k);
            }
        });
    }
    for (auto &w : workers) w.join();
    assert(concurrentGraph.vertexCount() == 100);
    cout << "Concurrencia en Graph (4 hilos x 25 vertices): " << concurrentGraph.vertexCount() << " vertices OK" << endl;

    PrintColored(cout, "\n[Prueba 6 - Grafo 3D Grande y VTK] Malla 4x4x3, ruta optima A* y graph_3d_large.vtk:", Color::Red);
    UndirectedGraph<TX> largeGraph;
    constexpr int nx = 4, ny = 4, nz = 3;
    auto idxOf = [&](int x, int y, int z) -> size_t {
        return static_cast<size_t>((z * ny + y) * nx + x);
    };
    for (int z = 0; z < nz; ++z) {
        for (int y = 0; y < ny; ++y) {
            for (int x = 0; x < nx; ++x) {
                const Real px = static_cast<Real>(x) * 2.0;
                const Real py = static_cast<Real>(y) * 2.0;
                const Real pz = static_cast<Real>(z) * 2.5 + 0.45 * std::sin(px * 0.7 + py * 0.5);
                largeGraph.addVertex(static_cast<TX>(idxOf(x, y, z)), px, py, pz, static_cast<Ref>(z));
            }
        }
    }
    auto dist3D = [&](size_t a, size_t b) {
        const auto &va = largeGraph.vertexAt(a);
        const auto &vb = largeGraph.vertexAt(b);
        const Real dx = va.x - vb.x;
        const Real dy = va.y - vb.y;
        const Real dz = va.z - vb.z;
        return std::sqrt(dx * dx + dy * dy + dz * dz);
    };
    for (int z = 0; z < nz; ++z) {
        for (int y = 0; y < ny; ++y) {
            for (int x = 0; x < nx; ++x) {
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
}

void DemoRTree() {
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

    for (const auto &item : boxes) {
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
    for (const auto &item : boxes) {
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
    auto& firstNonZero = quadTree.FirstThat([](QuadraticRTree<4, 2>::Node &n) {
        return n.getValue().volume() > 0.0;
    });
    assert(firstNonZero.getValue().volume() > 0.0);
    cout << "FirstThat (volumen > 0): " << firstNonZero << endl;

    PrintColored(cout, "\n[Prueba 4 - Persistencia multiset .txt] Roundtrip rtree_quadratic.txt y rtree_linear.txt:", Color::Red);
    VerifyMultisetRoundtrip(quadTree, "rtree_quadratic.txt", "QuadraticRTree");
    VerifyMultisetRoundtrip(linTree, "rtree_linear.txt", "LinearRTree");

    PrintColored(cout, "\n[Prueba 5 - Transformacion ApplyFunction] Desplazamiento (+1.0 en X) y re-consulta puntual:", Color::Red);
    quadTree.ApplyFunction([](GeneralNode<AABB3D> &node) {
        AABB3D &b = node.value();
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
}
