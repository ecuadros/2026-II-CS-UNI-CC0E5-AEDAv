/**
 * @file Demos.cpp
 * @brief Implementación de las demostraciones de los contenedores.
 *
 * Cada función `Demo...` construye uno o más contenedores, ejercita sus
 * operaciones principales y muestra los resultados por la salida estándar.
 * Varias demostraciones también verifican persistencia en archivos de texto,
 * copia/movimiento, concurrencia y exportación a VTK/VTP.
 */

#include <iostream>
#include <fstream> // Flujos de archivo para las pruebas de persistencia.
#include <string>
#include <thread>
#include <vector>
#include <map>
#include "foreach.h"
/*#include "containers/vector.h"
#include "containers/linkedlist.h"
#include "containers/doublelinkedlist.h"
#include "containers/circularlinkedlist.h"
#include "containers/circulardoublelinkedlist.h"
#include "containers/Heap.h"*/
#include "containers/binarytree.h"
#include "containers/AVLtree.h"
#include "containers/merkletree.h"
#include "containers/hashtable.h"
#include "containers/graph.h"
#include "containers/rtree.h"
#include "containers/b_tree.h"
#include "containers/bplus_tree.h"
#include "utilities/printcolored.h"
#include "Demos.h"
using namespace std;

/**
 * @brief Suma uno al valor de un nodo.
 * @tparam _Ref Tipo de la referencia asociada al nodo.
 * @param node Nodo que se modifica.
 */
template <typename _Ref>
void AddOne(GeneralNode<TX, _Ref> &node) {
    node.value() += 1;
}

/**
 * @brief Suma una constante al valor de un nodo.
 * @tparam T Tipo del valor almacenado.
 * @tparam _Ref Tipo de la referencia asociada.
 * @param node Nodo que se modifica.
 * @param x Valor que se suma.
 */
template <typename T, typename _Ref>
void AddX(GeneralNode<T, _Ref> &node, T x) {
    node.value() += x;
}

/**
 * @brief Eleva al cuadrado el valor de un nodo.
 * @tparam _Ref Tipo de la referencia asociada.
 * @param node Nodo que se modifica.
 */
template <typename _Ref>
void Square(GeneralNode<TX, _Ref> &node) {
    node.value() *= node.value();
}

/**
 * @brief Calcula el módulo del valor de un nodo respecto de @p x.
 * @tparam T Tipo del valor almacenado.
 * @tparam _Ref Tipo de la referencia asociada.
 * @param node Nodo que se modifica.
 * @param x Divisor del módulo.
 */
template <typename T, typename _Ref>
void ModX(GeneralNode<T, _Ref> &node, T x) {
    node.value() %= x;
}

/**
 * @brief Predicado para FirstThat/call.
 *
 * Devuelve `true` si el valor del nodo es mayor que @p threshold. Es genérico
 * en el nodo y en el tipo del umbral para funcionar con contenedores de enteros
 * y de cadenas.
 *
 * @tparam Node Tipo del nodo.
 * @tparam T Tipo del valor de comparación.
 * @param node Nodo que se evalúa.
 * @param threshold Umbral inferior.
 * @return Resultado de `node.getValue() > threshold`.
 */
template <typename Node, typename T>
TB IsGreaterThan(Node &node, T threshold) {
    return node.getValue() > threshold;
}

/**
 * @brief Imprime un nodo seguido de un espacio.
 * @tparam Node Tipo del nodo.
 * @param node Nodo que se imprime.
 * @param os Flujo de salida.
 */
template <typename Node>
void PrintNode(Node &node, ostream &os) {
    os << node << " ";
}

/// Número de hilos usados por las demostraciones concurrentes.
const TX NThreads = 5;

/**
 * @brief Inserta secuencialmente cada pareja (valor, referencia).
 *
 * La inserción concurrente se estudia por separado en la demostración de
 * condiciones de carrera.
 *
 * @tparam Container Tipo del contenedor.
 * @param container Contenedor destino.
 * @param values Parejas (valor, referencia) que se insertan en orden.
 */
template <typename Container>
void InsertElements(Container &container,
                     const vector<pair<typename Container::value_type, typename Container::Ref>> &values) {
    for (const auto &v : values)
        container.push_back(v.first, v.second);
}

/**
 * @brief Imprime un contenedor y lo agrega a un archivo de texto.
 * @tparam Container Tipo del contenedor.
 * @param container Contenedor que se muestra.
 * @param filename Archivo de salida; se abre en modo append.
 */
template <typename Container>
void TestContainer(Container &container,
                    const string &filename) {
    // Impresión usando el operador de inserción.
    cout << "Container using operator<<: ";
    cout << container;
    cout << endl;

    // Escritura hacia un archivo, en modo append para acumular cada estado
    // (el archivo se deja vacío una vez al inicio, ver DemoVector).
    ofstream of(filename, ios::app);
    of << container;
    of << endl;
    of.close();

    // Escritura en pantalla usando cout directamente (operator<<).
    cout << "Container using cout directly: ";
    cout << container << endl;
}

