/**
 * @file demo_utils.h
 * @ingroup demos
 * @brief Ayudantes que comparten varias demos: carpeta de salida, funciones para `call`/`apply`
 * y pruebas genéricas de recorrido, lectura desde archivo y ciclo de vida de los árboles.
 */

#ifndef __DEMO_UTILS_H__
#define __DEMO_UTILS_H__
#include <cmath>
#include <filesystem>
#include <iostream>
#include <ostream>
#include <fstream> // ofstream para escribir en archivo
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <map>
#include "../containers/vector.h"
#include "../containers/lists/linked_list.h"
#include "../containers/lists/double_linked_list.h"
#include "../containers/lists/circular_linked_list.h"
#include "../containers/lists/circular_double_linked_list.h"
#include "../containers/lists/deque.h"
#include "../containers/trees/heap.h"
#include "../containers/trees/binary_tree.h"
#include "../containers/trees/avl_tree.h"
#include "../containers/hash_table.h"
#include "../containers/trees/merkle_tree.h"
#include "../containers/trees/b_tree.h"
#include "../containers/trees/b_plus_tree.h"
#include "../containers/graphs/graph.h"
#include "../containers/trees/r_tree.h"
#include "../utilities/print_colored.h"
#include "../utilities/gotoxy.h"
#include "../utilities/render.h"
#include "../utilities/layouts.h"
#include "demos.h"
using namespace std;   // solo para las demos

inline filesystem::path OUTPUT_DIR_PATH = "output";   ///< Carpeta donde las demos escriben sus archivos.

/** @brief Crea `OUTPUT_DIR_PATH` si no existe; si no se puede, lo avisa (sin excepciones). */
inline void init_directories() {
    error_code error;
    if (filesystem::create_directories(OUTPUT_DIR_PATH, error))
        cout << "Carpeta " << OUTPUT_DIR_PATH << " creada exitosamente.\n";
    else if (error)
        cout << "Error del sistema de archivos: " << error.message() << endl;
}

/** @brief Suma 1 al valor del nodo (para `ApplyFunction`). */
inline void AddOne(GeneralNode<TX> &node) {
    node.value() += 1;
}

/** @brief Suma `x` al valor del nodo (para `ApplyFunction`). */
template <typename T>
void AddX(GeneralNode<T> &node, T x) {
    node.value() += x;
}

/** @brief Eleva al cuadrado el valor del nodo (para `ApplyFunction`). */
inline void Square(GeneralNode<TX> &node) {
    node.value() *= node.value();
}

/** @brief Deja el valor del nodo módulo `x` (para `ApplyFunction`). */
template <typename T>
void ModX(GeneralNode<T> &node, T x) {
    node.value() %= x;
}

/**
 * @brief Predicado para `FirstThat`: `true` si el valor del nodo es mayor que `threshold`.
 *
 * Genérico en `Node` y `T` para servir a contenedores de `int` y de `string`.
 */
template <typename Node, typename T>
bool IsGreaterThan(Node &node, T threshold) {
    return node.getValue() > threshold;
}

/** @brief Predicado para `FirstThat`: `true` si el valor del nodo es `target`. */
template <typename Node, typename T>
bool IsEqualTo(Node &node, T target) {
    return node.getValue() == target;
}

/** @brief Escribe el nodo seguido de un espacio (para `ApplyFunction`). */
template <typename Node>
void PrintNode(Node &node, ostream &os) {
    os << node << " ";
}
const TX NThreads = 5;   ///< Hilos de la demo de concurrencia.

/**
 * @brief Inserta una por una cada pareja (valor, ref) de `values`.
 *
 * La inserción concurrente queda aislada en `DemoRaceCondition()`, donde se estudia ese problema.
 */
template <typename Container>
void InsertElements(Container &container,
                     const vector<pair<typename Container::value_type, Ref>> &values) {
    for (const auto &v : values)
        container.push_back(v.first, v.second);
}

/** @brief Prueba básica de un contenedor: inserción, impresión, recorridos y funciones de los mixins. */
template <typename Container>
void TestContainer(Container &container,
                    const vector<pair<typename Container::value_type, Ref>> &values,
                    const string &filename) {
    init_directories();
    InsertElements(container, values);

    // Impresion usando operador de inserción
    cout << "Container using operator<<: ";
    cout << container;
    cout << endl;

    // Escritura hacia un archivo, en modo append para acumular cada estado
    // (el archivo se deja vacio una vez al inicio, ver DemoVector)
    std::filesystem::path file_path = OUTPUT_DIR_PATH / filename;
    ofstream of(file_path, ios::app);
    of << container;
    of << endl;
    of.close();

    // Escritura en pantalla usando cout directamente (operator<<)
    cout << "Container using cout directly: ";
    cout << container << endl;
}

/** @brief Recorre hacia adelante (`begin`/`end`) y hacia atrás (`rbegin`/`rend`), imprimiendo cada sentido. */
template <typename Container>
void TestTraversal(Container &container, const typename Container::value_type &threshold) {
    using Node      = typename Container::Node;
    using ValueType = typename Container::value_type;

    cout << "Forward traversal:  [";
    container.call(PrintNode<Node>, cout);
    cout << "]" << endl;

    cout << "Backward traversal: [";
    container.rcall(PrintNode<Node>, cout);
    cout << "]" << endl;

    cout << "Vista invertida (operator<<): " << container.reversed() << endl;

    Node &found = container.FirstThat(IsGreaterThan<Node, ValueType>, threshold);
    cout << "FirstThat (primer valor > " << threshold << "): " << found << endl;

    Node &rev_found = container.reversed().FirstThat(IsGreaterThan<Node, ValueType>, threshold);
    cout << "reversed().FirstThat (ultimo valor > " << threshold << "): " << rev_found << endl;
}

