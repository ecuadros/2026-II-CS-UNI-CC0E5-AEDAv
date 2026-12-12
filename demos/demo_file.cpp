/**
 * @file demo_file.cpp
 * @ingroup demos
 * @brief Persistencia del Árbol B+, el Grafo y el R-Tree (2D y 3D): guardar, leer, archivos corruptos y registros.
 *
 * Cada estructura pasa por las mismas pruebas:
 *  1. `save` → `load` en una estructura nueva: deben quedar los mismos datos.
 *  2. Archivo corrupto: `>>` falla y la estructura no cambia.
 *  3. Archivo que no existe: `load` devuelve `false` con el motivo (sin excepciones).
 * Además, el B+ prueba la escritura atómica y los registros escritos a mano, y el R-Tree `saveRecords`.
 */

#include "demo_utils.h"

/** @brief Pruebas que pasaron y pruebas hechas. */
struct Score {
    size_t ok = 0;      ///< Pruebas que pasaron.
    size_t total = 0;   ///< Pruebas hechas.
    void add(bool passed) { ok += passed; ++total; }   ///< Registra una prueba.
};

// Etiqueta verde OK o roja FALLA
static string Verdict(bool ok) {
    return ok ? styled(" OK    ").pure_black().bg_bright_green().str() : styled(" FALLA ").pure_black().bg_bright_red().str();
}

static void Section(const string& title) {
    cout << "\n" << styled(" " + title + " ").pure_black().bg_bright_cyan() << "\n";
}

static string PathOf(const string& filename) {
    init_directories();
    return (OUTPUT_DIR_PATH / filename).string();
}

// El texto en una sola línea: los saltos se muestran como \n
static string OneLine(const string& text) {
    string out;
    for (char c : text) out += c == '\n' ? string("\\n") : c == '\r' ? string("\\r") : string(1, c);
    return out;
}

static void WriteText(const string& path, const string& text) {
    ofstream(path, ios::trunc) << text;
}

/** @brief Elementos como texto, ordenados: compara sin importar el orden (el R-Tree reparte distinto). */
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

/** @brief El contenedor tal como lo escribe `<<`. */
template <typename Container>
string Text(const Container& container) {
    ostringstream os;
    os << container;
    return os.str();
}

/** @brief `save` → `load` en una estructura nueva: deben quedar los mismos datos. */
template <typename Container>
bool TestSaveLoad(const Container& container, const string& filename) {
    string path = PathOf(filename), why;
    Container loaded;
    if (!container.save(path, &why) || !loaded.load(path, &why)) {
        cout << Verdict(false) << " save -> load  " << path << ": " << why << "\n";
        return false;
    }
    bool same = Text(container) == Text(loaded);
    bool ok   = same || SortedText(container) == SortedText(loaded);
    error_code error;
    cout << Verdict(ok) << " save -> load  " << path << " (" << filesystem::file_size(path, error) << " bytes)"
         << (ok && !same ? "  mismo contenido, otro orden" : "") << "\n"
         << "        leido: " << Text(loaded) << "\n";
    return ok;
}

/** @brief Texto inválido: el stream falla y la estructura queda igual. */
template <typename Container>
bool TestCorrupt(Container& container, const string& what, const string& text) {
    string before = Text(container);
    istringstream bad(text);
    bad >> container;
    bool ok = bad.fail() && Text(container) == before;
    cout << Verdict(ok) << " corrupto (" << what << "): " << quoted(text) << "\n";
    return ok;
}

/** @brief `load` de un archivo que no existe: debe devolver `false` con un motivo claro. */
template <typename Container>
bool TestMissingFile(Container& container) {
    string why;
    bool ok = !container.load("no_existe.txt", &why) && !why.empty();
    cout << Verdict(ok) << " archivo inexistente: " << why << "\n";
    return ok;
}

/** @brief `save` sobre una carpeta: debe fallar sin borrar el destino ni dejar el temporal. */
template <typename Container>
bool TestAtomicSave(const Container& container) {
    string dir = PathOf("es_carpeta"), why;
    error_code error;
    filesystem::create_directories(dir, error);
    bool failed = !container.save(dir, &why) && !why.empty();
    bool ok = failed && filesystem::is_directory(dir, error) && !filesystem::exists(dir + ".tmp", error);
    cout << Verdict(ok) << " save atomico: si falla, el destino queda intacto y no queda .tmp\n";
    return ok;
}

/** @brief Carga un archivo de registros y lo compara con `expected`. */
template <typename Container>
bool TestRecords(const Container& expected, const string& path) {
    Container loaded;
    size_t count = 0;
    string why;
    bool ok = loaded.loadRecords(path, &count, &why) && SortedText(loaded) == SortedText(expected);
    cout << Verdict(ok) << " registros: " << count << " leidos de " << path << (why.empty() ? "" : ": " + why) << "\n";
    return ok;
}