/**
 * @brief Prueba los recorridos hacia adelante y hacia atrás de un contenedor.
 *
 * También ejecuta `FirstThat` para buscar el primer valor mayor que el primer
 * elemento del recorrido.
 *
 * @tparam Container Tipo del contenedor.
 * @param container Contenedor que se recorre.
 */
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
    // nodo cuyo valor sea mayor que el del primer elemento del contenedor.
    if (!container.empty()) {
        auto threshold = (*container.begin()).getValue();
        Node &found = container.FirstThat(IsGreaterThan<Node, decltype(threshold)>, threshold);
        cout << "FirstThat (primer valor > " << threshold << "): " << found << endl;
    }
}

/**
 * @brief Prueba el recorrido hacia adelante de un contenedor.
 *
 * Está pensada para contenedores que solo ofrecen recorrido directo, como las
 * listas enlazadas.
 *
 * @tparam Container Tipo del contenedor.
 * @param container Contenedor que se recorre.
 */
template <typename Container>
void TestForwardTraversal(Container &container){
    using Node = typename Container::Node;

    cout << "Prueba de función call con std::cout para LinkedList [";
    container.call(PrintNode<Node>, cout);
    cout << "]" << endl;

    cout << "Prueba de uso de iteradores para impresión: [";
    for (auto &&node : container)
        cout << node << " ";
    cout << "]" << endl;

    // Prueba de FirstThat(): primer nodo cuyo valor sea mayor que el primero.
    if (container.begin() != container.end()) {
        auto threshold = (*container.begin()).getValue();
        Node &found = container.FirstThat(IsGreaterThan<Node, decltype(threshold)>, threshold);
        cout << "FirstThat (primer valor > " << threshold << "): " << found << endl;
    }
}

/*void DemoVector() {
    PrintColored(cout, "Pruebas del contenedor Vector", Color::Yellow);
    // Dejamos los archivos vacios para que TestContainer acumule (append)
    // el estado del container tras cada paso
    ofstream("vector.txt", ios::trunc).close();

    // Cada elemento es una pareja (valor, ref) que se guarda en un Node;
    // el constructor initializer_list arma el Vector inicial de una vez
    Vector<VectorAscTraits<TX>> vec({{0, 10}, {1, 11}, {2, 12}, {3, 13}, {4, 14}});
    InsertElements(vec, {{5, 15}, {6, 16}, {7, 17}, {8, 18}, {9, 19}});
    TestContainer(vec, "vector.txt");
    TestTraversal(vec);

    ofstream("vector_str.txt", ios::trunc).close();
    Vector<VectorAscTraits<string>> strVec;
    InsertElements(strVec, {{"Hello", 1}, {"World", 2}});
    TestContainer(strVec, "vector_str.txt");
    TestTraversal(strVec);
}

void TestCustomVector() {
    BaseVector<VectorAscTraits<TX>, Callable, Applicable, Searchable, ReverseCallable> vec({{0, 10}, {1, 11}, {2, 12}, {3, 13}, {4, 14}});

}

void DemoCustomContainer() {
    TestCustomVector();
}*/

// Insertamos muchos elementos (generados en un loop, no a mano)
// concurrentemente y comparamos cuantos deberian haber entrado contra
// cuantos entraron realmente. Si push_back no estuviera sincronizado
// (sin el mutex/lock_guard actual) esto perderia inserciones o crashearia;
// con el mutex protegiendo push_back/resize, deberia dar siempre 0 perdidas.
/*void DemoRaceCondition() {
    const TS N = 200000;

    vector<pair<TX, Ref>> values(N);
    for (TS i = 0; i < N; ++i)
        values[i] = {static_cast<TX>(i), static_cast<Ref>(i)};

    Vector<VectorAscTraits<TX>> vec;

    // Insercion concurrente: NThreads workers insertando en paralelo sobre
    // el mismo Vector, cada uno con un subconjunto entrelazado (stride)
    TS n = values.size();
    vector<thread> workers;
    for (TS t = 0; t < NThreads; ++t) {
        workers.emplace_back([&vec, &values, n, t](){
            for (TS i = t; i < n; i += NThreads)
                vec.push_back(values[i].first, values[i].second);
        });
    }
    for (auto &worker : workers)
        worker.join();

    TXX expectedSum = 0;
    for (auto &v : values) expectedSum += v.first;

    TXX actualSum = 0;
    for (TS i = 0; i < vec.size(); ++i) actualSum += vec[i].getValue();

    cout << "DemoRaceCondition: se esperaban " << N << " elementos, "
         << "el Vector quedo con " << vec.size() << endl;
    cout << "  suma esperada = " << expectedSum
         << ", suma obtenida = " << actualSum << endl;

    if (vec.size() != N || actualSum != expectedSum)
        cout << "  *** Race condition detectada: se perdieron inserciones (push_back / resize sin sincronizar) ***" << endl;
    else
        cout << "  No se perdio ningun elemento: el mutex de push_back/resize "
             << "sincroniza correctamente las inserciones concurrentes" << endl;
}*/

/*template <typename Container>
void TestLinkedList(Container &list, const string &filename) {
    ofstream(filename, ios::trunc).close();

    // Pruebas de push_back
    InsertElements(list, {{5, 15}, {1, 11}, {8, 18}, {3, 13}});
    TestContainer(list, filename);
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
    cout << "Tras extracción: ";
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

    cout << "\n";
    PrintColored(cout, "Pruebas para MaxHeap", Color::Yellow);
    MaxHeap maxHeap;
    TestHeap(maxHeap);
}*/