/** @brief Recorre solo hacia adelante (para contenedores sin `rbegin`, como `LinkedList`). */
template <typename Container>
void TestForwardTraversal(Container &container, const typename Container::value_type &threshold) {
    using Node      = typename Container::Node;
    using ValueType = typename Container::value_type;

    cout << "Probar call con std::cout";
    container.call(PrintNode<Node>, cout);
    cout << endl;

    cout << "Probar iterador crudo para impresión:";
    for (auto &&node : container)
        cout << node << " ";
    cout << endl;

    Node &found = container.FirstThat(IsGreaterThan<Node, ValueType>, threshold);
    cout << "FirstThat (primer valor > " << threshold << "): " << found << endl;
}

// Pruebas comunes para árboles

/** @brief Prueba copia, movimiento, `clear` y reinserción de un árbol. */
template <typename Tree>
void TestTreeCopyAndClear(Tree& tree, const string& treeName) {

    // --------------------------------------------------
    // COPY CONSTRUCTOR
    // --------------------------------------------------

    cout << "-- PRUEBAS DE COPY CONSTRUCTOR --\n";

    Tree copiedTree(tree);

    cout << "Arbol original:\n" << tree << endl;
    cout << "Arbol copiado:\n" << copiedTree << endl;

    copiedTree.clear();

    cout << "Arbol copiado luego de clear:\n" << copiedTree << endl;
    cout << "Arbol original (sin cambios):\n" << tree << endl;

    // --------------------------------------------------
    // MOVE CONSTRUCTOR
    // --------------------------------------------------

    cout << "-- PRUEBAS DE MOVE CONSTRUCTOR --\n";

    Tree sourceTree(tree);
    Tree movedTree(std::move(sourceTree));

    cout << "Arbol movido:\n" << movedTree << endl;
    cout << "Arbol de origen (queda vacio):\n" << sourceTree << endl;

    // --------------------------------------------------
    // CLEAR AND REINSERTION
    // --------------------------------------------------

    cout << "-- PRUEBAS DE CLEAR --\n";

    Vector<VectorAscTraits<typename Tree::value_type>> saved;
    for (auto& node : tree) {
        if (saved.size() == 3) break;
        saved.push_back(node.getValue(), node.getRef());
    }

    tree.clear();

    cout << treeName << " luego de clear:\n" << tree << endl;

    for (size_t i = 0; i < saved.size(); ++i)
        tree.push_back(saved[i].getValue(), saved[i].getRef());

    cout << treeName << " luego de reinsertar:\n" << tree << endl;
}

/** @brief Prueba las operaciones de un árbol vacío (no deben fallar). */
template <typename Tree>
void TestEmptyTree() {
    cout << "-- PRUEBAS DE ARBOL VACIO --\n";

    Tree emptyTree;

    cout << "Arbol vacio: " << emptyTree << endl;
    cout << "begin() == end(): " << (emptyTree.begin() == emptyTree.end()) << endl;
}

/** @brief Escribe el contenedor en un archivo y lo vuelve a leer en uno nuevo. */
template <typename Container>
void TestReadFile(const Container& container, const string& name, const string& filename) {
    init_directories();
    std::filesystem::path file_path = OUTPUT_DIR_PATH / filename;
    ofstream of(file_path);
    of << container;
    of.close();

    Container loaded;
    ifstream in(file_path);
    in >> loaded;
    in.close();

    cout << name << " escrito: " << container << endl;
    cout << name << " leido:   " << loaded << endl;
}

/** @brief Ciclo de vida completo: lectura desde archivo, copia y movimiento, `clear` y árbol vacío. */
template <typename Tree>
void TestTreeLifeCycle(Tree& tree, const string& treeName, const string& filename) {
    TestReadFile(tree, treeName, filename);
    TestTreeCopyAndClear(tree, treeName);
    TestEmptyTree<Tree>();
}

/** @brief Inserta en un R-Tree 20 lugares de un mapa de 100 x 100 (puntos y rectángulos). */
template <typename Tree>
void InsertMapPlaces(Tree& tree) {
    using Box = typename Tree::Box;
    tree.insert(Box(10, 80), "Colegio");
    tree.insert(Box(25, 70), "Hospital");
    tree.insert(Box(40, 85), "Mercado");
    tree.insert(Box(15, 55), "Banco");
    tree.insert(Box(70, 80), "Comisaria");
    tree.insert(Box(85, 90), "Biblioteca");
    tree.insert(Box(60, 60), "Cine");
    tree.insert(Box(90, 65), "Farmacia");
    tree.insert(Box(20, 20), "Grifo");
    tree.insert(Box(35, 30), "Panaderia");
    tree.insert(Box(75, 25), "Museo");
    tree.insert(Box(50, 5, 70, 20), "Estadio");
    tree.insert(Box(45, 35, 60, 50), "Parque");
    tree.insert(Box(5, 30, 18, 45), "Lago");
    tree.insert(Box(78, 40, 95, 55), "Universidad");
    tree.insert(Box(50, 75), "Plaza");
    tree.insert(Box(55, 78), "Iglesia");
    tree.insert(Box(30, 50), "Teatro");
    tree.insert(Box(80, 10), "Hotel");
    tree.insert(Box(88, 5, 99, 30), "Aeropuerto");
}

#endif // __DEMO_UTILS_H__
