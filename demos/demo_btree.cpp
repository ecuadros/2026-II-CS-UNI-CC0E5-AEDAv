/**
 * @file demo_btree.cpp
 * @ingroup demos
 * @brief Árbol B y Árbol B+: inserción, borrado, rango y concurrencia.
 */

#include "demo_utils.h"

// Árboles B y B+: datos del MainArbolB.cpp original
static const string BT_KEYS_INSERT = "D1XJ2xTg8zKL9AhijOPQcEowRSp0NbW567BUfCqrs4FdtYZakHIuvGV3eMylmn";
static const string BT_KEYS_REMOVE = "DYZakHIUwxVJ203ejOP9Qc8AdtuEop1XvTRghSNbW567BfiCqrs4FGMyzKLlmn";

/** @brief Inserta y borra las claves de ejemplo en un árbol B o B+ de orden `order`, imprimiéndolo. */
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

/** @brief `NThreads` hilos insertan, buscan y eliminan sobre el mismo árbol. */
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

/** @brief Búsqueda por rango del B+: baja una vez y sigue las hojas con `next()`. */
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