/**
 * @brief Prueba genérica para árboles binarios y AVL.
 *
 * Ejercita inserción, recorridos in-order/pre-order/post-order, aplicación de
 * funciones, eliminación, limpieza, persistencia y asignación.
 *
 * @tparam TreeContainer Tipo del árbol.
 * @param tree Árbol que se prueba.
 * @param filename Archivo usado para las pruebas de persistencia.
 */
template <typename TreeContainer>
void TestBinaryTree(TreeContainer &tree, const string &filename) {
    ofstream(filename, ios::trunc).close();

    // Pruebas de insercion y persistencia
    //InsertElements(tree, {{50, 5}, {20, 2}, {80, 8}, {10, 1}, {30, 3}, {70, 7}, {90, 9}});
    InsertElements(tree, {{40, 6}, {20, 2}, {10, 1}, {25, 4}, {30, 5}, {22, 3}, {50, 7}});
    //InsertElements(tree, {{40, 6}, {20, 2}, {10, 1}, {50, 4}});
    //InsertElements(tree, {{10, 6}, {20, 2}, {40, 1}});
    TestContainer(tree, filename);
    // Recorrido in-order
    TestTraversal(tree);

    print_tree(tree);
    cout << endl;

    cout  << "Aumentar 11\n";
    tree.ApplyFunction(AddOne<TXX>);
    cout << "Arbol tras usar AddOne: " << tree << endl;
    tree.ApplyFunction(AddX<TX, TXX>, TX(10));
    cout << "Arbol tras usar AddX(10): " << tree << endl;

    print_tree(tree);
    cout << endl;

    cout << "IN ORDER\n";
    for (auto& elem: tree.InOrder()) {
        cout << elem << " ";
    }
    cout << endl;
    cout << "IN ORDER Reverse\n";
    for (auto& elem: tree.ReverseInOrder()) {
        cout << elem << " ";
    }
     cout << endl;

     cout << "PRE ORDER\n";
     for (auto& elem: tree.PreOrder()) {
         cout << elem << " ";
     }
     cout << endl;
     cout << "PRE ORDER Reverse\n";
     for (auto& elem: tree.ReversePreOrder()) {
         cout << elem << " ";
     }
      cout << endl;

      cout << "POST ORDER\n";
      for (auto& elem: tree.PostOrder()) {
          cout << elem << " ";
      }
      cout << endl;
      cout << "IN ORDER Reverse\n";
      for (auto& elem: tree.ReversePostOrder()) {
          cout << elem << " ";
      }
       cout << endl;
    /*tree.ApplyFunction(AddOne);
    cout << "Arbol tras usar AddOne: " << tree << endl;
    tree.ApplyFunction(AddX<TX>, TX(10));
    cout << "Arbol tras usar AddX(10): " << tree << endl;*/
    cout << endl;

    tree.remove(41);
    cout << "Remover 41\n\n";
    print_tree(tree);
    cout << endl;

    tree.remove(31);
    cout << "Remover 31\n\n";
    print_tree(tree);
    cout << endl;

    tree.remove(51);
    cout << "Remover 51\n\n";
    print_tree(tree);
    cout << endl;

    tree.remove(61);
    cout << "Remover 61\n\n";
    print_tree(tree);
    cout << endl;

    tree.clear();
    cout << "Arbol luego de usar clear: " << tree << endl;

    // lectura
    TreeContainer new_tree;
    ifstream in(filename);
    in >> new_tree;
    in.close();
    cout << "Arbol leido desde archivo: " << new_tree << endl;

    tree = new_tree;
    cout << "Arbol tras operator=: " << tree << endl;

    cout << "\n\n";
    print_tree(tree);
    cout << endl;

}

/**
 * @brief Demuestra las operaciones de un árbol binario de búsqueda.
 */
void DemoBinaryTree() {
    cout << "\n";
    PrintColored(cout, "Pruebas para BinaryTree", Color::Yellow);
    BinaryTree<BinaryTreeAscTraits<TX, TXX>> tree;
    TestBinaryTree(tree, "binarytree.txt");
}

/**
 * @brief Demuestra las operaciones de un árbol AVL.
 */
void DemoAVLTree() {
    cout << "\n";
    PrintColored(cout, "Pruebas para AVLTree", Color::Yellow);
    AVL_Tree<BinaryTreeAscTraits<TX, TXX>> avltree;
    TestBinaryTree(avltree, "binarytree.txt");
}

/**
 * @brief Demuestra las operaciones del B Tree.
 *
 * Cubre inserción con divisiones de página, búsqueda, eliminación con
 * préstamos/fusiones, aplicación de funciones, persistencia, copia,
 * movimiento e inserción concurrente.
 *
 * @see BTree
 */
