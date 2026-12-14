/**
 * @file main.cpp
 * @ingroup demos
 * @brief Punto de entrada principal que ejecuta las demostraciones del repositorio.
 */

#include <string>
#include "demos/demos.h"

using namespace std;

/**
 * @brief Ejecuta secuencialmente todas las demostraciones de estructuras de datos.
 *
 * Compilar con `make` y ejecutar con `./main`. Con `./main --explorar` abre el menú interactivo.
 * @return Código de salida del programa (`0` si finaliza correctamente).
 */
int main(int argc, char** argv) {
    if (argc > 1 && string(argv[1]) == "--explorar") {
        Explorer();
        return 0;
    }
    // DemoVector();
    // DemoRaceCondition();
    // DemoLinkedList();
    // DemoHeap();
    // DemoBinaryTree();
    // DemoHashTable();
    // DemoMerkleTree();
    // DemoGotoxy();
    // DemoPointersToFunctions();
    // DemoBTree();
    // DemoBPlusTree();
    // DemoDeque();
    // DemoGraph();
    //DemoRTree();
    DemoFile();
    return 0;
}