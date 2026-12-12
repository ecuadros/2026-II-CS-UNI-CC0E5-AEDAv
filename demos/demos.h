/**
 * @file demos.h
 * @ingroup demos
 * @brief Declaraciones de las funciones de demostración de estructuras de datos y utilidades.
 */

#ifndef __DEMOS_H__
#define __DEMOS_H__
#include "../types.h"
#include "../containers/trees/heap.h"

/** @brief Demostración de operaciones y renderizado de `Vector`. */
void DemoVector();
/** @brief Demostración de contenedores personalizados y serialización. */
void DemoCustomContainer();
/** @brief Demostración de condición de carrera en operaciones concurrentes. */
void DemoRaceCondition();
/** @brief Demostración de listas enlazadas (simple, doble, circular) y su renderizado. */
void DemoLinkedList();
/** @brief Demostración de montículos (`Heap` / `MinHeap` / `MaxHeap`) y `rebuild()`. */
void DemoHeap();
/** @brief Demostración de árboles binarios, recorridos de Euler y `AVLTree`. */
void DemoBinaryTree();
/** @brief Demostración de tablas hash (`HashTable`) con encadenamiento. */
void DemoHashTable();
/** @brief Demostración de árboles de Merkle (`MerkleTree`) y pruebas de auditoría. */
void DemoMerkleTree();
/** @brief Demostración de posicionamiento directo en consola con `gotoxy`. */
void DemoGotoxy();
/** @brief Demostración de punteros a funciones (directo, arreglo y `map`). */
void DemoPointersToFunctions();
/** @brief Demostración del árbol B (`BTree`): inserción, búsqueda, recorrido, lectura/escritura y eliminación. */
void DemoBTree();
/** @brief Demostración del árbol B+ (`BPlusTree`). */
void DemoBPlusTree();
/** @brief Demostración de `Deque`, `Queue` y `Stack`. */
void DemoDeque();
/** @brief Demostración del grafo (`Graph`): aristas, copia y lectura desde archivo. */
void DemoGraph();
/** @brief Demostración del R-Tree (`RTree`): inserción, búsqueda por zona, copia y lectura desde archivo. */
void DemoRTree();
/** @brief Guarda y lee de archivo todos los contenedores y compara el resultado. */
void DemoFile();
/** @brief Estudio interactivo de pantalla completa: B+, grafo con A*, R-Tree y archivos (`make explorar`). */
void Explorer();

#endif // __DEMOS_H__