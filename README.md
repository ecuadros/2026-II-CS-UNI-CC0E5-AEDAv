# Contenedores AED — B+ Tree, Grafo y R Tree

Estructuras de datos genéricas en **C++23** del proyecto `2026-II-CS-UNI-CC0E5-AEDAv`:

| Estructura | Archivo | Idea central | Uso típico |
|---|---|---|---|
| **B+ Tree** | `containers/bplus_tree.h` | Árbol balanceado de búsqueda; los datos viven solo en las hojas, enlazadas en orden | Índices ordenados, búsquedas por rango, recorrido secuencial |
| **Grafo** | `containers/graph.h` | Lista de adyacencia con vértices indexados por valor y posición 3D | Redes, mapas, caminos mínimos (A\* / Dijkstra) |
| **R Tree** | `containers/rtree.h` | Árbol balanceado de MBR (rectángulos) 2D agrupados por proximidad espacial | Consultas espaciales por ventana / intersección |

Las tres estructuras comparten la misma arquitectura del proyecto:
heredan de `GeneralContainer<Traits, Mixins...>`, usan *traits*
ascendentes/descendentes para definir el comparador, protegen sus métodos
públicos con el mutex recursivo de `ContainerCore` (una misma instancia
puede compartirse entre hilos), admiten copia profunda y movimiento, y se
serializan con `operator<<` / `operator>>`.

## Contenido

