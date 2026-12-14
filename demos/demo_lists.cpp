/**
 * @file demo_lists.cpp
 * @ingroup demos
 * @brief Listas enlazadas (simple, doble, circulares) y Deque.
 */

#include "demo_utils.h"

/** @brief Prueba de una lista: inserción, recorridos, búsqueda y lectura desde archivo. */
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

/** @brief Prueba lo propio de una lista doble: recorrido hacia atrás. */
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