void DemoBTree() {
    cout << "\n";
    PrintColored(cout, "Pruebas para BTree", Color::Yellow);
    ofstream("btree.txt", ios::trunc).close();

    using TreeType = BTree<BTreeAscTraits<TX, TXX>>;
    TreeType tree(3);

    // Insercion desordenada: las paginas se dividen cuando se llenan.
    InsertElements(tree, {{40, 6}, {20, 2}, {10, 1}, {25, 4}, {30, 5},
                          {22, 3}, {50, 7}, {5, 8}, {35, 9}, {45, 10}, {60, 11}});
    TestContainer(tree, "btree.txt");
    TestTraversal(tree);
    print_btree(tree);

    cout << "Orden: " << tree.GetOrder()
         << ", altura: " << tree.height()
         << ", claves unicas: " << (tree.unique() ? "si" : "no") << endl;
    cout << "Buscar 25: " << tree.Search(25) << endl;
    cout << "Buscar 99: " << tree.Search(99) << endl;

    // La eliminacion reequilibra las paginas (prestamos y fusiones).
    cout << "Remover 20: " << tree.remove(20) << endl;
    cout << "Remover 99: " << tree.remove(99) << endl;
    print_btree(tree);

    // ApplyFunction se hereda; el B Tree reconstruye el arbol porque las
    // claves pueden cambiar y el invariante de orden debe mantenerse.
    tree.ApplyFunction(AddOne<TXX>);
    cout << "Tras aplicar AddOne: " << tree << endl;
    print_btree(tree);

    // Persistencia: se guardan orden, unicidad y elementos in-order.
    ofstream out("btree.txt");
    out << tree;
    out.close();

    TreeType loaded;
    ifstream in("btree.txt");
    in >> loaded;
    in.close();
    cout << "BTree leido desde btree.txt: " << loaded.size()
         << " elementos, altura " << loaded.height() << endl;

    // Constructor copia y movimiento seguro.
    TreeType copy = tree;
    TreeType moved = std::move(copy);
    cout << "La copia conserva el tamano: "
         << (moved.size() == tree.size() ? "si" : "no")
         << " (la fuente movida quedo con " << copy.size() << " elementos)" << endl;

    // Insercion concurrente: insert() toma el mutex recursivo de ContainerCore.
    const TX N = 256;
    const TX nThreads = 4;
    TreeType concurrent(4);
    vector<thread> workers;
    for (TX t = 0; t < nThreads; ++t) {
        workers.emplace_back([&, t] {
            for (TX i = t; i < N; i += nThreads)
                concurrent.insert(i, i * 10);
        });
    }
    for (auto& worker : workers) worker.join();

    bool allFound = true;
    for (TX i = 0; i < N; ++i)
        allFound = allFound && concurrent.contains(i);
    cout << "BTree concurrente: " << concurrent.size() << " elementos, "
         << "todas las claves presentes: " << (allFound ? "si" : "no") << endl;
}

/**
 * @brief Demuestra las operaciones del B+ Tree.
 *
 * Cubre inserción y divisiones, hojas enlazadas, búsqueda, eliminación con
 * actualización de separadores, aplicación de funciones, persistencia, copia,
 * movimiento e inserción concurrente.
 *
 * @see BPlusTree
 */
void DemoBPlusTree() {
    cout << "\n";
    PrintColored(cout, "Pruebas para BPlusTree", Color::Yellow);
    ofstream("bplustree.txt", ios::trunc).close();

    using TreeType = BPlusTree<BPlusTreeAscTraits<TX, TXX>>;
    TreeType tree(3);

    // En un B+ Tree los datos viven en las hojas y los nodos internos solo
    // contienen claves separadoras; las hojas quedan enlazadas en orden.
    InsertElements(tree, {{40, 6}, {20, 2}, {10, 1}, {25, 4}, {30, 5},
                          {22, 3}, {50, 7}, {5, 8}, {35, 9}, {45, 10}, {60, 11}});
    TestContainer(tree, "bplustree.txt");
    TestTraversal(tree);
    print_bplus_tree(tree);

    cout << "Orden: " << tree.GetOrder()
         << ", altura: " << tree.height()
         << ", claves unicas: " << (tree.unique() ? "si" : "no") << endl;
    cout << "Buscar 25: " << tree.Search(25) << endl;
    cout << "Buscar 99: " << tree.Search(99) << endl;

    // Al eliminar, las hojas se prestan elementos o se fusionan; los
    // separadores internos se actualizan para conservar el enrutamiento.
    cout << "Remover 20: " << tree.remove(20) << endl;
    cout << "Remover 99: " << tree.remove(99) << endl;
    print_bplus_tree(tree);

    // ApplyFunction se hereda y reconstruye el arbol porque las claves
    // pueden cambiar de valor y con ellas el orden de las hojas.
    tree.ApplyFunction(AddOne<TXX>);
    cout << "Tras aplicar AddOne: " << tree << endl;
    print_bplus_tree(tree);

    // Persistencia: se guardan orden, unicidad y elementos in-order.
    ofstream out("bplustree.txt");
    out << tree;
    out.close();

    TreeType loaded;
    ifstream in("bplustree.txt");
    in >> loaded;
    in.close();
    cout << "BPlusTree leido desde bplustree.txt: " << loaded.size()
         << " elementos, altura " << loaded.height() << endl;

    // Constructor copia y movimiento seguro.
    TreeType copy = tree;
    TreeType moved = std::move(copy);
    cout << "La copia conserva el tamano: "
         << (moved.size() == tree.size() ? "si" : "no")
         << " (la fuente movida quedo con " << copy.size() << " elementos)" << endl;

    // Insercion concurrente: insert() toma el mutex recursivo.
    const TX N = 256;
    const TX nThreads = 4;
    TreeType concurrent(4);
    vector<thread> workers;
    for (TX t = 0; t < nThreads; ++t) {
        workers.emplace_back([&, t] {
            for (TX i = t; i < N; i += nThreads)
                concurrent.insert(i, i * 10);
        });
    }
    for (auto& worker : workers) worker.join();

    bool allFound = true;
    for (TX i = 0; i < N; ++i)
        allFound = allFound && concurrent.contains(i);
    cout << "BPlusTree concurrente: " << concurrent.size() << " elementos, "
         << "todas las claves presentes: " << (allFound ? "si" : "no") << endl;
}