- [Arquitectura común](#arquitectura-común)
- [1. B+ Tree](#1-b-tree)
- [2. Grafo](#2-grafo)
- [3. R Tree](#3-r-tree)
- [Compilación y ejecución](#compilación-y-ejecución)
- [Archivos generados](#archivos-generados)

## Arquitectura común

```mermaid
classDiagram
    class GeneralNode {
        -Tvalue_type
        -Refm_ref
        +getValue() T
        +getRef() Ref
    }
    class ContainerCore {
        <<abstract>>
        +mutex m_mutex
        +push_back(T value, Ref ref)*
        +begin() ForwardIterator*
        +end() ForwardIterator*
        +empty() bool
        +clear()*
    }
    class GeneralContainer {
        +value_type
        +Node
        +ForwardIterator
    }
    class DefaultTraits {
        +value_type
        +Ref
        +Compare
    }
    class AscendingTraits {
        <<alias de DefaultTraits>>
        +Compare = less
    }
    class DescendingTraits {
        <<alias de DefaultTraits>>
        +Compare = greater
    }
    ContainerCore <|-- GeneralContainer : herencia
    DefaultTraits <|-- AscendingTraits
    DefaultTraits <|-- DescendingTraits
    GeneralContainer <|-- BaseBPlusTree
    GeneralContainer <|-- BaseGraph
    GeneralContainer <|-- BaseRTree
```

Convenciones que se repiten en las tres estructuras:

- **Alias estándar**: `BPlusTree<Traits>`, `Graph<Traits>` y
  `RTree<Traits>` fijan los mixins del proyecto
  (`Callable`, `Applicable`, `Searchable`, `Printable`, `Readable`, y
  `ReverseCallable` además en el B+ Tree).
- **Copia / movimiento**: constructor y asignación de copia hacen copia
  profunda; los de movimiento dejan el origen vacío.
- **Persistencia en texto**: cada formato empieza con una etiqueta
  (`BPlusTree`, `Graph`, `RTree`) seguida de metadatos y una línea por
  elemento. Si el formato es inválido se activa `failbit`.
- **Seguridad en hilos**: los métodos públicos toman el mutex recursivo.
  Los iteradores **no** toman el mutex durante el recorrido, así que no
  deben usarse mientras otro hilo modifica la estructura.

---

## 1. B+ Tree

`containers/bplus_tree.h` — alias `BPlusTree<Traits>` sobre `BaseBPlusTree<Traits, Mixins...>`.

### Concepto

- Los **datos (clave + referencia) viven únicamente en las hojas**; los
  nodos internos guardan solo claves separadoras.
- Convención de separadores: `separador[i] = minimumKey(hijo[i+1])`, es
  decir, la clave menor del hijo derecho.
- Las hojas están **enlazadas con `next` / `prev`**, por eso `begin()` /
  `rbegin()` recorren la lista de hojas sin pilas ni vectores auxiliares.
- `order` es el **máximo de claves por página** (por defecto `3`, mínimo
  normalizado `2`); el mínimo por página es `order / 2`.
- `unique = true` por defecto: rechaza claves duplicadas. Con
  `unique = false` se admiten duplicados.

```mermaid
flowchart TD
    R["Raíz interna: 30 | 50"]
    R --> I1["Interna: 10 | 20"]
    R --> I2["Interna: 40"]
    R --> I3["Interna: 60 | 70"]
    I1 --> L1["Hoja: 10 20"]
    I1 --> L2["Hoja: 25"]
    I2 --> L3["Hoja: 30 35"]
    I2 --> L4["Hoja: 40 45"]
    I3 --> L5["Hoja: 50 61"]
    I3 --> L6["Hoja: 70"]
    L1 -->|"next"| L2
    L2 -->|"next"| L3
    L3 -->|"next"| L4
    L4 -->|"next"| L5
    L5 -->|"next"| L6
```

> Figura esquemática. Cada hoja guarda además el enlace inverso `prev`.

### Clases

```mermaid
classDiagram
    class GeneralNode {
        +getValue() T
        +getRef() Ref
    }
    class BPlusTreeNode {
        -TL m_useCounter
        +useCounter() TL
        +getUseCounter() TL
    }
    class BPlusTreePage {
        -int m_MaxKeys
        -int m_MinKeys
        -bool m_Unique
        -bool m_Leaf
        -int m_Count
        -PagePtr m_Parent
        -PagePtr m_Next
        -PagePtr m_Prev
        -vector keys
        -vector records
        -vector children
        +isLeaf() bool
        +overflow() bool
        +underflow() bool
        +findLeafForKey(key) PagePtr
    }
    class BPlusTreeIterator {
        -PagePtr m_leaf
        -TX m_index
        +operator++() MySelf
        +leaf() PagePtr
        +index() TX
    }
    class BPlusTreeBaseTraits {
        +Node
        +Page
        +ForwardIterator
        +BackwardIterator
    }
    class BPlusTreeTraits {
    }
    class BPlusTreeAscTraits {
    }
    class BPlusTreeDescTraits {
    }
    class BaseBPlusTree {
        -PagePtr m_root
        -PagePtr m_leafHead
        -PagePtr m_leafTail
        -int m_order
        -bool m_unique
        -TS m_numKeys
        -int m_height
        +insert(value, ref) bool
        +remove(value) Node
        +contains(value) bool
        +search(value) NodeRef
        +Search(value) Ref
        +begin() ForwardIterator
        +rbegin() BackwardIterator
        +Print(os)
    }
    class BPlusTree {
        <<alias>>
        BaseBPlusTree con mixins estándar
    }
    GeneralNode <|-- BPlusTreeNode
    BPlusTreeBaseTraits <|-- BPlusTreeTraits
    BPlusTreeBaseTraits <|-- BPlusTreeAscTraits
    BPlusTreeBaseTraits <|-- BPlusTreeDescTraits
    GeneralContainer <|-- BaseBPlusTree : herencia
    BaseBPlusTree <|-- BPlusTree : alias
    BPlusTreePage "1" *-- "0..*" BPlusTreePage : children / parent
    BPlusTreePage "1" *-- "0..*" BPlusTreeNode : records de la hoja
    BaseBPlusTree *-- BPlusTreePage : root, leafHead, leafTail
    BPlusTreeIterator --> BPlusTreePage : hoja actual
```

- `BPlusTreeNode`: clave + referencia (`GeneralNode`) y un contador de
  usos que se incrementa en cada `Search()` exitosa.
- `BPlusTreePage`: una página hoja (claves + registros) o interna
  (separadores + hijos). No se copia; el árbol la clona al copiarse.
- `BPlusTreeIterator<Page, 0>` (ascendente) y `<Page, 1>` (descendente):
  avanzan por la lista de hojas enlazadas.

### Operaciones

```mermaid
flowchart TD
    A["insert(key, ref)"] --> B["Descender por los separadores hasta la hoja"]
    B --> C{"La clave ya existe y unique?"}
    C -->|"sí"| D["Devolver false sin insertar"]
    C -->|"no"| E["Insertar ordenada en la hoja"]
    E --> F{"Hoja desborda? m_Count mayor que m_MaxKeys"}
    F -->|"no"| G["Actualizar separadores y size"]
    F -->|"sí"| H["Dividir la hoja: la mitad derecha pasa a una hoja nueva"]
    H --> I["Promover el separador = mínimo de la hoja derecha"]
    I --> J{"El padre desborda?"}
    J -->|"sí"| K["Dividir el padre y seguir subiendo"]
    K --> J
    J -->|"no"| G
```

Al **eliminar**: si la hoja queda por debajo del mínimo, el rebalanceo
presta elementos a un hermano o fusiona páginas (`borrow*` / `merge*`),
refresca los separadores, y colapsa la raíz si queda interna vacía
(`collapseRootUnlocked`). Al insertar/eliminar/actualizar separadores
también se mantiene la doble lista de hojas.

### API principal

| Método | Descripción |
|---|---|
| `BaseBPlusTree(order = 3, unique = true)` | Crea un árbol vacío; `order` = máx. de claves por página (≥ 2) |
| `insert(value, ref)` / `Insert(key, ref)` | Inserta; `false` si duplicado y `unique` |
| `push_back(value, ref)` | Interfaz `ContainerCore`, delega en `insert` |
| `remove(value)` | Elimina y devuelve copia del nodo (por defecto si no existe) |
| `remove(value, ref)` / `Remove(key, ref)` / `erase(value)` | Elimina; devuelve `bool` |
| `findNodePtr(value)` | Puntero al nodo o `nullptr` |
| `contains(value)` | `true` si la clave existe |
| `search(value)` | Referencia al nodo; lanza `std::out_of_range` si no existe |
| `Search(value)` | Referencia asociada; incrementa `useCounter`; `-1` (Ref integral) o `Ref{}` si no existe |
| `Search(value, ref)` | Escribe la referencia y devuelve `bool` |
| `size()` / `height()` / `order()` (`GetOrder()`) / `unique()` | Metadatos del árbol |
| `begin()` / `end()` | Recorrido ascendente por las hojas enlazadas |
| `rbegin()` / `rend()` | Recorrido descendente |
| `Print(os)` / `print_bplus_tree(tree)` | Imprime la estructura por niveles |
| `ApplyFunction(func, args...)` | Aplica `func` a cada nodo y **reconstruye** el árbol (las claves pueden cambiar) |
| `operator<<` / `operator>>` | Persistencia en texto (ver formato abajo) |

> **Advertencia**: los punteros de `findNodePtr` / `search` quedan
> invalidados por inserciones o eliminaciones posteriores.

### Ejemplo

```cpp
#include <fstream>
#include <iostream>
#include "containers/bplus_tree.h"

using TreeType = BPlusTree<BPlusTreeAscTraits<TX, TXX>>;

int main() {
TreeType tree(3);              // order = 3, unique = true
tree.insert(40, 6);
tree.insert(20, 2);
tree.insert(10, 1);
tree.push_back(25, 4);         // interfaz ContainerCore

std::cout << tree.Search(25) << "\n";   // referencia de la clave 25
std::cout << tree.contains(99) << "\n"; // 0
tree.remove(20);

for (auto it = tree.begin(); it != tree.end(); ++it)
    std::cout << it->getValue() << ":" << it->getRef() << " ";
std::cout << "\n";

print_bplus_tree(tree);        // estructura por niveles

std::ofstream out("bplustree.txt");
out << tree;
out.close();

TreeType loaded;
std::ifstream in("bplustree.txt");
in >> loaded;
return 0;
}
```

### Formato de persistencia (`bplustree.txt`)

```text
BPlusTree 3 1 10
E 6 8
E 11 1
E 23 3
```

Primera línea: `BPlusTree <order> <unique 0/1> <cantidad>`. Cada línea
`E <clave> <referencia>` en orden ascendente.

### Complejidad

| Operación | Costo aprox. |
|---|---|
| `insert` / `remove` / `Search` / `contains` | `O(log_m n)` por la altura del árbol |
| Recorrido completo `begin()..end()` | `O(n)`, `O(1)` amortizado por elemento |

---

## 2. Grafo

`containers/graph.h` — alias `Graph<Traits>` sobre `BaseGraph<Traits, Mixins...>`.

### Concepto

- **Lista de adyacencia**: cada vértice guarda `vector<Adjacency>` con
  `{target*, weight, directed}`. Si la arista ya existe, `setArc`
  actualiza peso y dirección en vez de duplicarla.
- Cada vértice (`GraphVertexNode`) acumula **valor + referencia +
  posición 3D `(x, y, z)`** + su lista de adyacencia.
- Dos estructuras en paralelo: un **índice `map<valor, NodePtr>`**
  (`m_vertices`, búsqueda por valor) y un **vector en orden de
  inserción** (`m_order`), que es el que recorren `begin()` / `end()`.
- Una arista **no dirigida** se guarda en ambos sentidos, pero
  `edges()` la reporta una sola vez. Una **dirigida** solo existe en el
  sentido `from -> to`.
- `size()` cuenta **vértices**; el número de aristas es `edges().size()`.
  `addVertex` sobre un valor existente actualiza referencia y posición,
  no crea un vértice nuevo.

```mermaid
flowchart LR
    subgraph G["BaseGraph"]
        IDX["m_vertices: map valor a NodePtr"]
        ORD["m_order: vector en orden de inserción"]
    end
    A["Arad (x, y, z)"]
    S["Sibiu (x, y, z)"]
    Z["Zerind (x, y, z)"]
    B["Bucharest (x, y, z)"]
    A -->|"140"| S
    S -->|"140"| A
    A -->|"75"| Z
    Z -->|"75"| A
    S -->|"99"| B
    B -->|"99"| S
    IDX --> A
    IDX --> S
    IDX --> Z
    IDX --> B
    ORD --> A
    ORD --> S
    ORD --> Z
    ORD --> B
```

### Clases

```mermaid
classDiagram
    class GeneralNode {
        +getValue() T
        +getRef() Ref
    }
    class GraphVertexNode {
        -TD m_x
        -TD m_y
        -TD m_z
        -AdjacencyList m_adjacency
        +setPosition(x, y, z)
        +setArc(target, weight, directed)
        +hasArc(target) TB
        +adjacency() AdjacencyList
    }
    class Adjacency {
        +NodePtr target
        +TD weight
        +TB directed
    }
    class GraphEdge {
        +T from
        +T to
        +TD weight
        +TB directed
    }
    class GraphPath {
        +TB found
        +TD cost
        +vector vertices
    }
    class GraphForwardIterator {
        -InnerIterator m_it
        +operator++() GraphForwardIterator
    }
    class GraphTraits {
        +Node
        +ForwardIterator
    }
    class GraphAscTraits {
    }
    class GraphDescTraits {
    }
    class BaseGraph {
        -VertexMap m_vertices
        -vector m_order
        +addVertex(value, ref, x, y, z)
        +addEdge(from, to, weight)
        +addDirectedEdge(from, to, weight)
        +removeVertex(value) TB
        +hasEdge(from, to) TB
        +edges() EdgeList
        +astar(start, goal) Path
        +dijkstra(start, goal) Path
        +writeVTK(filename, path)
        +writeVTP(filename, path)
    }
    class Graph {
        <<alias>>
        BaseGraph con mixins estándar
    }
    GeneralNode <|-- GraphVertexNode
    GraphVertexNode *-- Adjacency : lista de adyacencia
    Adjacency --> GraphVertexNode : target
    GraphTraits <|-- GraphAscTraits
    GraphTraits <|-- GraphDescTraits
    GeneralContainer <|-- BaseGraph : herencia
    BaseGraph <|-- Graph : alias
    BaseGraph *-- GraphVertexNode : vértices
    BaseGraph --> GraphPath : astar / dijkstra
    GraphForwardIterator --> GraphVertexNode : recorre m_order
```

### Búsqueda de camino mínimo (A\* / Dijkstra)

`astar(start, goal)` usa por defecto la heurística **euclidiana** sobre
las posiciones 3D; `dijkstra(start, goal)` es A\* con heurística cero.
Ambos devuelven `GraphPath {found, cost, vertices}`. También hay
heurísticas Manhattan y Chebyshev, y se puede pasar una heurística
propia `TD(const Node&, const Node&)` (debe ser admisible para
garantizar el óptimo).

```mermaid
flowchart TD
    A["astar(start, goal, heurística)"] --> B{"Ambos vértices existen?"}
    B -->|"no"| Z["Path con found = false"]
    B -->|"sí"| C["open = cola de prioridad por f = g + h"]
    C --> D["Extraer el de menor f"]
    D --> E{"Entrada obsoleta? f mayor que g + h"}
    E -->|"sí"| D
    E -->|"no"| F{"Es la meta?"}
    F -->|"sí"| G["Reconstruir el camino con cameFrom, en orden"]
    F -->|"no"| H["Por cada arco: tentativo = g + peso"]
    H --> I{"Mejora el gScore del vecino?"}
    I -->|"sí"| J["Actualizar gScore, cameFrom y encolar con f = tentativo + h"]
    J --> D
    I -->|"no"| D
```

### API principal

| Método | Descripción |
|---|---|
| `addVertex(value, ref, x = 0, y = 0, z = 0)` | Agrega el vértice o actualiza ref/posición si ya existe |
| `push_back(value, ref)` | Interfaz `ContainerCore` (`addVertex` en el origen) |
| `addEdge(from, to, weight = 1.0)` | Arista no dirigida (ambos sentidos); lanza `std::runtime_error` si falta un vértice |
| `addDirectedEdge(from, to, weight = 1.0)` | Arista dirigida `from -> to` |
| `removeEdge(from, to)` | Elimina la arista en ambos sentidos si aplica |
| `removeVertex(value)` | Elimina el vértice y todas las aristas que lo tocan |
| `hasEdge(from, to)` | `true` si existe arco `from -> to` |
| `findNodePtr(value)` | Puntero al vértice o `nullptr` (sobrecarga `const`) |
| `edges()` | Copia de las aristas; las no dirigidas aparecen una vez |
| `size()` | Cantidad de vértices |
| `begin()` / `end()` | Recorrido en **orden de inserción** |
| `ApplyFunction(func, args...)` | Aplica `func` a cada vértice y reconstruye el índice valor → vértice |
| `euclideanHeuristic(a, b)` / `manhattanHeuristic(a, b)` / `chebyshevHeuristic(a, b)` | Heurísticas estáticas 3D |
| `astar(start, goal)` / `astar(start, goal, heuristic)` | Camino mínimo A\* |
| `dijkstra(start, goal)` | Camino mínimo Dijkstra (A\* con `h = 0`) |
| `writeVTK(filename, path = {})` | Exporta a VTK legacy (ParaView) |
| `writeVTP(filename, path = {})` | Exporta a VTP XML (ParaView) |
| `operator<<` / `operator>>` | Persistencia en texto (ver formato abajo) |

> **Advertencias**: el puntero de `findNodePtr` se invalida al eliminar
> el vértice o destruir el grafo. Los valores deben poder leerse/escribirse
> con `>>`/`<<` sin espacios (por eso en el demo las ciudades usan
> guiones bajos: `Rimnicu_Vilcea`).

### Ejemplo (mapa de Rumania, Russell & Norvig)

```cpp
#include <fstream>
#include <iostream>
#include <string>
#include "containers/graph.h"

using GraphType = Graph<GraphAscTraits<std::string, TXX>>;

int main() {
GraphType romania;
romania.addVertex("Arad", 0, -319.964, 177.704, 0.0);
romania.addVertex("Sibiu", 0, -177.140, 180.639, 0.0);
romania.addVertex("Bucharest", 0, 0.0, 0.0, 0.0);

romania.addEdge("Arad", "Sibiu", 140);          // no dirigida
romania.addDirectedEdge("Sibiu", "Bucharest", 99);

auto path = romania.astar("Arad", "Bucharest");
std::cout << path << "\n";                      // [Arad -> Sibiu -> ...] costo 239
// o: auto otro = romania.dijkstra("Arad", "Bucharest");

std::cout << "Ciudades: " << romania.size()
          << ", carreteras: " << romania.edges().size() << "\n";

romania.writeVTK("graph.vtk", path);            // resalta el camino en ParaView
romania.writeVTP("graph.vtp", path);

std::ofstream out("graph.txt");
out << romania;
out.close();
return 0;
}
```

### Formato de persistencia (`graph.txt`)

```text
Graph 20 23
V Arad 0 -319.964 177.704 0
V Bucharest 0 0 0 0
U Arad Zerind 75
D Sibiu Bucharest 99
```

Primera línea: `Graph <nVértices> <nAristas>`. Líneas `V <valor> <ref> <x> <y> <z>`,
`U <from> <to> <peso>` para no dirigidas y `D ...` para dirigidas
(coordenadas y pesos con precisión 17).

### Complejidad

| Operación | Costo aprox. |
|---|---|
| `addVertex` / `findNodePtr` / `hasEdge` | `O(log V)` por el índice `map` |
| `addEdge` / `setArc` | `O(grados)` por la búsqueda lineal en la adyacencia |
| `astar` / `dijkstra` | `O((V + E) log V)` |
| `removeVertex` | `O(V)` arcos revisados, más las adyacencias |
| `edges()` | `O(V + E)` |

---

## 3. R Tree

`containers/rtree.h` — alias `RTree<Traits>` sobre `BaseRTree<Traits, Mixins...>`.

### Concepto

- Índice espacial **2D balanceado**: cada entrada asocia un valor y una
  referencia a un **MBR** (*minimum bounding rectangle*, rectángulo
  alineado a los ejes) `RTreeRect {xmin, ymin, xmax, ymax}`. Un punto es un
  rectángulo degenerado (`RTreeRect::point(x, y)`). Las esquinas se
  normalizan al construir.
- Cada nodo (`RTreeBranch`) guarda el MBR que cubre todo su contenido
  (`recomputeBox()`): las **hojas** guardan entradas; los **nodos
  internos** guardan hijos.
- Inserción por **mínima expansión** del área (en empate, el hijo de
  menor área) y **división cuadrática** al desbordar: se eligen las dos
  semillas que más desperdician área y se reparte minimizando el
  crecimiento de las MBR, respetando `minEntries`.
- `maxEntries` por defecto `4` (normalizado ≥ 2); `minEntries = 0` pide
  la mitad del máximo (se acota entre 1 y `maxEntries / 2`).
- **No hay borrado individual** en esta implementación: solo `clear()`.
- El orden de `begin()` / `end()` y el de la serialización es el de
  **inserción** (`m_entries`), no el orden espacial del árbol.

```mermaid
flowchart TD
    R["Raíz interna - MBR total"]
    R --> N1["Interna - zona suroeste"]
    R --> N2["Interna - zona noreste"]
    N1 --> H1["Hoja: entradas 0, 1, 4, 8"]
    N1 --> H2["Hoja: entradas 5, 9"]
    N2 --> H3["Hoja: entradas 2, 6, 10"]
    N2 --> H4["Hoja: entradas 7, 11, 14"]
    H1 -.->|"MBR de cada entrada"| E1["E0: rectángulo de la parcela 0"]
    H4 -.->|"MBR de cada entrada"| E2["E14: rectángulo de la parcela 14"]
```

### Clases

```mermaid
classDiagram
    class GeneralNode {
        +getValue() T
        +getRef() Ref
    }
    class RTreeRect {
        +TD xmin
        +TD ymin
        +TD xmax
        +TD ymax
        +empty() TB
        +area() TD
        +expand(other)
        +united(other) RTreeRect
        +intersects(other) TB
        +contains(other) TB
        +point(x, y)$ RTreeRect
    }
    class RTreeEntryNode {
        -RTreeRect m_rect
        +getRect() RTreeRectRef
        +setRect(rect)
    }
    class RTreeBranch {
        +TB m_leaf
        +TX m_level
        +RTreeRect m_box
        +vector m_entries
        +vector m_children
        +isLeaf() TB
        +recomputeBox()
    }
    class RTreeForwardIterator {
        -InnerIterator m_it
        +operator++() RTreeForwardIterator
    }
    class RTreeTraits {
        +Node
        +ForwardIterator
    }
    class RTreeAscTraits {
    }
    class RTreeDescTraits {
    }
    class BaseRTree {
        -TS m_maxEntries
        -TS m_minEntries
        -BranchPtr m_root
        -vector m_entries
        +insert(value, ref, rect)
        +insertPoint(value, ref, x, y)
        +query(area) vector
        +query(xmin, ymin, xmax, ymax) vector
        +rootBox() RTreeRect
        +writeVTK(filename)
    }
    class RTree {
        <<alias>>
        BaseRTree con mixins estándar
    }
    GeneralNode <|-- RTreeEntryNode
    RTreeEntryNode *-- RTreeRect : MBR de la entrada
    RTreeTraits <|-- RTreeAscTraits
    RTreeTraits <|-- RTreeDescTraits
    GeneralContainer <|-- BaseRTree : herencia
    BaseRTree <|-- RTree : alias
    RTreeBranch "1" *-- "0..*" RTreeBranch : children si es interna
    RTreeBranch "1" *-- "0..*" RTreeEntryNode : entries si es hoja
    BaseRTree *-- RTreeBranch : m_root
    RTreeForwardIterator --> RTreeEntryNode : recorre m_entries
```

### Inserción y consulta por ventana

```mermaid
flowchart TD
    subgraph INS["Inserción: mínima expansión y división cuadrática"]
        A1["Elegir subárbol: hijo cuya MBR crece menos al unirse con la entrada"] --> A2["Insertar en la hoja"]
        A2 --> A3["recomputeBox de la raíz a la hoja"]
        A3 --> A4{"Hoja con más de maxEntries?"}
        A4 -->|"no"| A5["Listo"]
        A4 -->|"sí"| A6["División cuadrática: semillas de máximo desperdicio y reparto por menor crecimiento"]
        A6 --> A7{"Sube en cascada hasta la raíz?"}
        A7 -->|"raíz dividida"| A8["Nueva raíz interna: el árbol crece un nivel"]
        A7 -->|"no"| A5
    end
    subgraph QRY["Consulta: window query"]
        B1["query(area)"] --> B2{"La MBR del nodo intersecta la ventana?"}
        B2 -->|"no"| B3["Podar la rama: no descender"]
        B2 -->|"sí, es interna"| B4["Descender solo a los hijos que intersectan"]
        B4 --> B2
        B2 -->|"sí, es hoja"| B5["Colectar las entradas que intersectan"]
    end
```

### API principal

| Método | Descripción |
|---|---|
| `BaseRTree(maxEntries = 4, minEntries = 0)` | Crea un árbol vacío; `minEntries = 0` usa la mitad del máximo |
| `insert(value, ref, rect)` | Inserta con MBR explícito |
| `insert(value, ref, xmin, ymin, xmax, ymax)` | Inserta con MBR por coordenadas |
| `insertPoint(value, ref, x, y)` | Inserta como punto (rectángulo degenerado) |
| `push_back(value, ref)` | Interfaz `ContainerCore`: inserta el punto `(0, 0)` |
| `query(area)` / `query(xmin, ymin, xmax, ymax)` | Copias de las entradas que intersectan la ventana |
| `size()` / `height()` | Cantidad de entradas / niveles (0 si vacío) |
| `maxEntries()` / `minEntries()` | Capacidad por nodo |
| `rootBox()` | MBR total del árbol (vacío si está vacío) |
| `begin()` / `end()` | Recorrido en **orden de inserción** |
| `writeVTK(filename)` | Exporta MBR internas, entradas y centros a VTK legacy |
| `operator<<` / `operator>>` | Persistencia en texto (ver formato abajo) |

Utilidades de `RTreeRect`: `empty()`, `width()`, `height()`, `area()`,
`centerX()`, `centerY()`, `expand(other)`, `united(other)`,
`intersects(other)`, `contains(other)` y la fábrica
`RTreeRect::point(x, y)`.

### Ejemplo

```cpp
#include <fstream>
#include <iostream>
#include "containers/rtree.h"

using TreeType = RTree<RTreeAscTraits<TX, TXX>>;

int main() {
TreeType tree(4);   // máximo 4 entradas por nodo
tree.insert(0, 1000, 5, 5, 25, 20);          // parcela como rectángulo
tree.insert(1, 1001, 30, 10, 48, 22);
tree.insertPoint(2, 1002, 55, 15);           // parcela como punto

std::cout << "Entradas: " << tree.size()
          << ", altura: " << tree.height()
          << ", MBR raíz: " << tree.rootBox() << "\n";

const RTreeRect window(35, 25, 70, 55);
auto found = tree.query(window);
for (const auto& node : found)
    std::cout << node.getValue() << " " << node.getRect() << "\n";

tree.writeVTK("rtree.vtk");   // MBR internas y entradas, para ParaView

std::ofstream out("rtree.txt");
out << tree;
out.close();

TreeType loaded;
std::ifstream in("rtree.txt");
in >> loaded;
return 0;
}
```

### Formato de persistencia (`rtree.txt`)

```text
RTree 15 4 2
E 0 1000 5 5 25 20
E 1 1001 30 10 48 22
```

Primera línea: `RTree <cantidad> <maxEntries> <minEntries>`. Cada línea
`E <valor> <ref> <xmin> <ymin> <xmax> <ymax>` en orden de inserción
(coordenadas con precisión 17). Al leer se reconstruye el árbol con la
misma capacidad.

### Complejidad

| Operación | Costo aprox. |
|---|---|
| `insert` | `O(log_m n)` en un árbol sin solapes; peor caso mayor con solapes |
| `query(window)` | Nodos visitados con MBR intersectante + salidas; peor caso `O(n)` |
| `begin()..end()` | `O(n)` en orden de inserción |
| División cuadrática | `O(m)` por nodo desbordado, con `m = maxEntries` |

---

## Compilación y ejecución

Requiere **C++23** y `g++` (ver `Makefile`). El ejecutable corre *todas*
las demos de `main.cpp` en secuencia, incluidas `DemoBPlusTree()`,
`DemoGraph()` y `DemoRTree()` (`Demos.cpp`).

```bash
make        # compila ./main
make run    # compila y ejecuta todas las demos
make clean  # elimina ./main
```

Para probar solo una estructura basta instanciar su alias como en los
ejemplos de arriba y compilar un `main` propio que incluya el header
correspondiente (`containers/bplus_tree.h`, `containers/graph.h` o
`containers/rtree.h`).

## Archivos generados

| Archivo | Generado por | Contenido |
|---|---|---|
| `bplustree.txt` | `DemoBPlusTree` | Serialización del B+ Tree (`BPlusTree <order> <unique> <n>` + líneas `E`) |
| `graph.txt` | `DemoGraph` | Serialización del grafo de Rumania (vértices `V`, aristas `U`/`D`) |
| `graph.vtk` / `graph.vtp` | `DemoGraph` | Grafo para ParaView, con el camino A\* resaltado, etiquetas, grados y pesos |
| `rtree.txt` | `DemoRTree` | Serialización del R Tree (parcelas con su MBR) |
| `rtree.vtk` | `DemoRTree` | MBR internas y entradas del R Tree para ParaView |

## Fuentes

- `containers/bplus_tree.h` — `BPlusTreeNode`, `BPlusTreePage`, `BPlusTreeIterator`, `BaseBPlusTree`, `print_bplus_tree()`
- `containers/graph.h` — `GraphVertexNode`, `GraphEdge`, `GraphPath`, `BaseGraph`
- `containers/rtree.h` — `RTreeRect`, `RTreeEntryNode`, `RTreeBranch`, `BaseRTree`
- `containers/GeneralContainer.h`, `containers/ContainerCore.h`, `containers/GeneralNode.h` — base común y tipos (`TX`, `TXX`, `TD`, `TS`, … en `types.h`)
- `Demos.cpp` — `DemoBPlusTree()`, `DemoGraph()`, `DemoRTree()`
