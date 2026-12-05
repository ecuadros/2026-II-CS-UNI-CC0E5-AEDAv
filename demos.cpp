/**
 * @file demos.cpp
 * @ingroup demos
 * @brief Implementación de las funciones de demostración declaradas en `demos.h`.
 */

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
#include "containers/vector.h"
#include "containers/lists/linked_list.h"
#include "containers/lists/double_linked_list.h"
#include "containers/lists/circular_linked_list.h"
#include "containers/lists/circular_double_linked_list.h"
#include "containers/lists/deque.h"
#include "containers/trees/heap.h"
#include "containers/trees/binary_tree.h"
#include "containers/trees/avl_tree.h"
#include "containers/hash_table.h"
#include "containers/trees/merkle_tree.h"
#include "containers/trees/b_tree.h"
#include "containers/trees/b_plus_tree.h"
#include "containers/graphs/graph.h"
#include "containers/trees/r_tree.h"
#include "utilities/print_colored.h"
#include "utilities/gotoxy.h"
#include "utilities/render.h"
#include "utilities/layouts.h"
#include "demos.h"
using namespace std;

filesystem::path OUTPUT_DIR_PATH = "output";

void init_directories() {
    try {
        if (filesystem::create_directories(OUTPUT_DIR_PATH)) {
            cout << "Carpeta" << OUTPUT_DIR_PATH << " creada exitosamente.\n";
        }
    } catch (const filesystem::filesystem_error& e) {
        cout << "Error del sistema de archivos: " << e.what() << endl;
    }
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

template <typename Node, typename T>
bool IsEqualTo(Node &node, T target) {
    return node.getValue() == target;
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

// Prueba los recorridos del Container hacia adelante (begin/end) y hacia
// atras (rbegin/rend) solamente, imprimiendo los elementos en cada sentido.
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

// Prueba los recorridos hacia únicamente hacia adelante, especialmente para una LinkedList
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

void DemoVector() {
    cout << styled(" █ Pruebas del contenedor Vector ").pure_black().bg_bright_yellow() << "\n\n";
    // Dejamos los archivos vacios para que TestContainer acumule (append)
    // el estado del container tras cada paso
    ofstream("vector.txt", ios::trunc).close();

    // Cada elemento es una pareja (valor, ref) que e guarda en un Node;
    // el constructor initializer_list arma el Vector inicial de una vez
    Vector<VectorAscTraits<TX>> vec({{0, 10}, {1, 11}, {2, 12}, {3, 13}, {4, 14}});
    TestContainer(vec, {{5, 15}, {6, 16}, {7, 17}, {8, 18}, {9, 19}}, "vector.txt");
    TestTraversal(vec, 5);

    ofstream("vector_str.txt", ios::trunc).close();
    Vector<VectorAscTraits<string>> strVec;
    TestContainer(strVec, {{"Hello", 1}, {"World", 2}}, "vector_str.txt");
    TestTraversal(strVec, "Hello");
}


// Callable
template <typename V, typename PrinterType>
concept IsCallableWith = requires(const V& v, PrinterType p) { v.call(p, std::cout); };
// Searchable
template <typename V, typename PredType, typename KeyType>
concept IsSearchableWith = requires(const V& v, PredType pred, const KeyType& key) { v.FirstThat(pred, key); };
// Applicable
template <typename V, typename MapperFunc>
concept IsApplicableWith = requires(V& v, MapperFunc f) { v.ApplyFunction(f); };
// Printable
template <typename V>
concept IsPrintable = requires(std::ostream& os, const V& v) { os << v; };

void TestCustomVector() {
    BaseVector<VectorAscTraits<TX>, Callable, Applicable, Searchable, Reversible> 
        vec({{0, 10}, {1, 11}, {2, 12}, {3, 13}, {4, 14}});
    auto rev = vec.reversed();
    using RevView = decltype(rev);
    using Node    = typename RevView::Node;

    cout << "Si a continuación no hay mensajes de error, "
         << "el contenedor ajustó sus mixins a lo pedido por el cliente." << endl;

    // Validamos Callable
    static_assert(
        IsCallableWith<RevView, decltype(&PrintNode<Node>)>,
        "Test Fallido: RevView debería ser Callable."
    );

    // Validamos Searchable
    static_assert(
        IsSearchableWith<RevView, decltype(&IsGreaterThan<Node, TX>), TX>,
        "Test Fallido: RevView debería ser Searchable con claves TX."
    );

    // Verificamos que Applicable y Printable fallan exitosamente
    static_assert(
        !IsApplicableWith<RevView, decltype(&AddOne)>,
        "Test Fallido: RevView NO debería permitir ApplyFunction."
    );
    static_assert(
        !IsPrintable<RevView>,
        "Test Fallido: RevView NO debería conservar el comportamiento Printable."
    );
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
    init_directories();
    std::filesystem::path file_path = OUTPUT_DIR_PATH / filename;
    ofstream(file_path, ios::trunc).close();

    // Pruebas de push_back
    TestContainer(list, {{5, 15}, {1, 11}, {8, 18}, {3, 13}}, filename);
    TestForwardTraversal(list, 5);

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
    ifstream in(file_path);
    in >> new_list;
    in.close();
    cout << "Lista leida desde archivo: " << new_list << endl;
    TestForwardTraversal(new_list, 5);

    list = new_list;
}

template <typename DoubleContainer>
void TestDoubleLinkedListSpecifics(DoubleContainer &list) {
    TestTraversal(list, 5);

    list.clear();
    list.insert(5, 50);
    list.insert(1, 10);
    list.insert(9, 90);
    list.insert(6, 60);
    cout << "Lista tras inserts en cabeza, cola y medio: " << list << endl;
    TestTraversal(list, 5);
}

void DemoLinkedList()
{
    cout << "\n";
    cout << styled(" █ Pruebas para LinkedList ").pure_black().bg_bright_yellow() << "\n\n";
    LinkedList<LinkedListAscTraits<TX>> list;
    TestLinkedList(list, "linked_list.txt");

    cout << "\n";
    cout << styled(" █ Pruebas para DoubleLinkedList ").pure_black().bg_bright_yellow() << "\n\n";
    DoubleLinkedList<DoubleLinkedListAscTraits<TX>> dlist;
    TestLinkedList(dlist, "double_linked_list.txt");
    TestDoubleLinkedListSpecifics(dlist);

    cout << "\n";
    cout << styled(" █ Pruebas para CircularLinkedList ").pure_black().bg_bright_yellow() << "\n\n";
    CircularLinkedList<LinkedListAscTraits<TX>> clist;
    TestLinkedList(clist, "circular_linked_list.txt");

    cout << styled(" ◉ Diagrama de Lista Enlazada Circular (Personalizado con Lambda y Color): ").pure_black().bg_bright_cyan() << "\n";
    istringstream ss("[(51,15),(1,11),(8,18),(3,13),(45,16),(71,1),(28,8),(32,3),(15,5),(51,15),(1,11),(8,18),(15,5),(10,21),(81,28),(13,23)]");
    ss >> clist;
    clist.draw(
        CircularListLayout{[](const auto& node) {
            auto val = node.getValue();
            if (val > 50) {
                return styled(val).bright_red().bold().str();
            } else if (val % 2 == 0) {
                return styled(val).bright_green().bold().str();
            } else {
                return styled(val).bright_yellow().str();
            }
        }},
        ConsoleGraphRenderer(cout)
    );
    cout << endl;

    cout << "\n";
    cout << styled(" █ Pruebas para CircularDoubleLinkedList ").pure_black().bg_bright_yellow() << "\n\n";
    CircularDoubleLinkedList<DoubleLinkedListAscTraits<TX>> cdlist;
    TestLinkedList(cdlist, "circular_double_linked_list.txt");
    TestDoubleLinkedListSpecifics(cdlist);

    cout << styled(" ◉ Diagrama de Lista Circular Doblemente Enlazada (Truecolor RGB / Cyan): ").pure_black().bg_bright_cyan() << "\n";
    cdlist.draw(
        CircularListLayout{[](const auto& node) {
            auto val = node.getValue();
            return styled(val).rgb(0, 220, 255).bold().str();
        }},
        ConsoleGraphRenderer(cout)
    );
    cout << endl;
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
    cout << styled(" █ Pruebas para MinHeap ").pure_black().bg_bright_yellow() << "\n\n";
    MinHeap minHeap;
    TestHeap(minHeap);

    cout << "\n";
    cout << styled(" █ Pruebas para MaxHeap ").pure_black().bg_bright_yellow() << "\n\n";
    MaxHeap maxHeap;
    TestHeap(maxHeap);
}

// Función que calcula un color pseudo-aleatorio consistente basado en operaciones modulares sobre el valor del nodo
template <typename T>
std::string get_modular_node_color(const T& val) {
    static const Color palette[] = {
        Color::BrightRed,
        Color::BrightGreen,
        Color::BrightYellow,
        Color::BrightBlue,
        Color::BrightMagenta,
        Color::BrightCyan,
        Color::Cyan,
        Color::Green
    };
    constexpr size_t N = sizeof(palette) / sizeof(palette[0]);
    size_t idx = static_cast<size_t>(((val * 5 + 3) % N + N) % N);
    return styled(val).add(palette[idx]).bold().str();
}

// contenedor instanciado como tipo concreto
template < typename TreeContainer >
void TestBinaryTreeGeneral(TreeContainer &tree, const string &filename) {
    init_directories();
    std::filesystem::path file_path = OUTPUT_DIR_PATH / filename;
    ofstream(file_path, ios::trunc).close();

    using ValueType = typename TreeContainer::value_type;


    // Pruebas de insercion y persistencia
    TestContainer(tree, 
        {
            {50, 5},  {20, 2},  {80, 8},  {10, 1},   {30, 3},  {70, 7},  {90, 9},
            {55, 10}, {25, 12}, {85, 18}, {100, 14}, {35, 13}, {75, 17}, {95, 19},
            {43, 20}, {33, 22}, {73, 28}, {93, 24},  {83, 23}, {71, 27}, {63, 29},
            {96, 30}
        }, 
        filename);

    cout << styled(" ◉ Diagrama de árbol (Disposición Vertical con Roles Semánticos / CSS): ").pure_black().bg_bright_cyan() << "\n";
    std::cout << "(Altura: " << tree.height() << ")" << std::endl;
    tree.draw(
        VerticalTreeLayout{[](const auto& node, TreeRole role) {
            auto val = node.getValue();
            switch (role) {
                case TreeRole::Root:  return styled(val).bright_magenta().bold().underline().str();
                case TreeRole::Leaf:  return styled(val).bright_yellow().bold().str();
                case TreeRole::Left:  return styled(val).bright_cyan().str();
                case TreeRole::Right: return styled(val).bright_green().str();
            }
            return styled(val).str();
        }},
        ConsoleGraphRenderer(cout)
    );
    std::cout << std::endl;

    cout << styled(" ◉ Diagrama de árbol (Disposición Horizontal - Dirigida): ").pure_black().bg_bright_cyan() << "\n";
    tree.draw(HorizontalTreeLayout{true}, ConsoleGraphRenderer(cout));
    std::cout << std::endl;

    cout << styled(" ◉ Diagrama de árbol (Disposición Horizontal - No dirigida): ").pure_black().bg_bright_cyan() << "\n";
    tree.draw(HorizontalTreeLayout{false}, ConsoleGraphRenderer(cout));
    std::cout << std::endl;

    // in-order
    TestTraversal(tree, 50);

    // Pruebas de eliminacion (hoja, 1 hijo, 2 hijos / raiz)
    using Node = typename TreeContainer::Node;
    vector<ValueType> to_remove = {10, 55, 20, 80, 50};
    for (const auto &val : to_remove) {
        Node &target_node = tree.FirstThat(IsEqualTo<Node, ValueType>, val);
        tree.remove(&target_node);
        string s = "Arbol tras remove(" + std::to_string(val) + "): ";
        cout << styled(" ◉ " + s).pure_black().bg_bright_red() << "\n";
        std::cout << tree << endl;
        cout << styled(" ◉ Diagrama de árbol tras eliminaciones (Colores Modulares): ").pure_black().bg_bright_red() << "\n";
        std::cout << "(Altura: " << tree.height() << ")" << std::endl;
        tree.draw(
            VerticalTreeLayout{[](const auto& node) {
                return get_modular_node_color(node.getValue());
            }},
            ConsoleGraphRenderer(cout)
        );
        std::cout << std::endl;
    }


    tree.ApplyFunction(AddOne);
    cout << "Arbol tras usar AddOne: " << tree << endl;
    tree.ApplyFunction(AddX< ValueType >, ValueType(10));
    cout << "Arbol tras usar AddX(10): " << tree << endl;

    tree.clear();
    cout << "Arbol luego de usar clear: " << tree << endl;

    // lectura
    TreeContainer new_tree;
    ifstream in(file_path);
    in >> new_tree;
    in.close();
    cout << "Arbol leido desde archivo: " << new_tree << endl;

    tree = new_tree;
    cout << "Arbol tras operator=: " << tree << endl;
}

template < Order Order, typename Tree >
void TestOneOrderTour(const Tree &tree) {
    cout << "- Ascendente:  " << tree.template traverse<Order, Direction::Asc>()  << endl;
    cout << "- Descendente: " << tree.template traverse<Order, Direction::Desc>() << endl;
}

template < template < typename > class BinaryTree >
void TestAllTours() {
    PrintColored(cout, "Probar los 14 recorridos posibles:", Color::Green);
    
    // Instanciamos un unico arbol y consultamos sus 14 vistas en O(1)
    using DefaultTree = BinaryTree<BinaryTreeAscTraits<TX>>;
    using Node        = typename DefaultTree::Node;
    DefaultTree tree;

    vector< pair< typename DefaultTree::value_type, Ref > > values = {
        {50, 5}, {20, 2}, {80, 8}, {10, 1}, {30, 3}, {70, 7}, {90, 9}
    };

    InsertElements(tree, values);
    cout << "(Altura: " << tree.height() << ")" << std::endl;
    tree.draw(VerticalTreeLayout{}, ConsoleGraphRenderer(cout));
    cout << endl;

    cout << "Recorrido in-order:" << endl;
    TestOneOrderTour<Order::InOrder>(tree);
    
    cout << "Recorrido pre-order:" << endl;
    TestOneOrderTour< Order::PreOrder>(tree);

    cout << "Recorrido post-order:" << endl;
    TestOneOrderTour<Order::PostOrder>(tree);

    cout << "Recorrido pre-in-order:" << endl;
    TestOneOrderTour<Order::PreInOrder>(tree);
    
    cout << "Recorrido pre-post-order:" << endl;
    TestOneOrderTour<Order::PrePostOrder>(tree);

    cout << "Recorrido in-post-order:" << endl;
    TestOneOrderTour<Order::InPostOrder>(tree);

    cout << "Recorrido pre-in-post-order:" << endl;
    TestOneOrderTour<Order::PreInPostOrder>(tree);

    cout << "\nPruebas adicionales de Mixins (call y FirstThat) sobre vistas .traverse<>():" << endl;
    cout << "- PreOrder con .call(PrintNode): [";
    tree.template traverse< Order::PreOrder >().call(PrintNode< Node >, cout);
    cout << "]" << endl;

    Node &post_first = tree.template traverse< Order::PostOrder >().FirstThat(IsGreaterThan< Node, TX >, TX(25));
    cout << "- PostOrder .FirstThat(> 25): " << post_first << endl;

    Node &euler_desc_first = tree.template traverse< Order::PreInPostOrder, Direction::Desc >().FirstThat(IsEqualTo< Node, TX >, TX(70));
    cout << "- PreInPostOrder (Desc) .FirstThat(== 70): " << euler_desc_first << endl;
}

template < template < typename > class TreeContainer >
void TestBinaryTree(const string &filename = "tree_test.txt") {
    init_directories();
    std::filesystem::path file_path = OUTPUT_DIR_PATH / filename;
    // instanciación con traits por defecto
    TreeContainer< BinaryTreeAscTraits< TX > > tree;
    
    TestBinaryTreeGeneral(tree, filename);
    
    // prueba de recorridos parametrizando la plantilla
    TestAllTours< TreeContainer >();
}

void DemoBinaryTree() {
    cout << styled(" █ Pruebas para BinaryTree ").pure_black().bg_bright_yellow() << "\n\n";
    TestBinaryTree<BinaryTree>("binarytree_test.txt");
    cout << endl;
    
    cout << styled(" █ Pruebas para AVLTree ").pure_black().bg_bright_yellow() << "\n\n";
    TestBinaryTree<AVLTree>("avltree_test.txt");
}

void DemoHashTable() {
    cout << styled(" █ Pruebas para HashTable ").pure_black().bg_bright_yellow() << "\n\n";

    HashTable<HashTableTraits<std::string, TX>> htable;
    htable["a"] = 42;
    htable["b"] = 7;
    htable["c"] = 18;
    htable["la hermenéutica telúrica incáica"] = 9;

    cout << "HashTable usando operator<< (Printable):" << endl;
    cout << htable << endl << endl;

    cout << "Acceso con operator[]:" << endl;
    for (const auto& pair : htable) {
        auto key = pair.getValue().getKey();
        cout << "- Clave " << quoted(key) << ": " << htable[key] << endl;
    }
    cout << "Consultar si existe:" << endl;
    cout << "- contains('b'): " << (htable.contains("b") ? "true" : "false") << endl;
    cout << "- contains('z'): " << (htable.contains("z") ? "true" : "false") << endl << endl;

    // Prueba de persistencia (escritura en archivo y lectura con Readable)
    filesystem::path file_path = OUTPUT_DIR_PATH / "hashtable_test.txt";
    ofstream of(file_path , ios::trunc);
    of << htable << endl;
    of.close();

    HashTable<HashTableTraits<std::string, TX>> htable_restored;
    ifstream in(file_path );
    in >> htable_restored;
    in.close();

    PrintColored(cout, "HashTable leido desde archivo (Readable):", Color::Green);
    cout << htable_restored << endl;
    cout << "- Clave 'la hermenéutica telúrica incáica' restaurada: " 
         << htable_restored["la hermenéutica telúrica incáica"] << endl;
}

void DemoMerkleTree() {
    cout << "\n";
    cout << styled(" █ Pruebas para MerkleTree ").pure_black().bg_bright_yellow() << "\n\n";

    MerkleTree<> mtree;
    mtree.push_back("Tx0: Alice -> Bob 50 BTC", 0);
    mtree.push_back("Tx1: Bob -> Charlie 20 BTC", 1);
    mtree.push_back("Tx2: Charlie -> Dave 10 BTC", 2);
    mtree.push_back("Tx3: Dave -> Eve 5 BTC", 3);

    cout << "Cantidad de hojas: " << mtree.size() << endl;
    cout << "Altura del arbol:  " << mtree.height() << endl;
    cout << "Merkle Root Hash:  " << mtree.getRootHash() << endl << endl;

    cout << "Arbol Merkle usando operator<< (Printable - Recorrido In-Order):" << endl;
    cout << mtree << endl << endl;

    // Formateador inyectado por el cliente para pintar el árbol según sus roles semánticos
    auto merkle_painter = [](const std::string& text, MerkleRole role) {
        switch (role) {
            case MerkleRole::Root:      return styled(text.substr(0, 8)).bold().bright_green().str();
            case MerkleRole::Leaf:      return styled(text.substr(0, 8)).bold().bright_yellow().str();
            case MerkleRole::CloneLeaf: return styled(text.substr(0, 8)).dim().italic().str();
            case MerkleRole::Internal:  return styled(text.substr(0, 8)).dim().str();
            case MerkleRole::Data:      return styled("[" + text + "]").bright_cyan().str();
            case MerkleRole::CloneData: return styled("[" + text + " (copia)]").dim().italic().str();
        }
        return text;
    };

    cout << "Visualizacion del Merkle Tree (4 transacciones - Pintado por el Cliente):" << endl;
    mtree.draw(MerkleTreeLayout{merkle_painter}, ConsoleGraphRenderer(cout));
    cout << endl;

    // Recorrido Pre-Order mediante Euler Tour
    cout << "Recorrido Pre-Order sobre MerkleTree (.traverse<Order::PreOrder>()):" << endl;
    cout << "[";
    mtree.traverse<Order::PreOrder>().call([](const auto& node, ostream& os) {
        os << "(" << node.getValue() << ", ref=" << node.getRef() << ") ";
    }, cout);
    cout << "]" << endl << endl;

    // Generar y verificar Merkle Proof para la transacción 2
    size_t target_idx = 2;
    string target_tx = mtree.getData(target_idx);
    auto proof = mtree.getProof(target_idx);

    PrintColored(cout, "Generacion de Merkle Proof para hoja #" + to_string(target_idx) + ":", Color::Cyan);
    cout << "Dato original: " << quoted(target_tx) << endl;
    cout << "Hash de hoja:  " << mtree.getLeafHash(target_idx) << endl;
    cout << "Pasos en el camino de auditoria (audit path):" << endl;
    for (size_t i = 0; i < proof.size(); ++i) {
        cout << "  Nivel " << i + 1 << ": " << proof[i].getValue() << endl;
    }
    cout << endl;

    // Verificación con datos auténticos
    bool valid = MerkleTree<>::verify(target_tx, proof, mtree.getRootHash());
    cout << "Verificacion con dato autentico: ";
    if (valid) {
        PrintColored(cout, "VALIDA (Integridad confirmada)", Color::Green);
    } else {
        PrintColored(cout, "INVALIDA", Color::Red);
    }
    cout << endl;

    // Verificación con datos manipulados / alterados
    string forged_tx = "Tx2: Charlie -> Dave 9999 BTC";
    bool forged_valid = MerkleTree<>::verify(forged_tx, proof, mtree.getRootHash());
    cout << "Verificacion con dato falsificado (" << quoted(forged_tx) << "): ";
    if (!forged_valid) {
        PrintColored(cout, "RECHAZADA (Ataque detectado con exito)", Color::Green);
    } else {
        PrintColored(cout, "FALLO DE SEGURIDAD", Color::Red);
    }
    cout << endl;

    // Actualización de una hoja y verificación de cambio en la raíz
    string old_root = mtree.getRootHash();
    cout << "Actualizando hoja #" << target_idx << "..." << endl;
    mtree.update(target_idx, "Tx2: Charlie -> Dave 15 BTC");
    string new_root = mtree.getRootHash();
    cout << "Raiz anterior: " << old_root << endl;
    cout << "Nueva raiz:    " << new_root << endl;
    cout << "¿Raices distintas? " << (old_root != new_root ? "Si (Propagacion correcta)" : "No") << endl;

    cout << "\nVisualizacion tras actualizar hoja #2 (nueva raiz propagada - Pintado por el Cliente):" << endl;
    mtree.draw(MerkleTreeLayout{merkle_painter}, ConsoleGraphRenderer(cout));
    cout << endl;

    // La prueba anterior ya no debe ser válida para la nueva raíz
    bool old_proof_on_new_root = MerkleTree<>::verify(target_tx, proof, new_root);
    cout << "¿Prueba vieja valida en nueva raiz? " 
         << (old_proof_on_new_root ? "Si" : "No (Correcto, estado invalidado)") << endl << endl;

    // Prueba de número impar de transacciones (duplicación balanceada)
    PrintColored(cout, "Prueba con cantidad impar de transacciones (5 hojas):", Color::Cyan);
    mtree.push_back("Tx4: Eve -> Frank 1 BTC", 4);
    cout << "Cantidad de hojas: " << mtree.size() << endl;
    cout << "Altura del arbol:  " << mtree.height() << endl;
    cout << "Nueva Merkle Root: " << mtree.getRootHash() << endl;

    auto proof_odd = mtree.getProof(4);
    bool valid_odd = MerkleTree<>::verify(mtree.getData(4), proof_odd, mtree.getRootHash());
    cout << "Verificacion de hoja impar (#4): " 
         << (valid_odd ? "VALIDA (OK)" : "INVALIDA") << endl;

    cout << "\nVisualizacion con 5 transacciones (Layout Puro sin Pintar - Texto Plano):" << endl;
    mtree.draw(MerkleTreeLayout{}, ConsoleGraphRenderer(cout));
    cout << endl;

    cout << "Visualizacion con 5 transacciones (Pintado por el Cliente con Roles Semanticos):" << endl;
    mtree.draw(MerkleTreeLayout{merkle_painter}, ConsoleGraphRenderer(cout));
    cout << endl;

    cout << "Visualizacion con Paleta Alternativa inyectada por el Cliente:" << endl;
    mtree.draw(
        MerkleTreeLayout{[](const std::string& text, MerkleRole role) {
            switch (role) {
                case MerkleRole::Root:      return styled(text.substr(0, 8)).bold().bright_magenta().str();
                case MerkleRole::Leaf:      return styled(text.substr(0, 8)).bold().bright_cyan().str();
                case MerkleRole::CloneLeaf: return styled(text.substr(0, 8)).dim().italic().str();
                case MerkleRole::Internal:  return styled(text.substr(0, 8)).dim().str();
                case MerkleRole::Data:      return styled("<" + text + ">").bright_yellow().bold().str();
                case MerkleRole::CloneData: return styled("<" + text + " [DUP]>").dim().italic().str();
            }
            return text;
        }},
        ConsoleGraphRenderer(cout)
    );
    cout << endl;

    // Prueba de persistencia (escritura en archivo y lectura con reconstrucción exacta)
    filesystem::path merkle_path = OUTPUT_DIR_PATH / "merkle_test.txt";
    ofstream mof(merkle_path, ios::trunc);
    mof << mtree << endl;
    mof.close();

    MerkleTree<> mtree_restored;
    ifstream min(merkle_path);
    min >> mtree_restored;
    min.close();

    PrintColored(cout, "MerkleTree leido desde archivo (Persistencia):", Color::Green);
    cout << mtree_restored << endl;
    cout << "- Merkle Root original:   " << mtree.getRootHash() << endl;
    cout << "- Merkle Root restaurada: " << mtree_restored.getRootHash()
         << (mtree.getRootHash() == mtree_restored.getRootHash() ? " (IDENTICAS)" : " (DIFERENTES)")
         << endl;
}

void DemoGotoxy() {
    cout << "========================================\n";
    PrintColored(cout, "Demo Gotoxy (Coordenadas directas sin Canvas2D)", Color::Yellow);
    cout << "========================================\n\n";

    const TX box_x = 3;
    const TX box_y = 1;
    const TX box_w = 22;
    const TX box_h = 7;
    const TX word_x = 6;
    const TX word_y = 3;
    const std::string word = "hola";

    const TX total_h = box_y + box_h + 1;
    gotoxy_origin(cout, total_h);

    // Regla de coordenadas X (arriba) e Y (izquierda) para verificar visualmente
    for (TX x = box_x; x < box_x + box_w; ++x) {
        gotoxy(x, 0);
        cout << styled(x % 10).dim();
    }
    for (TX y = box_y; y < box_y + box_h; ++y) {
        gotoxy(0, y);
        cout << styled(y).dim();
    }

    // Dibujar bordes de la caja directamente con gotoxy
    gotoxy(box_x, box_y);
    cout << "┌";
    for (TX x = box_x + 1; x < box_x + box_w - 1; ++x) cout << "─";
    cout << "┐";

    for (TX y = box_y + 1; y < box_y + box_h - 1; ++y) {
        gotoxy(box_x, y);
        cout << "│";
        gotoxy(box_x + box_w - 1, y);
        cout << "│";
    }

    gotoxy(box_x, box_y + box_h - 1);
    cout << "└";
    for (TX x = box_x + 1; x < box_x + box_w - 1; ++x) cout << "─";
    cout << "┘";

    // Imprimir "hola" en una coordenada explícita (no centrada) dentro de la caja
    gotoxy(word_x, word_y);
    cout << styled(word).bright_green().bold();

    // Posicionar cursor debajo de la caja e informar la coordenada exacta
    gotoxy(0, total_h);
    cout << "Palabra '" << word << "' impresa con gotoxy(" << word_x << ", " << word_y << ")"
         << " dentro de la caja [" << box_x << ".." << (box_x + box_w - 1)
         << ", " << box_y << ".." << (box_y + box_h - 1) << "].\n\n";
}

int suma(int a, int b)           {    return a+b;    }
int resta(int a, int b)          {    return a-b;    }
int multiplicacion(int a, int b) {    return a*b;    }
int division(int a, int b)       {    return a/b;    }

void DemoPointersToFunctions(){
    cout << "\n";
    PrintColored(cout, "Pruebas para Punteros a Funciones", Color::Yellow);
    int (*pFunc1)(int,int) = &suma;
    int x = 5, y = 10;
    cout << "Suma(1) de " << x << " y " << y << " es: " << pFunc1(x,y) << endl;

    auto pFunc2 = &suma;
    cout << "Suma de " << x << " y " << y << " es: " << pFunc2(x,y) << endl;

    int ope;
    cout << "Ingrese operacion a realizar (0: suma, 1: resta, 2: multiplicacion, 3: division): ";
    cin >> ope;
    switch(ope){
        case 0: pFunc1 = &suma;           break;
        case 1: pFunc1 = &resta;          break;
        case 2: pFunc1 = &multiplicacion; break;
        case 3: pFunc1 = &division;       break;
        default: cout << "Operacion invalida" << endl; return;
    }
    cout << "Suma (switch) de " << x << " y " << y << " es: " << pFunc1(x,y) << endl;

    int (*vpf[4])(int,int) = {&suma, &resta, &multiplicacion, &division};
    cout << "Ingrese operacion a realizar (0: suma, 1: resta, 2: multiplicacion, 3: division): ";
    cin >> ope;
    int rpta = (*vpf[ope])(x,y);
    cout << "Suma (vpf): " << rpta << endl;

    using FuncPtr = int(*)(int,int);
    map<int, FuncPtr> m1 = {
        {0, &suma},
        {5, &resta},
        {8, &multiplicacion},
        {9, &division}
    };
    cout << "Ingrese operacion a realizar (0: suma, 5: resta, 8: multiplicacion, 9: division): ";
    cin >> ope;
    rpta = m1[ope](x,y);
    cout << "Suma (map): " << rpta << endl;

    enum OPE_TYPE {
        SUMA = 0,
        RESTA = 1,
        MULTIPLICACION = 2,
        DIVISION = 3
    };
    map<OPE_TYPE, FuncPtr> m2 = {
        {OPE_TYPE::SUMA, &suma},
        {OPE_TYPE::RESTA, &resta},
        {OPE_TYPE::MULTIPLICACION, &multiplicacion},
        {OPE_TYPE::DIVISION, &division}
    };
    cout << "Ingrese operacion a realizar (" << OPE_TYPE::SUMA << ": suma, " << OPE_TYPE::RESTA << ": resta, " << OPE_TYPE::MULTIPLICACION << ": multiplicacion, " << OPE_TYPE::DIVISION << ": division): ";
    cin >> ope;
    rpta = m2[static_cast<OPE_TYPE>(ope)](x,y);
    cout << "Suma (map con enum): " << rpta << endl;
}

// Pruebas comunes para árboles

// Copia, movimiento, clear y reinserción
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

template <typename Tree>
void TestEmptyTree() {
    cout << "-- PRUEBAS DE ARBOL VACIO --\n";

    Tree emptyTree;

    cout << "Arbol vacio: " << emptyTree << endl;
    cout << "begin() == end(): " << (emptyTree.begin() == emptyTree.end()) << endl;
}

// Escribe el contenedor en un archivo y lo vuelve a leer en uno nuevo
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

// Lectura desde archivo, copia/movimiento, clear y árbol vacío
template <typename Tree>
void TestTreeLifeCycle(Tree& tree, const string& treeName, const string& filename) {
    TestReadFile(tree, treeName, filename);
    TestTreeCopyAndClear(tree, treeName);
    TestEmptyTree<Tree>();
}

void DemoDeque() {
    cout << styled(" █ Pruebas para Deque, Queue y Stack ").pure_black().bg_bright_yellow() << "\n\n";
    Deque<DequeTraits<TX>> deque;
    InsertElements(deque, {{3, 3}, {4, 4}});
    deque.push_front(2, 2);
    deque.push_front(1, 1);
    cout << "Deque:          " << deque << endl;
    cout << "pop_front():    " << deque.pop_front() << endl;
    cout << "pop_back():     " << deque.pop_back() << endl;
    cout << "Deque:          " << deque << endl;
    TestReadFile(deque, "Deque", "deque.txt");

    Queue<DequeTraits<string>> queue;
    InsertElements(queue, {{"Lima", 1}, {"Ica", 2}, {"San Juan", 3}});
    cout << "\nQueue:          " << queue << endl;
    cout << "pop() (FIFO):   " << queue.pop() << endl;
    cout << "front():        " << queue.front() << endl;
    TestReadFile(queue, "Queue", "queue.txt");

    Stack<DequeTraits<string>> stack;
    InsertElements(stack, {{"Lima", 1}, {"Ica", 2}, {"San Juan", 3}});
    cout << "\nStack:          " << stack << endl;
    cout << "pop() (LIFO):   " << stack.pop() << endl;
    cout << "top():          " << stack.top() << endl;
    TestReadFile(stack, "Stack", "stack.txt");
}

// Imprime un valor seguido de un espacio (para bfs/dfs)
template <typename T>
void PrintValue(const T& value, ostream& os) {
    os << value << " ";
}

// Recorridos BFS y DFS desde `start`
template <typename Graph>
void TestGraphTraversal(const Graph& graph, const typename Graph::Vertex& start) {
    cout << "BFS desde " << start << ": ";
    graph.bfs(start, PrintValue<typename Graph::Vertex>, cout);
    cout << "\nDFS desde " << start << ": ";
    graph.dfs(start, PrintValue<typename Graph::Vertex>, cout);
    cout << endl;
}

// Funciones para A*: costo de una arista y heurísticas
template <typename T>
T Identidad(const T& edge) { return edge; }

template <typename V>
TX SinHeuristica(const V&, const V&) { return 0; }  // con h = 0, A* es Dijkstra

struct Punto { double x, y; };  // posición en km

TX DistanciaKm(const Punto& a, const Punto& b) {
    double dx = a.x - b.x, dy = a.y - b.y;
    return (TX)sqrt(dx * dx + dy * dy);  // se trunca: nunca sobreestima
}

// Arista con dos datos: la prioridad la decide la función de costo
struct Tramo { TX km, minutos; };
ostream& operator<<(ostream& os, const Tramo& t) { return os << t.km << "km/" << t.minutos << "min"; }
TX PorKm(const Tramo& t)      { return t.km; }
TX PorMinutos(const Tramo& t) { return t.minutos; }

// Ejecuta A* e imprime el camino, el costo y cuántos vértices expandió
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

// Información básica de un grafo: aristas, vértices, copia y lectura desde archivo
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
    Graph<GraphTraits<string, TX>> peru;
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

    Graph<GraphTraits<TX, TX>> numbers(true);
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
    Graph<GraphTraits<string, Tramo>> rutas;
    rutas.addEdge("A", "B", Tramo{100, 120});
    rutas.addEdge("B", "D", Tramo{100, 120});
    rutas.addEdge("A", "C", Tramo{150, 60});
    rutas.addEdge("C", "D", Tramo{150, 60});
    cout << "Graph<string, Tramo>:\n";
    rutas.print_graph(cout);
    TestAStar(rutas, string("A"), string("D"), PorKm, SinHeuristica<string>, "Por km     ");
    TestAStar(rutas, string("A"), string("D"), PorMinutos, SinHeuristica<string>, "Por minutos");
}

// R-Tree: lugares de un mapa de 100 x 100 (puntos y rectángulos)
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

template <typename Entry>
void PrintEntry(const Entry& entry, ostream& os) {
    os << entry.value << " ";
}

template <typename Node>
bool IsArea(Node& node) {
    return node.getValue().box.area() > 0;
}

template <typename Node, typename T>
void ShiftBox(Node& node, T dx, T dy) {
    auto& b = node.value().box;
    b.minX += dx; b.maxX += dx;
    b.minY += dy; b.maxY += dy;
}

void DemoRTree() {
    cout << styled(" █ Pruebas para RTree (M = 4) ").pure_black().bg_bright_yellow() << "\n\n";
    using Tree = RTree<RTreeTraits<string, double>>;
    using Box  = Tree::Box;
    Tree tree(4);
    InsertMapPlaces(tree);
    cout << tree.size() << " lugares, altura " << tree.height() << "\n";
    tree.print_tree(cout);

    Box zona(0, 50, 50, 100);
    cout << "\nBusqueda en " << zona << ": ";
    tree.search(zona, PrintEntry<Tree::value_type>, cout);
    cout << "\nBusqueda en un punto (52, 40): ";
    tree.search(Box(52, 40), PrintEntry<Tree::value_type>, cout);
    cout << "\nPrimer lugar con area (FirstThat): " << tree.FirstThat(IsArea<Tree::Node>).getValue() << endl;

    tree.ApplyFunction(ShiftBox<Tree::Node, double>, 100.0, 0.0);
    cout << "Tras mover todo +100 en x (ApplyFunction + rebuild), busqueda en " << Box(100, 50, 150, 100) << ": ";
    tree.search(Box(100, 50, 150, 100), PrintEntry<Tree::value_type>, cout);
    tree.ApplyFunction(ShiftBox<Tree::Node, double>, -100.0, 0.0);
    cout << "\n\n";

    TestTreeLifeCycle(tree, "RTree", "rtree.txt");
}

// Árboles B y B+: datos del MainArbolB.cpp original
static const string BT_KEYS_INSERT = "D1XJ2xTg8zKL9AhijOPQcEowRSp0NbW567BUfCqrs4FdtYZakHIuvGV3eMylmn";
static const string BT_KEYS_REMOVE = "DYZakHIUwxVJ203ejOP9Qc8AdtuEop1XvTRghSNbW567BfiCqrs4FGMyzKLlmn";

template <typename Tree>
void DemoSearchTree(size_t order, const string& treeName, const string& filename) {
    cout << "\n";
    cout << styled(" █ Pruebas para " + treeName + " (orden " + to_string(order) + ") ").pure_black().bg_bright_yellow() << "\n\n";

    Tree tree(order);
    for (size_t i = 0; i < BT_KEYS_INSERT.size(); ++i)
        tree.push_back(BT_KEYS_INSERT[i], Ref(i * i));

    cout << treeName << ": " << tree.size() << " claves, altura " << tree.height() << "\n";
    tree.print_tree(cout);
    cout << "En orden: " << tree << endl;

    cout << "-- PRUEBAS DE RECORRIDO --\n";
    TestForwardTraversal(tree, 'm');

    cout << "-- PRUEBAS DE APPLY FUNCTION --\n";
    tree.ApplyFunction(AddX<char>, char(1));
    cout << "Tras ApplyFunction(AddX, 1):  " << tree << endl;
    tree.ApplyFunction(AddX<char>, char(-1));
    cout << "Tras ApplyFunction(AddX, -1): " << tree << endl;

    cout << "-- PRUEBAS DE BUSQUEDA --\n";
    string keysToFind = "Aa0!";
    for (size_t i = 0; i < keysToFind.size(); ++i) {
        Ref ref;
        cout << "find('" << keysToFind[i] << "'): ";
        if (tree.find(keysToFind[i], ref)) cout << "encontrado, ref = " << ref << "\n";
        else      cout << "no existe\n";
    }

    cout << "-- PRUEBAS DE ELIMINACION --\n";
    for (size_t i = 0; i < 3; ++i) {
        tree.remove(BT_KEYS_REMOVE[i]);
        cout << treeName << " luego de eliminar '" << BT_KEYS_REMOVE[i] << "':\n";
        tree.print_tree(cout);
    }

    TestTreeLifeCycle(tree, treeName, filename);
}

// NThreads hilos insertan, buscan y eliminan sobre el mismo árbol
template <typename Tree>
void TestTreeConcurrency(const string& treeName) {
    cout << "\n";
    cout << styled(" █ Pruebas de concurrencia para " + treeName + " ").pure_black().bg_bright_yellow() << "\n\n";

    const size_t N = 20000;
    Tree tree(5);

    vector<thread> workers;
    for (size_t t = 0; t < NThreads; ++t)
        workers.emplace_back([&tree, t, N]() {
            for (size_t i = t; i < N; i += NThreads)
                tree.push_back(TX(i), Ref(i));
        });
    for (auto& worker : workers)
        worker.join();

    TXX expectedSum = TXX(N) * (N - 1) / 2;
    TXX actualSum = 0;
    tree.call([](auto& node, TXX& sum) { sum += node.getValue(); }, actualSum);

    cout << "Insercion concurrente: se esperaban " << N << " elementos, el " << treeName << " quedo con "
         << tree.size() << " (altura " << tree.height() << ")" << endl;
    cout << "  suma esperada = " << expectedSum << ", suma obtenida = " << actualSum << endl;

    // Unos hilos borran los pares mientras otros buscan los impares
    workers.clear();
    size_t found[NThreads] = {};
    for (size_t t = 0; t < NThreads; ++t) {
        workers.emplace_back([&tree, t, N]() {
            for (size_t i = 2 * t; i < N; i += 2 * NThreads)
                tree.remove(TX(i));
        });
        workers.emplace_back([&tree, &found, t, N]() {
            Ref ref;
            for (size_t i = 2 * t + 1; i < N; i += 2 * NThreads)
                if (tree.find(TX(i), ref) && ref == Ref(i)) ++found[t];
        });
    }
    for (auto& worker : workers)
        worker.join();

    size_t totalFound = 0;
    for (size_t t = 0; t < NThreads; ++t) totalFound += found[t];

    cout << "Eliminacion + busqueda concurrente: quedan " << tree.size() << " de " << N / 2
         << " esperados; impares encontrados " << totalFound << " de " << N / 2 << endl;

    if (tree.size() == N / 2 && totalFound == N / 2 && actualSum == expectedSum)
        cout << "  No se perdio ningun elemento: el mutex sincroniza correctamente el " << treeName << endl;
    else
        cout << "  *** Race condition detectada en el " << treeName << " ***" << endl;
}

void DemoBTree() {
    DemoSearchTree<BTree<BTreeAscTraits<char>>>(3, "BTree ascendente", "btree_asc.txt");
    DemoSearchTree<BTree<BTreeDescTraits<char>>>(5, "BTree descendente", "btree_desc.txt");
    TestTreeConcurrency<BTree<BTreeAscTraits<TX>>>("BTree");
}

// Búsqueda por rango del B+: baja una vez y sigue las hojas con next()
template <typename Tree>
void TestRange(const Tree& tree, const typename Tree::value_type& from, const typename Tree::value_type& to) {
    cout << "range(" << from << ", " << to << "): ";
    size_t n = tree.range(from, to, PrintNode<typename Tree::Node>, cout);
    cout << " -> " << n << " claves\n";
}

void DemoBPlusTree() {
    DemoSearchTree<BPlusTree<BPlusTreeAscTraits<char>>>(3, "BPlusTree ascendente", "bplustree_asc.txt");
    DemoSearchTree<BPlusTree<BPlusTreeDescTraits<char>>>(5, "BPlusTree descendente", "bplustree_desc.txt");

    cout << "\n-- PRUEBAS DE RANGO (orden 4) --\n";
    BPlusTree<BPlusTreeAscTraits<TX>> asc(4);
    BPlusTree<BPlusTreeDescTraits<TX>> desc(4);
    TX keys[] = {10, 20, 30, 40, 50, 60, 70, 80, 25, 35};
    for (TX k : keys) {
        asc.push_back(k, k * 10);
        desc.push_back(k, k * 10);
    }
    asc.print_tree(cout);
    TestRange(asc, 25, 60);    // cruza 3 hojas
    TestRange(asc, 36, 49);    // dentro de una hoja
    TestRange(asc, 90, 100);   // fuera del árbol
    asc.remove(50);            // el 50 sigue como separador en la raíz
    TestRange(asc, 50, 70);
    desc.print_tree(cout);
    TestRange(desc, 60, 25);   // descendente: de mayor a menor
    TestTreeConcurrency<BPlusTree<BPlusTreeAscTraits<TX>>>("BPlusTree");
}

// Etiqueta verde OK o roja FALLA
static string Verdict(bool ok) {
    return ok ? styled(" OK    ").pure_black().bg_bright_green().str() : styled(" FALLA ").pure_black().bg_bright_red().str();
}

// Elementos como texto en una lista ordenada: compara sin importar el orden
template <typename Container>
string SortedText(const Container& container) {
    LinkedList<LinkedListAscTraits<string>> sorted;
    for (const auto& node : container) {
        ostringstream os;
        os << node;
        sorted.insert(os.str(), 0);
    }
    ostringstream out;
    out << sorted;
    return out.str();
}

// Guarda el contenedor, lo lee en uno nuevo y compara los dos
template <typename Container>
bool TestFile(const Container& container, const string& name, const string& filename) {
    init_directories();
    filesystem::path file_path = OUTPUT_DIR_PATH / filename;
    ofstream of(file_path);
    of << container;
    of.close();

    Container loaded;
    ifstream in(file_path);
    in >> loaded;
    in.close();

    ostringstream written, read;
    written << container;
    read << loaded;
    bool same  = written.str() == read.str();
    bool ok    = same || SortedText(container) == SortedText(loaded);   // R-Tree: sin orden total
    cout << Verdict(ok) << " " << name << "  ->  " << file_path.string()
         << (ok && !same ? "  (mismo contenido, otro orden)" : "") << "\n"
         << "        escrito: " << written.str() << "\n"
         << "        leido:   " << read.str() << "\n";
    return ok;
}

// Lee un texto inválido: el contenedor debe quedar igual y el stream en fallo
template <typename Container>
bool TestCorruptFile(Container& container, const string& name, const string& text) {
    ostringstream before, after;
    before << container;
    istringstream bad(text);
    bad >> container;
    after << container;
    bool ok = bad.fail() && before.str() == after.str();
    cout << Verdict(ok) << " " << name << " con " << quoted(text) << "\n"
         << "        queda: " << after.str() << "\n";
    return ok;
}

// Escribe `text` en `path`
static void WriteText(const filesystem::path& path, const string& text) {
    ofstream(path, ios::trunc) << text;
}

// Carga un archivo de registros escrito a mano y lo compara con `reference`
template <typename Container, typename Reference>
bool TestRecords(const string& name, const filesystem::path& path, const Reference& reference) {
    Container container;
    size_t count = container.loadRecords(path.string());
    ostringstream got, want;
    got << container;
    want << reference;
    bool ok = got.str() == want.str() || SortedText(container) == SortedText(reference);
    cout << Verdict(ok) << " " << name << ": " << count << " registros -> " << container << "\n";
    return ok;
}

// Un archivo de registros inválido debe lanzar un error sin tocar el contenedor
template <typename Container>
bool TestBadRecords(Container& container, const string& name, const filesystem::path& path, const string& text) {
    WriteText(path, text);
    string before = SortedText(container), error;
    try {
        container.loadRecords(path.string());
    } catch (const runtime_error& e) {
        error = e.what();
    }
    bool ok = !error.empty() && SortedText(container) == before;
    cout << Verdict(ok) << " " << name << " con " << quoted(text) << "\n"
         << "        error: " << (error.empty() ? "(ninguno)" : error) << "\n";
    return ok;
}

// `load` de un archivo que no existe debe lanzar un error
template <typename Container>
bool TestMissingFile(Container& container, const string& name) {
    string error;
    try {
        container.load("no_existe.txt");
    } catch (const runtime_error& e) {
        error = e.what();
    }
    cout << Verdict(!error.empty()) << " " << name << ".load(\"no_existe.txt\"): " << error << "\n";
    return !error.empty();
}

void DemoFile() {
    cout << styled(" █ Leer y guardar archivos en todos los contenedores ").pure_black().bg_bright_yellow() << "\n\n";
    size_t total = 0, ok = 0;

    Vector<VectorAscTraits<TX>> vec;
    InsertElements(vec, {{5, 15}, {1, 11}, {3, 13}});
    ok += TestFile(vec, "Vector<int>", "file_vector.txt"); ++total;

    Vector<VectorAscTraits<string>> strVec;
    InsertElements(strVec, {{"San Juan", 1}, {"Lima", 2}});
    ok += TestFile(strVec, "Vector<string>", "file_vector_str.txt"); ++total;

    LinkedList<LinkedListAscTraits<TX>> list;
    InsertElements(list, {{5, 15}, {1, 11}, {3, 13}});
    ok += TestFile(list, "LinkedList", "file_linked_list.txt"); ++total;

    DoubleLinkedList<DoubleLinkedListAscTraits<TX>> dlist;
    InsertElements(dlist, {{5, 15}, {1, 11}, {3, 13}});
    ok += TestFile(dlist, "DoubleLinkedList", "file_double_linked_list.txt"); ++total;

    CircularLinkedList<LinkedListAscTraits<TX>> clist;
    InsertElements(clist, {{5, 15}, {1, 11}, {3, 13}});
    ok += TestFile(clist, "CircularLinkedList", "file_circular_linked_list.txt"); ++total;

    CircularDoubleLinkedList<DoubleLinkedListAscTraits<TX>> cdlist;
    InsertElements(cdlist, {{5, 15}, {1, 11}, {3, 13}});
    ok += TestFile(cdlist, "CircularDoubleLinkedList", "file_circular_double_linked_list.txt"); ++total;

    Deque<DequeTraits<TX>> deque;
    InsertElements(deque, {{3, 3}, {4, 4}});
    deque.push_front(2, 2);
    ok += TestFile(deque, "Deque", "file_deque.txt"); ++total;

    Queue<DequeTraits<string>> queue;
    InsertElements(queue, {{"Lima", 1}, {"Ica", 2}, {"San Juan", 3}});
    ok += TestFile(queue, "Queue", "file_queue.txt"); ++total;

    Stack<DequeTraits<string>> stack;
    InsertElements(stack, {{"Lima", 1}, {"Ica", 2}, {"San Juan", 3}});
    ok += TestFile(stack, "Stack", "file_stack.txt"); ++total;

    MinHeap minHeap;
    InsertElements(minHeap, {{50, 1}, {10, 2}, {30, 3}, {20, 4}});
    ok += TestFile(minHeap, "MinHeap", "file_min_heap.txt"); ++total;

    MaxHeap maxHeap;
    InsertElements(maxHeap, {{50, 1}, {10, 2}, {30, 3}, {20, 4}});
    ok += TestFile(maxHeap, "MaxHeap", "file_max_heap.txt"); ++total;

    BinaryTree<BinaryTreeAscTraits<TX>> btree;
    InsertElements(btree, {{50, 1}, {30, 2}, {70, 3}, {20, 4}});
    ok += TestFile(btree, "BinaryTree", "file_binary_tree.txt"); ++total;

    AVLTree<BinaryTreeAscTraits<TX>> avl;
    InsertElements(avl, {{10, 1}, {20, 2}, {30, 3}, {40, 4}});
    ok += TestFile(avl, "AVLTree", "file_avl_tree.txt"); ++total;

    HashTable<HashTableTraits<string, TX>> htable;
    htable["a"] = 42;
    htable["San Juan"] = 7;
    ok += TestFile(htable, "HashTable", "file_hash_table.txt"); ++total;

    MerkleTree<> merkle;
    merkle.push_back("Tx0: Alice -> Bob", 0);
    merkle.push_back("Tx1: Bob -> Eve", 1);
    merkle.push_back("Tx2: Eve -> Dan", 2);
    ok += TestFile(merkle, "MerkleTree", "file_merkle_tree.txt"); ++total;

    BTree<BTreeAscTraits<TX>> bt(3);
    BPlusTree<BPlusTreeAscTraits<TX>> bp(3);
    TX keys[] = {10, 20, 30, 40, 50, 60, 25};
    for (TX k : keys) {
        bt.push_back(k, k * 10);
        bp.push_back(k, k * 10);
    }
    ok += TestFile(bt, "BTree", "file_btree.txt"); ++total;
    ok += TestFile(bp, "BPlusTree", "file_bplus_tree.txt"); ++total;

    Graph<GraphTraits<string, TX>> peru;
    peru.addEdge("Lima", "Ica", 300);
    peru.addEdge("Ica", "Arequipa", 700);
    peru.addVertex("San Martin");
    ok += TestFile(peru, "Graph<string, int>", "file_graph_string.txt"); ++total;

    Graph<GraphTraits<TX, TX>> numbers(true);
    numbers.addEdge(1, 2, 7);
    numbers.addEdge(2, 1, 5);
    ok += TestFile(numbers, "Graph<int, int> dirigido", "file_graph_int.txt"); ++total;

    RTree<RTreeTraits<string, double>> rtree(4);
    InsertMapPlaces(rtree);
    ok += TestFile(rtree, "RTree", "file_rtree.txt"); ++total;

    cout << "\n" << ok << " de " << total << " contenedores se leyeron igual a como se guardaron\n";

    cout << "\n-- ARCHIVO CORRUPTO: el contenedor no debe cambiar --\n";
    size_t bad = 0, badOk = 0;
    badOk += TestCorruptFile(vec, "Vector", "[(1,1),(2,2),(xx"); ++bad;
    badOk += TestCorruptFile(list, "LinkedList", "(1,1),(2,2)]"); ++bad;
    badOk += TestCorruptFile(bp, "BPlusTree", "[(1,1),(2,2),(3"); ++bad;
    badOk += TestCorruptFile(bp, "BPlusTree", "[(1,1);(2,2)]"); ++bad;
    badOk += TestCorruptFile(rtree, "RTree", "[({1,1,1,1} \"Casa\",0),({2,2"); ++bad;
    badOk += TestCorruptFile(htable, "HashTable", "[((\"x\":1),0),"); ++bad;
    badOk += TestCorruptFile(merkle, "MerkleTree", "[(\"Tx9\",9)"); ++bad;
    badOk += TestCorruptFile(peru, "Graph (arista a un vertice que no existe)", "0 [(\"Lima\" [(300,7)],0)]"); ++bad;
    badOk += TestCorruptFile(peru, "Graph (vertice repetido)", "0 [(\"Lima\" [],0),(\"Lima\" [],1)]"); ++bad;
    badOk += TestCorruptFile(numbers, "Graph (cortado)", "1 [(1 [(7,1)],0),(2 [(5"); ++bad;
    badOk += TestCorruptFile(vec, "Vector (delimitadores { ; })", "[{1;11}]"); ++bad;
    badOk += TestCorruptFile(vec, "Vector (delimitador |)", "[(1,11),(2|22)]"); ++bad;
    badOk += TestCorruptFile(vec, "Vector (letras como delimitadores)", "[x1y11z]"); ++bad;
    badOk += TestCorruptFile(htable, "HashTable (';' en vez de ':')", "[((\"x\";1),0)]"); ++bad;
    badOk += TestCorruptFile(rtree, "RTree (caja con min > max)", "[({9,9,1,1} \"Mal\",0)]"); ++bad;
    cout << "\n" << badOk << " de " << bad << " archivos corruptos se rechazaron sin tocar el contenedor\n";

    cout << "\n-- save / load con ruta --\n";
    size_t io = 0, ioOk = 0;
    BPlusTree<BPlusTreeAscTraits<TX>> bpCopy;
    bp.save((OUTPUT_DIR_PATH / "save_bplus.txt").string());
    bpCopy.load((OUTPUT_DIR_PATH / "save_bplus.txt").string());
    bool sameBp = SortedText(bp) == SortedText(bpCopy);
    ioOk += sameBp; ++io;
    cout << Verdict(sameBp) << " BPlusTree.save / load: " << bpCopy << "\n";
    Graph<GraphTraits<string, TX>> peruCopy;
    peru.save((OUTPUT_DIR_PATH / "save_graph.txt").string());
    peruCopy.load((OUTPUT_DIR_PATH / "save_graph.txt").string());
    ostringstream g1, g2;
    g1 << peru;
    g2 << peruCopy;
    ioOk += g1.str() == g2.str(); ++io;
    cout << Verdict(g1.str() == g2.str()) << " Graph.save / load: " << g2.str() << "\n";
    bool noTmp = !filesystem::exists(OUTPUT_DIR_PATH / "save_bplus.txt.tmp");
    ioOk += noTmp; ++io;
    cout << Verdict(noTmp) << " save atomico: no queda save_bplus.txt.tmp despues de guardar\n";
    string before = SortedText(bpCopy), saveError;
    filesystem::create_directories(OUTPUT_DIR_PATH / "es_carpeta");
    try {
        bp.save((OUTPUT_DIR_PATH / "es_carpeta").string());   // el destino es una carpeta: no se puede reemplazar
    } catch (const runtime_error& e) {
        saveError = e.what();
    }
    bool atomicOk = !saveError.empty() && filesystem::is_directory(OUTPUT_DIR_PATH / "es_carpeta") &&
                    !filesystem::exists(OUTPUT_DIR_PATH / "es_carpeta.tmp");
    ioOk += atomicOk; ++io;
    cout << Verdict(atomicOk) << " save sobre un destino invalido: error y sin temporal -> " << saveError << "\n";
    ioOk += TestMissingFile(bpCopy, "BPlusTree"); ++io;
    ioOk += TestMissingFile(peruCopy, "Graph"); ++io;
    ioOk += TestMissingFile(rtree, "RTree"); ++io;

    cout << "\n-- Archivo escrito a mano (una linea 'valor,ref' por elemento) en todos los contenedores --\n";
    filesystem::path datos = OUTPUT_DIR_PATH / "datos.txt";
    WriteText(datos, "# valor,ref  (la ref es opcional)\n30,3\n10,1\n\n   20 , 2   \r\n");
    cout << "datos.txt:  # comentario | 30,3 | 10,1 | (linea vacia) | '   20 , 2   \\r'\n";
    Vector<VectorAscTraits<TX>> esperado;
    InsertElements(esperado, {{10, 1}, {20, 2}, {30, 3}});
    size_t rec = 0, recOk = 0;
    recOk += TestRecords<Vector<VectorAscTraits<TX>>>("Vector", datos, esperado); ++rec;
    recOk += TestRecords<LinkedList<LinkedListAscTraits<TX>>>("LinkedList", datos, esperado); ++rec;
    recOk += TestRecords<DoubleLinkedList<DoubleLinkedListAscTraits<TX>>>("DoubleLinkedList", datos, esperado); ++rec;
    recOk += TestRecords<CircularLinkedList<LinkedListAscTraits<TX>>>("CircularLinkedList", datos, esperado); ++rec;
    recOk += TestRecords<CircularDoubleLinkedList<DoubleLinkedListAscTraits<TX>>>("CircularDoubleLinkedList", datos, esperado); ++rec;
    recOk += TestRecords<Deque<DequeTraits<TX>>>("Deque", datos, esperado); ++rec;
    recOk += TestRecords<Queue<DequeTraits<TX>>>("Queue", datos, esperado); ++rec;
    recOk += TestRecords<Stack<DequeTraits<TX>>>("Stack", datos, esperado); ++rec;
    recOk += TestRecords<MinHeap>("MinHeap", datos, esperado); ++rec;
    recOk += TestRecords<MaxHeap>("MaxHeap", datos, esperado); ++rec;
    recOk += TestRecords<BinaryTree<BinaryTreeAscTraits<TX>>>("BinaryTree", datos, esperado); ++rec;
    recOk += TestRecords<AVLTree<BinaryTreeAscTraits<TX>>>("AVLTree", datos, esperado); ++rec;
    recOk += TestRecords<BTree<BTreeAscTraits<TX>>>("BTree", datos, esperado); ++rec;
    recOk += TestRecords<BPlusTree<BPlusTreeAscTraits<TX>>>("BPlusTree", datos, esperado); ++rec;

    filesystem::path textos = OUTPUT_DIR_PATH / "datos_texto.txt";
    WriteText(textos, "\"hola, mundo\",101\nsegunda linea,102\n  con espacios  \n");
    Vector<VectorAscTraits<string>> textosEsperados;
    InsertElements(textosEsperados, {{"hola, mundo", 101}, {"segunda linea", 102}, {"con espacios", 2}});
    recOk += TestRecords<Vector<VectorAscTraits<string>>>("Vector<string>", textos, textosEsperados); ++rec;
    recOk += TestRecords<MerkleTree<>>("MerkleTree", textos, textosEsperados); ++rec;

    filesystem::path claves = OUTPUT_DIR_PATH / "datos_hash.txt";
    WriteText(claves, "(\"a\":42),0\n(\"San Juan\":7),0\n");
    recOk += TestRecords<HashTable<HashTableTraits<string, TX>>>("HashTable", claves, htable); ++rec;

    filesystem::path lugares = OUTPUT_DIR_PATH / "datos_rtree.txt";
    rtree.saveRecords(lugares.string());   // una linea {caja} "lugar",ref por entrada
    recOk += TestRecords<RTree<RTreeTraits<string, double>>>("RTree (saveRecords -> loadRecords)", lugares, rtree); ++rec;
    cout << "\n" << recOk << " de " << rec << " contenedores cargaron el archivo de registros\n";

    cout << "\n-- Registros invalidos: error con el numero de linea y el contenedor sin cambios --\n";
    filesystem::path malo = OUTPUT_DIR_PATH / "datos_malo.txt";
    size_t badRec = 0, badRecOk = 0;
    badRecOk += TestBadRecords(bp, "BPlusTree", malo, "30,3\nxx,5\n"); ++badRec;
    badRecOk += TestBadRecords(bp, "BPlusTree", malo, "30,abc\n"); ++badRec;
    badRecOk += TestBadRecords(bp, "BPlusTree", malo, "30,3 extra\n"); ++badRec;
    badRecOk += TestBadRecords(bp, "BPlusTree", malo, "30;3\n"); ++badRec;
    badRecOk += TestBadRecords(rtree, "RTree", malo, "{1,1,1,1} \"Casa\",0\n{2,2} \"Mal\"\n"); ++badRec;
    string missing;
    try {
        bp.loadRecords("no_existe.txt");
    } catch (const runtime_error& e) {
        missing = e.what();
    }
    badRecOk += !missing.empty(); ++badRec;
    cout << Verdict(!missing.empty()) << " BPlusTree.loadRecords(\"no_existe.txt\"): " << missing << "\n";
    cout << "\n" << badRecOk << " de " << badRec << " registros invalidos se rechazaron; save/load: "
         << ioOk << " de " << io << " OK\n";
}

// Explorador interactivo: un menú numerado por estructura (./main --explorar)

// Muestra el prompt y lee una línea; false si se acabó la entrada (Ctrl+D)
static bool ReadCommand(const string& prompt, string& line) {
    cout << styled(prompt).bright_cyan().bold() << " " << flush;
    if (getline(cin, line)) return true;
    cout << "\n";
    return false;
}

// Mensaje de error en rojo
static void PrintError(const string& message) {
    cout << styled("error: ").bright_red().bold() << message << "\n";
}

static void ExploreBPlusTree() {
    BPlusTree<BPlusTreeAscTraits<TX>> tree(4);
    TX keys[] = {10, 20, 30, 40, 50, 60, 70, 80, 25, 35};
    for (TX k : keys) tree.push_back(k, k * 10);
    string file = (OUTPUT_DIR_PATH / "explorar_bplus.txt").string(), line;
    while (true) {
        cout << "\n" << styled(" Arbol B+ (orden 4): " + to_string(tree.size()) + " claves, altura " +
                               to_string(tree.height()) + " ").pure_black().bg_bright_green() << "\n";
        tree.print_tree(cout);
        cout << "  i <clave>  insertar        e <clave>  eliminar      b <clave>  buscar\n"
             << "  r <a> <b>  rango [a, b]    g  guardar               c  cargar lo guardado\n"
             << "  f <ruta>   cargar un archivo de registros 'valor,ref'          0  volver\n";
        if (!ReadCommand("B+>", line)) return;
        istringstream in(line);
        string cmd, path;
        TX a = 0, b = 0;
        in >> cmd;
        try {
            if (cmd == "0") return;
            if (cmd == "i" && in >> a) {
                tree.push_back(a, a * 10);
                cout << "insertado " << a << " (ref " << a * 10 << ")\n";
            } else if (cmd == "e" && in >> a) {
                cout << (tree.remove(a) ? "eliminado " : "no existe ") << a << "\n";
            } else if (cmd == "b" && in >> a) {
                Ref ref = 0;
                if (tree.find(a, ref)) cout << a << " encontrado, ref " << ref << "\n";
                else cout << a << " no existe\n";
            } else if (cmd == "r" && in >> a >> b) {
                TestRange(tree, a, b);
            } else if (cmd == "g") {
                tree.save(file);
                cout << "guardado en " << file << "\n";
            } else if (cmd == "c") {
                tree.load(file);
                cout << "cargado desde " << file << "\n";
            } else if (cmd == "f" && in >> quoted(path)) {
                cout << tree.loadRecords(path) << " registros cargados desde " << path << "\n";
            } else {
                PrintError("comando no valido");
            }
        } catch (const runtime_error& e) {
            PrintError(e.what());
        }
    }
}

static void ExploreGraph() {
    Graph<GraphTraits<string, TX>> peru;
    peru.addEdge("Lima", "Ica", 300);
    peru.addEdge("Lima", "Huancayo", 310);
    peru.addEdge("Ica", "Arequipa", 700);
    peru.addEdge("Huancayo", "Cusco", 600);
    peru.addEdge("Arequipa", "Cusco", 500);
    peru.addEdge("Arequipa", "Puno", 290);
    peru.addEdge("Cusco", "Puno", 390);
    peru.addVertex("San Martin");

    // Heurística en línea recta; 0 para un vértice sin coordenadas (sigue siendo admisible)
    HashTable<HashTableTraits<string, Punto>> pos;
    pos["Lima"]       = Punto{-77.04 * 108.6, -12.05 * 111};
    pos["Ica"]        = Punto{-75.73 * 108.6, -14.07 * 111};
    pos["Huancayo"]   = Punto{-75.21 * 108.6, -12.07 * 111};
    pos["Arequipa"]   = Punto{-71.54 * 108.6, -16.41 * 111};
    pos["Cusco"]      = Punto{-71.97 * 108.6, -13.53 * 111};
    pos["Puno"]       = Punto{-70.02 * 108.6, -15.84 * 111};
    pos["San Martin"] = Punto{-76.36 * 108.6,  -6.49 * 111};
    auto rectaKm = [&pos](const string& a, const string& b) -> TX {
        Punto p{0, 0}, q{0, 0};
        if (!pos.find(a, p) || !pos.find(b, q)) return 0;
        return DistanciaKm(p, q);
    };

    string file = (OUTPUT_DIR_PATH / "explorar_grafo.txt").string(), line;
    while (true) {
        cout << "\n" << styled(" Grafo de ciudades: " + to_string(peru.size()) + " vertices, " +
                               to_string(peru.edges()) + " aristas ").pure_black().bg_bright_magenta() << "\n";
        peru.print_graph(cout);
        cout << "  p <origen> <destino>  camino: Dijkstra y A* (cuantos vertices expande cada uno)\n"
             << "  a <origen> <destino> <km>  agregar arista     t <vertice>  recorridos BFS y DFS\n"
             << "  g  guardar     c  cargar lo guardado     0  volver      (nombres con espacio: \"San Martin\")\n";
        if (!ReadCommand("Grafo>", line)) return;
        istringstream in(line);
        string cmd, from, to;
        TX km = 0;
        in >> cmd;
        try {
            if (cmd == "0") return;
            if (cmd == "p" && in >> quoted(from) >> quoted(to)) {
                TestAStar(peru, from, to, Identidad<TX>, SinHeuristica<string>, "Dijkstra");
                TestAStar(peru, from, to, Identidad<TX>, rectaKm, "A*      ");
            } else if (cmd == "a" && in >> quoted(from) >> quoted(to) >> km) {
                peru.addEdge(from, to, km);
                cout << "arista " << from << " - " << to << " (" << km << " km) agregada\n";
            } else if (cmd == "t" && in >> quoted(from)) {
                TestGraphTraversal(peru, from);
            } else if (cmd == "g") {
                peru.save(file);
                cout << "guardado en " << file << "\n";
            } else if (cmd == "c") {
                peru.load(file);
                cout << "cargado desde " << file << "\n";
            } else {
                PrintError("comando no valido");
            }
        } catch (const runtime_error& e) {
            PrintError(e.what());
        }
    }
}

static void ExploreRTree() {
    using Tree = RTree<RTreeTraits<string, double>>;
    using Box  = Tree::Box;
    Tree tree(4);
    InsertMapPlaces(tree);
    string file = (OUTPUT_DIR_PATH / "explorar_rtree.txt").string(), line;
    while (true) {
        cout << "\n" << styled(" R-Tree (M = 4): " + to_string(tree.size()) + " lugares, altura " +
                               to_string(tree.height()) + " ").pure_black().bg_bright_blue() << "\n";
        tree.print_tree(cout);
        cout << "  s <x1> <y1> <x2> <y2>  buscar en una zona      i <x> <y> <nombre>  insertar un lugar\n"
             << "  g  guardar     c  cargar lo guardado     0  volver\n";
        if (!ReadCommand("R-Tree>", line)) return;
        istringstream in(line);
        string cmd, name;
        double x1 = 0, y1 = 0, x2 = 0, y2 = 0;
        in >> cmd;
        try {
            if (cmd == "0") return;
            if (cmd == "s" && in >> x1 >> y1 >> x2 >> y2) {
                cout << "Lugares en " << Box(x1, y1, x2, y2) << ": ";
                tree.search(Box(x1, y1, x2, y2), PrintEntry<Tree::value_type>, cout);
                cout << "\n";
            } else if (cmd == "i" && in >> x1 >> y1 >> quoted(name)) {
                tree.insert(Box(x1, y1), name);
                cout << name << " insertado en (" << x1 << ", " << y1 << ")\n";
            } else if (cmd == "g") {
                tree.save(file);
                cout << "guardado en " << file << "\n";
            } else if (cmd == "c") {
                tree.load(file);
                cout << "cargado desde " << file << "\n";
            } else {
                PrintError("comando no valido");
            }
        } catch (const runtime_error& e) {
            PrintError(e.what());
        }
    }
}

static void ExploreFiles() {
    string line;
    while (true) {
        cout << "\n" << styled(" Archivos y pruebas de persistencia ").pure_black().bg_bright_yellow() << "\n"
             << "  t  correr todas las pruebas de persistencia (DemoFile)\n"
             << "  l  listar los archivos de " << OUTPUT_DIR_PATH.string() << "/\n"
             << "  v <ruta>  ver un archivo (tamano y primeras lineas)          0  volver\n";
        if (!ReadCommand("Archivos>", line)) return;
        istringstream in(line);
        string cmd, path;
        in >> cmd;
        if (cmd == "0") return;
        if (cmd == "t") {
            DemoFile();
        } else if (cmd == "l") {
            for (const auto& entry : filesystem::directory_iterator(OUTPUT_DIR_PATH))
                if (entry.is_regular_file())
                    cout << "  " << entry.path().filename().string() << "  (" << entry.file_size() << " bytes)\n";
        } else if (cmd == "v" && in >> quoted(path)) {
            ifstream file(path);
            if (!file) {
                PrintError("no se puede abrir " + path);
                continue;
            }
            cout << path << " (" << filesystem::file_size(path) << " bytes):\n";
            string text;
            for (size_t i = 0; i < 10 && getline(file, text); ++i)
                cout << "  " << (text.size() > 100 ? text.substr(0, 100) + "..." : text) << "\n";
        } else {
            PrintError("comando no valido");
        }
    }
}

void Explorer() {
    init_directories();
    string line;
    while (true) {
        cout << "\n" << styled(" AEDAv: explorador de estructuras ").pure_black().bg_bright_white() << "\n"
             << "  1) Arbol B+      2) Grafo y A*      3) R-Tree      4) Archivos y pruebas      0) Salir\n";
        if (!ReadCommand(">", line)) return;
        if (line == "0") return;
        if (line == "1") ExploreBPlusTree();
        else if (line == "2") ExploreGraph();
        else if (line == "3") ExploreRTree();
        else if (line == "4") ExploreFiles();
        else PrintError("elige 0, 1, 2, 3 o 4");
    }
}