/**
 * @brief Demuestra el Merkle Tree.
 *
 * Verifica el hash raíz, las pruebas de inclusión, la detección de datos
 * alterados, la eliminación, la reaplicación de funciones y la copia.
 *
 * @see MerkleTree
 */
void DemoMerkleTree() {
    cout << "\n";
    PrintColored(cout, "Pruebas para MerkleTree", Color::Yellow);

    MerkleTree<MerkleTreeAscTraits<TX, TXX>> tree;
    InsertElements(tree, {{40, 6}, {20, 2}, {10, 1}, {25, 4}, {30, 5}, {22, 3}, {50, 7}});
    cout << "Arbol: " << tree << endl;
    print_tree(tree);

    cout << "Hash raiz: " << hex << tree.rootHash() << dec << endl;
    cout << "Hashes consistentes: " << (tree.verify() ? "si" : "no") << endl;

    // La prueba de inclusion recompone la raiz usando los hashes hermanos.
    auto proof = tree.getProof(30);
    cout << "Prueba de 30: " << (tree.verifyProof(proof) ? "valida" : "invalida") << endl;

    // Si se altera el valor, la prueba deja de recomponer el hash raiz.
    auto tampered = proof;
    tampered.value += 1;
    cout << "Prueba alterada de 30: "
         << (tree.verifyProof(tampered) ? "valida" : "invalida") << endl;

    auto oldRoot = tree.rootHash();
    tree.remove(30);
    cout << "Tras remover 30: " << tree << endl;
    cout << "Hash raiz cambio: " << (tree.rootHash() != oldRoot ? "si" : "no")
         << " (nuevo hash " << hex << tree.rootHash() << dec << ")" << endl;
    cout << "Hashes consistentes: " << (tree.verify() ? "si" : "no") << endl;

    // ApplyFunction modifica los valores en sitio; el arbol recompone sus hashes.
    tree.ApplyFunction(AddOne<TXX>);
    cout << "Tras aplicar AddOne: " << tree << endl;
    cout << "Hashes consistentes: " << (tree.verify() ? "si" : "no") << endl;

    MerkleTree<MerkleTreeAscTraits<TX, TXX>> copy = tree;
    cout << "La copia conserva el hash raiz: "
         << (copy.rootHash() == tree.rootHash() ? "si" : "no") << endl;
}

/**
 * @brief Demuestra la tabla hash con buckets AVL.
 *
 * Cubre acceso tipo mapa, rehash con colisiones, recorridos, búsqueda,
 * eliminación, actualización de referencias, aplicación de funciones y
 * persistencia.
 *
 * @see HashTable
 */
void DemoHashTable() {
    cout << "\n";
    PrintColored(cout, "Pruebas para HashTable (buckets AVL)", Color::Yellow);
    ofstream("hashtable.txt", ios::trunc).close();

    // Insercion de elementos; la tabla crece sola al superar el load factor.
    HashTable<HashTableAscTraits<TX, TXX>> table;
    InsertElements(table, {{40, 6}, {15, 2}, {70, 7}, {25, 4}, {55, 5}, {22, 3}, {50, 8}, {10, 1}, {30, 9}});
    cout << table << endl;

    // Acceso tipo mapa: devuelve la referencia asociada a la clave.
    cout << "table[25] = " << table[25] << endl;
    table[25] = 44;
    cout << "table[25] = " << table[25] << endl;

    // Capacidad pequena a proposito para que se vean las colisiones:
    // cada bucket es un AVL y guarda sus nodos ordenados.
    table.rehash(7);

    TestContainer(table, "hashtable.txt");

    // Recorridos: como el orden depende de los buckets (no es globalmente
    // ordenado como en un arbol), no usamos TestTraversal, cuyo FirstThat
    // asume que el primer elemento es el minimo.
    cout << "Forward traversal:  [";
    table.call(PrintNode<typename HashTable<HashTableAscTraits<TX, TXX>>::Node>, cout);
    cout << "]" << endl;
    cout << "Backward traversal: [";
    table.rcall(PrintNode<typename HashTable<HashTableAscTraits<TX, TXX>>::Node>, cout);
    cout << "]" << endl;
    auto& firstEven = table.FirstThat([](auto& node) { return node.getValue() % 2 == 0; });
    cout << "FirstThat (primer valor par): " << firstEven << endl;

    cout << "Factor de carga: " << table.load_factor() << endl;

    print_hash_table(table);

    // Busqueda directa por clave (usa el hash, no recorre toda la tabla)
    cout << "Buscar 70: " << table.search(70) << endl;
    cout << "Remover 40: " << table.remove(40) << endl;
    cout << "Buscar 40: " << (table.findNodePtr(40) ? "encontrado" : "no encontrado") << endl;

    // push_back con una clave existente actualiza su referencia
    table.push_back(15, 99);
    cout << "Tras push_back(15,99): " << table << endl;

    // ApplyFunction reconstruye los buckets porque cambian las claves
    table.ApplyFunction(AddOne<TXX>);
    cout << "Tras aplicar AddOne: " << table << endl;

    // Lectura y asignacion
    HashTable<HashTableAscTraits<TX, TXX>> new_table;
    ifstream in("hashtable.txt");
    in >> new_table;
    in.close();
    cout << "Tabla leida desde archivo: " << new_table << endl;
    table = new_table;
    cout << "Tabla tras operator=: " << table << endl;

    print_hash_table(table);
}

