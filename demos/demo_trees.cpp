/**
 * @file demo_trees.cpp
 * @brief Pruebas de arboles binarios y AVL (`OrderedTreeTag`).
 */

#include "demo_common.h"
#include "../containers/binarytree.h"
#include "../containers/avltree.h"
#include "../Demos.h"

using namespace std;

template <demo::OrderedTreeLike TreeContainer>
void TestBinaryTree(TreeContainer& tree, const string& filename) {
    using Node = typename TreeContainer::Node;
    ofstream(filename, ios::trunc).close();

    TestContainer(tree, {{50, 5}, {20, 2}, {80, 8}, {10, 1}, {30, 3}, {70, 7}, {90, 9}}, filename);

    cout << "\nVisualizacion vertical del arbol:" << endl;
    tree.PrintVertical();

    TestTraversal(tree);

    cout << "\nPruebas de los 6 recorridos (6-en-1 iteradores):" << endl;
    cout << "1. InOrder   (Forward):  [ "; tree.in_order().call(PrintNode<Node>, cout); cout << "]" << endl;
    cout << "2. InOrder   (Backward): [ "; tree.reverse_in_order().call(PrintNode<Node>, cout); cout << "]" << endl;
    cout << "3. PreOrder  (Forward):  [ "; tree.pre_order().call(PrintNode<Node>, cout); cout << "]" << endl;
    cout << "4. PreOrder  (Backward): [ "; tree.reverse_pre_order().call(PrintNode<Node>, cout); cout << "]" << endl;
    cout << "5. PostOrder (Forward):  [ "; tree.post_order().call(PrintNode<Node>, cout); cout << "]" << endl;
    cout << "6. PostOrder (Backward): [ "; tree.reverse_post_order().call(PrintNode<Node>, cout); cout << "]" << endl;

    tree.ApplyFunction(AddOne);
    cout << "\nArbol tras usar AddOne: " << tree << endl;
    tree.PrintVertical();

    tree.ApplyFunction(AddX<TX>, TX(10));
    cout << "Arbol tras usar AddX(10): " << tree << endl;
    tree.PrintVertical();

    tree.clear();
    cout << "Arbol luego de usar clear: " << tree << " (empty: " << boolalpha << tree.empty() << ")" << endl;

    TreeContainer new_tree;
    ifstream in(filename);
    in >> new_tree;
    in.close();
    cout << "\nArbol leido desde archivo (" << filename << "): " << new_tree << endl;
    new_tree.PrintVertical();

    tree = new_tree;
    cout << "Arbol tras operator= (copia profunda en Pre-Order): " << tree << endl;

    cout << "\n--- Pruebas de eliminacion (remove) ---" << endl;
    tree.remove(10);
    cout << "Tras eliminar 10 (nodo hoja): " << tree << endl;
    tree.PrintVertical();

    tree.remove(20);
    cout << "Tras eliminar 20 (nodo con 1 hijo): " << tree << endl;
    tree.PrintVertical();

    tree.remove(50);
    cout << "Tras eliminar 50 (raiz con 2 hijos): " << tree << endl;
    tree.PrintVertical();

    try {
        tree.remove(999);
    } catch (const out_of_range& e) {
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

template <demo::OrderedTreeLike TreeContainer>
void RunRotationTest(const string& rotation_name, initializer_list<TX> values) {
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

template <demo::OrderedTreeLike TreeContainer>
void TestAVLTree(TreeContainer& tree, const string& filename) {
    PrintColored(cout, ">>> Reutilizando suite de Binary Tree sobre AVLTree <<<", Color::Cyan);
    TestBinaryTree(tree, filename);

    cout << "\n======================================================" << endl;
    cout << "   DEMOSTRACION DE LOS 4 CASOS DE ROTACION AVL" << endl;
    cout << "======================================================" << endl;
    RunRotationTest<TreeContainer>("Left-Left (LL) -> Rotacion Derecha Simple", {30, 20, 10});
    RunRotationTest<TreeContainer>("Right-Right (RR) -> Rotacion Izquierda Simple", {10, 20, 30});
    RunRotationTest<TreeContainer>("Left-Right (LR) -> Doble Rotacion (Izq-Der)", {30, 10, 20});
    RunRotationTest<TreeContainer>("Right-Left (RL) -> Doble Rotacion (Der-Izq)", {10, 30, 20});

    cout << "\n======================================================" << endl;
    cout << "   INSERCION SECUENCIAL 1..7 (Degeneracion vs Balanceo)" << endl;
    cout << "======================================================" << endl;
    TreeContainer sequential;
    for (TX i = 1; i <= 7; ++i) sequential.insert(i, Ref(i));
    cout << "Arbol resultante: " << sequential << endl;
    sequential.PrintVertical();
    DisplayTreeMetrics(sequential);

    cout << "\n--- Semantica de Copia y Movimiento en AVL ---" << endl;
    TreeContainer copied(sequential);
    cout << "Copia profunda: " << copied << endl;
    DisplayTreeMetrics(copied);

    TreeContainer moved(std::move(copied));
    cout << "Tras mover la copia a 'moved': " << moved << endl;
    cout << "Estado de 'copied' post-move (empty): " << boolalpha << copied.empty() << endl;
    DisplayTreeMetrics(moved);

    cout << "\n--- Rebalanceo durante eliminaciones ---" << endl;
    moved.remove(1);
    moved.remove(3);
    moved.remove(2);
    cout << "Tras eliminar 1, 3 y 2: " << moved << endl;
    moved.PrintVertical();
    DisplayTreeMetrics(moved);

    cout << "\n======================================================" << endl;
    cout << "   PRUEBA DE ESTRES CON 1,000 ELEMENTOS CONCURRENTES" << endl;
    cout << "======================================================" << endl;
    TreeContainer large;
    for (TX i = 1; i <= 1000; ++i) large.insert(i, Ref(i));
    cout << "1,000 nodos insertados secuencialmente:" << endl;
    DisplayTreeMetrics(large);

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
