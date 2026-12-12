/**
 * @file demo_rtree.cpp
 * @ingroup demos
 * @brief R-Tree: lugares de un mapa, búsqueda por ventana y vecino más cercano.
 */

#include "demo_utils.h"

/** @brief Imprime el valor de una entrada (para `search`). */
template <typename Entry>
void PrintEntry(const Entry& entry, ostream& os) {
    os << entry.value << " ";
}

/** @brief Predicado: `true` si el lugar tiene área (no es un punto). */
template <typename Node>
bool IsArea(Node& node) {
    return node.getValue().box.area() > 0;
}

/** @brief Mueve la caja del lugar `dx`, `dy` (para `ApplyFunction`). */
template <typename Node, typename T>
void ShiftBox(Node& node, T dx, T dy) {
    auto& b = node.value().box;
    b.lo[0] += dx; b.hi[0] += dx;
    b.lo[1] += dy; b.hi[1] += dy;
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