/**
 * @brief Demuestra el grafo con el mapa de Rumania de Russell & Norvig.
 *
 * Construye el mapa de carreteras, calcula caminos con A* y Dijkstra,
 * serializa el grafo, genera visualizaciones VTK/VTP y comprueba la inserción
 * concurrente de vértices y aristas.
 *
 * @see BaseGraph
 */
void DemoGraph() {
    cout << "\n";
    PrintColored(cout, "Pruebas para Graph: mapa de Rumania (Russell & Norvig)", Color::Yellow);

    using GraphType = Graph<GraphAscTraits<string, TXX>>;
    using ConcurrentGraphType = Graph<GraphAscTraits<TX, TXX>>;

    ofstream("graph.txt", ios::trunc).close();

    // Mapa de carreteras de Rumania del libro "Artificial Intelligence: A
    // Modern Approach" (Russell & Norvig). Las coordenadas estan en km sobre
    // un plano local con origen en Bucarest, x hacia el este e y hacia el
    // norte. Para cada ciudad se uso el rumbo geografico real respecto a
    // Bucarest y un radio igual a su distancia en linea recta en el libro.
    // Asi, la distancia euclidiana a Bucarest coincide con la tabla y la
    // heuristica de A* se obtiene directamente de las coordenadas, no de un
    // valor almacenado en la referencia.
    GraphType romania;
    auto addCity = [&](const string& city, TD x, TD y) {
        romania.addVertex(city, 0, x, y, 0.0);
    };

    addCity("Arad",            -319.964, 177.704);
    addCity("Bucharest",          0.000,   0.000);
    addCity("Craiova",         -159.821,  -7.575);
    addCity("Drobeta",         -240.732,  24.739);
    addCity("Eforie",           158.380, -28.928);
    addCity("Fagaras",          -85.077, 154.071);
    addCity("Giurgiu",          -13.403, -75.824);
    addCity("Hirsova",          148.028,  29.811);
    addCity("Iasi",              78.416, 211.960);
    addCity("Lugoj",           -222.051, 101.141);
    addCity("Mehadia",         -236.283,  47.447);
    addCity("Neamt",             16.863, 233.392);
    addCity("Oradea",          -275.042, 262.206);
    addCity("Pitesti",          -89.416,  44.775);
    addCity("Rimnicu_Vilcea",  -168.219,  94.611);
    addCity("Sibiu",           -177.140, 180.639);
    addCity("Timisoara",       -303.479, 127.048);
    addCity("Urziceni",          64.141,  47.812);
    addCity("Vaslui",            89.551, 177.712);
    addCity("Zerind",          -302.830, 219.477);

    // Carreteras y distancias en km (grafo no dirigido).
    romania.addEdge("Arad", "Zerind", 75);
    romania.addEdge("Arad", "Sibiu", 140);
    romania.addEdge("Arad", "Timisoara", 118);
    romania.addEdge("Zerind", "Oradea", 71);
    romania.addEdge("Oradea", "Sibiu", 151);
    romania.addEdge("Sibiu", "Fagaras", 99);
    romania.addEdge("Sibiu", "Rimnicu_Vilcea", 80);
    romania.addEdge("Timisoara", "Lugoj", 111);
    romania.addEdge("Lugoj", "Mehadia", 70);
    romania.addEdge("Mehadia", "Drobeta", 75);
    romania.addEdge("Drobeta", "Craiova", 120);
    romania.addEdge("Craiova", "Rimnicu_Vilcea", 146);
    romania.addEdge("Craiova", "Pitesti", 138);
    romania.addEdge("Rimnicu_Vilcea", "Pitesti", 97);
    romania.addEdge("Pitesti", "Bucharest", 101);
    romania.addEdge("Fagaras", "Bucharest", 211);
    romania.addEdge("Bucharest", "Giurgiu", 90);
    romania.addEdge("Bucharest", "Urziceni", 85);
    romania.addEdge("Urziceni", "Hirsova", 98);
    romania.addEdge("Urziceni", "Vaslui", 142);
    romania.addEdge("Vaslui", "Iasi", 92);
    romania.addEdge("Iasi", "Neamt", 87);
    romania.addEdge("Hirsova", "Eforie", 86);

    cout << "Grafo de Rumania:\n" << romania;
    cout << "Ciudades: " << romania.size()
         << ", carreteras: " << romania.edges().size() << endl;

    // La heuristica se calcula con la distancia euclidiana entre coordenadas.
    // Para Arad -> Bucharest coincide con la distancia en linea recta del
    // ejemplo del libro (366 km).
    cout << "Heuristica Arad -> Bucharest desde coordenadas: "
         << GraphType::euclideanHeuristic(
                *romania.findNodePtr("Arad"),
                *romania.findNodePtr("Bucharest"))
         << " km" << endl;

    auto path = romania.astar("Arad", "Bucharest");
    cout << "A* (distancia euclidiana desde coordenadas) Arad -> Bucharest: "
         << path << endl;

    auto dijkstraPath = romania.dijkstra("Arad", "Bucharest");
    cout << "Dijkstra Arad -> Bucharest: " << dijkstraPath << endl;

    // Persistencia: el operador << guarda ciudades, carreteras, pesos y posiciones.
    ofstream out("graph.txt");
    out << romania;
    out.close();

    GraphType loaded;
    ifstream in("graph.txt");
    in >> loaded;
    in.close();
    cout << "Grafo leido desde graph.txt: " << loaded.size()
         << " ciudades, " << loaded.edges().size() << " carreteras" << endl;
    cout << "A* sobre el grafo leido: "
         << loaded.astar("Arad", "Bucharest") << endl;

    // Visualizacion: VTK legacy y VTP XML con las ciudades y las distancias
    // dibujadas junto a los nodos y sobre las aristas. Ambos archivos pueden
    // abrirse con ParaView y tambien incluyen las etiquetas y los metadatos.
    romania.writeVTK("graph.vtk", path);
    romania.writeVTP("graph.vtp", path);
    cout << "Visualizaciones VTK/VTP escritas en graph.vtk y graph.vtp "
            "(ciudades, distancias, etiquetas, grados y pesos)" << endl;

    // Insercion concurrente de vertices y aristas. Los metodos publicos
    // toman el mutex recursivo de ContainerCore, por lo que no se pierden
    // actualizaciones aunque varios hilos trabajen sobre el mismo grafo.
    const TX N = 256;
    const TX nThreads = 4;
    ConcurrentGraphType concurrent;
    vector<thread> workers;
    for (TX t = 0; t < nThreads; ++t) {
        workers.emplace_back([&, t] {
            for (TX i = t; i < N; i += nThreads)
                concurrent.addVertex(i, i * 10, i, i % 7, 0.0);
        });
    }
    for (auto& worker : workers) worker.join();

    workers.clear();
    for (TX t = 0; t < nThreads; ++t) {
        workers.emplace_back([&, t] {
            for (TX i = t; i + 1 < N; i += nThreads)
                concurrent.addEdge(i, i + 1, 1.0);
        });
    }
    for (auto& worker : workers) worker.join();

    auto concurrentPath = concurrent.astar(0, N - 1);
    cout << "Grafo concurrente: " << concurrent.size() << " vertices, "
         << concurrent.edges().size() << " aristas" << endl;
    cout << "A* sobre grafo concurrente: " << (concurrentPath.found ? "camino encontrado" : "sin camino")
         << " (longitud " << concurrentPath.vertices.size() << ")" << endl;

    GraphType copy = romania;
    cout << "La copia conserva la carretera Bucharest-Giurgiu: "
         << (copy.hasEdge("Bucharest", "Giurgiu") ? "si" : "no") << endl;
}