/** @brief Un archivo de registros inválido devuelve `false` con la línea y no toca la estructura. */
template <typename Container>
bool TestBadRecords(Container& container, const string& text) {
    string path = PathOf("registros_malos.txt"), before = Text(container), why;
    WriteText(path, text);
    bool ok = !container.loadRecords(path, nullptr, &why) && !why.empty() && Text(container) == before;
    cout << Verdict(ok) << " registro invalido \"" << OneLine(text) << "\": " << why << "\n";
    return ok;
}

static void FileBPlusTree(Score& score) {
    Section("Arbol B+");
    BPlusTree<BPlusTreeAscTraits<TX>> tree(3);
    TX keys[] = {10, 20, 30, 40, 50, 60, 25};
    for (TX k : keys) tree.push_back(k, k * 10);

    score.add(TestSaveLoad(tree, "file_bplus.txt"));
    score.add(TestCorrupt(tree, "cortado", "[(1,1),(2,2),(3"));
    score.add(TestCorrupt(tree, "';' en vez de ','", "[(1,1);(2,2)]"));
    score.add(TestMissingFile(tree));
    score.add(TestAtomicSave(tree));

    // Archivo escrito a mano: comentario, línea vacía, espacios y fin de línea de Windows
    string path = PathOf("registros_bplus.txt");
    WriteText(path, "# valor,ref\n30,3\n10,1\n\n   20 , 2   \r\n");
    BPlusTree<BPlusTreeAscTraits<TX>> expected(3);
    InsertElements(expected, {{10, 1}, {20, 2}, {30, 3}});
    score.add(TestRecords(expected, path));
    score.add(TestBadRecords(tree, "30,3\nxx,5\n"));
}

static void FileGraph(Score& score) {
    Section("Grafo");
    Graph<GraphTraits<string, TX, int>> peru;
    peru.addEdge("Lima", "Ica", 300);
    peru.addEdge("Ica", "Arequipa", 700);
    peru.addVertex("San Martin");
    peru.place("Lima", 0, 5);   // la posición también se guarda (la usa A*)
    peru.place("Ica", 1, 3);

    score.add(TestSaveLoad(peru, "file_graph.txt"));
    score.add(TestCorrupt(peru, "arista a un vertice que no existe", "0 [(\"Lima\" [(300,7)],0)]"));
    score.add(TestCorrupt(peru, "peso negativo", "0 [(\"A\" [(-5,1)],0),(\"B\" [(-5,0)],1)]"));
    score.add(TestCorrupt(peru, "posicion mal escrita", "0 [(\"Lima\" @(1;2) [],0)]"));
    score.add(TestMissingFile(peru));
}

static void FileRTree(Score& score) {
    Section("R-Tree");
    RTree<RTreeTraits<string, double>> rtree(4);
    InsertMapPlaces(rtree);

    score.add(TestSaveLoad(rtree, "file_rtree.txt"));
    score.add(TestCorrupt(rtree, "cortado", "[({1,1,1,1} \"Casa\",0),({2,2"));
    score.add(TestCorrupt(rtree, "caja con min > max", "[({9,9,1,1} \"Mal\",0)]"));
    score.add(TestMissingFile(rtree));

    // Una línea {caja} "lugar",ref por entrada
    string path = PathOf("registros_rtree.txt"), why;
    bool saved = rtree.saveRecords(path, &why);
    if (!saved) cout << Verdict(false) << " saveRecords: " << why << "\n";
    score.add(saved && TestRecords(rtree, path));
    score.add(TestBadRecords(rtree, "{1,1,1,1} \"Casa\",0\n{2,2} \"Mal\"\n"));
}

static void FileRTree3D(Score& score) {
    Section("R-Tree 3D (cubos)");
    using Tree = RTree<RTreeTraits<string, double, 3>>;
    using Cube = Tree::Box;
    Tree cubes(4);
    for (size_t f = 0; f < 5; ++f)   // un edificio de 5 pisos y otro de 3: cada piso es un cubo
        cubes.insert(Cube(0, 0, 4.0 * f, 10, 10, 4.0 * f + 3), "A" + to_string(f));
    for (size_t f = 0; f < 3; ++f)
        cubes.insert(Cube(30, 10, 4.0 * f, 40, 20, 4.0 * f + 3), "B" + to_string(f));

    score.add(TestSaveLoad(cubes, "file_rtree_3d.txt"));   // cada caja se guarda como {x1,y1,z1,x2,y2,z2}
    score.add(TestCorrupt(cubes, "cubo con z1 > z2", "[({0,0,9,1,1,1} \"Mal\",0)]"));
    score.add(TestCorrupt(cubes, "caja 2D en un arbol 3D", "[({0,0,1,1} \"Mal\",0)]"));
}

void DemoFile() {
    cout << styled(" █ Persistencia: Arbol B+, Grafo y R-Tree (2D y 3D) ").pure_black().bg_bright_yellow() << "\n";
    Score score;
    FileBPlusTree(score);
    FileGraph(score);
    FileRTree(score);
    FileRTree3D(score);
    cout << "\n" << score.ok << " de " << score.total << " pruebas de persistencia OK\n";
}