/**
 * @brief Demuestra el R Tree.
 *
 * Inserta parcelas rectangulares, consulta una ventana espacial, serializa y
 * carga el árbol, comprueba la copia y exporta sus MBR a VTK.
 *
 * @see RTree
 */
void DemoRTree() {
    cout << "\n";
    PrintColored(cout, "Pruebas para RTree (insercion, consulta y VTK)", Color::Yellow);

    using TreeType = RTree<RTreeAscTraits<TX, TXX>>;

    ofstream("rtree.txt", ios::trunc).close();

    // Cada valor representa una parcela/objeto espacial y su rectangulo MBR.
    struct Plot {
        TD x, y, width, height;
    };
    const vector<Plot> plots = {
        { 5,  5, 20, 15}, {30, 10, 18, 12}, {55,  5, 15, 10},
        {75, 12, 18, 20}, {10, 30, 25, 15}, {40, 28, 20, 20},
        {65, 32, 15, 12}, {85, 30, 10, 15}, { 5, 55, 18, 18},
        {28, 52, 22, 20}, {55, 55, 20, 18}, {80, 50, 15, 20},
        {15, 80, 20, 12}, {42, 78, 18, 15}, {65, 80, 25, 12}
    };

    TreeType tree(4);
    for (TS i = 0; i < plots.size(); ++i) {
        const auto& p = plots[i];
        tree.insert(static_cast<TX>(i), 1000 + static_cast<TXX>(i),
                    p.x, p.y, p.x + p.width, p.y + p.height);
    }

    cout << "Entradas: " << tree.size()
         << ", altura: " << tree.height()
         << ", max/min por nodo: " << tree.maxEntries() << "/" << tree.minEntries()
         << ", MBR raiz: " << tree.rootBox() << endl;
    cout << tree;

    // Consulta espacial: parcelas que intersectan la ventana indicada.
    const RTreeRect window(35, 25, 70, 55);
    auto found = tree.query(window);
    cout << "Consulta " << window << ": " << found.size() << " entradas";
    for (const auto& node : found) cout << " " << node.getValue();
    cout << endl;

    // Persistencia y copia.
    ofstream out("rtree.txt");
    out << tree;
    out.close();

    TreeType loaded;
    ifstream in("rtree.txt");
    in >> loaded;
    in.close();
    cout << "RTree leido desde rtree.txt: " << loaded.size()
         << " entradas, altura " << loaded.height() << endl;

    TreeType copy = tree;
    cout << "La copia conserva las entradas: "
         << (copy.size() == tree.size() ? "si" : "no") << endl;

    // Visualizacion: MBRs internas, rectangulos de las entradas y sus centros.
    tree.writeVTK("rtree.vtk");
    cout << "Visualizacion VTK escrita en rtree.vtk" << endl;
}

/** @name Operaciones aritméticas de ejemplo
 *  Funciones auxiliares usadas por DemoPointersToFunctions (actualmente
 *  comentada).
 *  @{ */

/**
 * @brief Suma dos enteros.
 * @param a Primer operando.
 * @param b Segundo operando.
 * @return La suma `a + b`.
 */
TX suma(TX a, TX b)           {    return a+b;    }

/**
 * @brief Resta dos enteros.
 * @param a Primer operando.
 * @param b Segundo operando.
 * @return La resta `a - b`.
 */
TX resta(TX a, TX b)          {    return a-b;    }

/**
 * @brief Multiplica dos enteros.
 * @param a Primer operando.
 * @param b Segundo operando.
 * @return El producto `a * b`.
 */
TX multiplicacion(TX a, TX b) {    return a*b;    }

/**
 * @brief Divide dos enteros.
 * @param a Dividendo.
 * @param b Divisor; debe ser distinto de cero.
 * @return El cociente `a / b`.
 */
TX division(TX a, TX b)       {    return a/b;    }

/** @} */

// void DemoPointersToFunctions(){
//     cout << "\n";
//     PrintColored(cout, "Pruebas para Punteros a Funciones", Color::Yellow);
//     TX (*pFunc1)(TX,TX) = &suma;
//     TX x = 5, y = 10;
//     cout << "Suma(1) de " << x << " y " << y << " es: " << pFunc1(x,y) << endl;

//     auto pFunc2 = &suma;
//     cout << "Suma de " << x << " y " << y << " es: " << pFunc2(x,y) << endl;

//     TX ope;
//     cout << "Ingrese operacion a realizar (0: suma, 1: resta, 2: multiplicacion, 3: division): ";
//     cin >> ope;
//     switch(ope){
//         case 0: pFunc1 = &suma;           break;
//         case 1: pFunc1 = &resta;          break;
//         case 2: pFunc1 = &multiplicacion; break;
//         case 3: pFunc1 = &division;       break;
//         default: cout << "Operacion invalida" << endl; return;
//     }
//     cout << "Suma (switch) de " << x << " y " << y << " es: " << pFunc1(x,y) << endl;

//     TX (*vpf[4])(TX,TX) = {&suma, &resta, &multiplicacion, &division};
//     cout << "Ingrese operacion a realizar (0: suma, 1: resta, 2: multiplicacion, 3: division): ";
//     cin >> ope;
//     TX rpta = (*vpf[ope])(x,y);
//     cout << "Suma (vpf): " << rpta << endl;

//     using FuncPtr = TX(*)(TX,TX);
//     map<TX, FuncPtr> m1 = {
//         {0, &suma},
//         {5, &resta},
//         {8, &multiplicacion},
//         {9, &division}
//     };
//     cout << "Ingrese operacion a realizar (0: suma, 5: resta, 8: multiplicacion, 9: division): ";
//     cin >> ope;
//     rpta = m[ope](x,y);
//     cout << "Suma (map): " << rpta << endl;

//     enum OPE_TYPE {
//         SUMA = 0,
//         RESTA = 1,
//         MULTIPLICACION = 2,
//         DIVISION = 3
//     };
//     map<OPE_TYPE, FuncPtr> m2 = {
//         {OPE_TYPE::SUMA, &suma},
//         {OPE_TYPE::RESTA, &resta},
//         {OPE_TYPE::MULTIPLICACION, &multiplicacion},
//         {OPE_TYPE::DIVISION, &division}
//     };
//     cout << "Ingrese operacion a realizar (" << OPE_TYPE::SUMA << ": suma, " << OPE_TYPE::RESTA << ": resta, " << OPE_TYPE::MULTIPLICACION << ": multiplicacion, " << OPE_TYPE::DIVISION << ": division): ";
//     cin >> ope;
//     rpta = m2[ope](x,y);
//     cout << "Suma (map con enum): " << rpta << endl;
// }
