/**
 * @file explorer.cpp
 * @ingroup demos
 * @brief Estudio interactivo de pantalla completa (`./main --explorar`): Árbol B+, grafo con A*, R-Tree y archivos.
 *
 * Se maneja con el teclado: ←/→ o 1-4 cambian de módulo, ↑/↓ eligen una acción, Enter la ejecuta,
 * PgUp/PgDn desplazan la vista y q sale. Cada operación muestra su resultado, su tiempo y resalta
 * lo que tocó en la estructura.
 */

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <cmath>
#include <termios.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include "containers/vector.h"
#include "containers/hash_table.h"
#include "containers/lists/linked_list.h"
#include "containers/trees/b_plus_tree.h"
#include "containers/graphs/graph.h"
#include "containers/trees/r_tree.h"
#include "demos.h"

using namespace std;

namespace {

using Lines = Vector<VectorAscTraits<string>>;

const string kReset  = "\033[0m";
const string kBold   = "\033[1m";
const string kDim    = "\033[2m";
const string kTeal   = "\033[38;2;0;150;136m";    // Árbol B+
const string kPink   = "\033[38;2;216;27;96m";    // Grafo
const string kIndigo = "\033[38;2;92;107;192m";   // R-Tree
const string kAmber  = "\033[38;2;255;179;0m";    // Archivos
const string kOrange = "\033[38;2;255;112;67m";   // lo que tocó la última operación
const string kRed    = "\033[38;2;229;57;53m";
const string kGreen  = "\033[38;2;102;187;106m";
const string kGray   = "\033[38;2;140;140;140m";

/** @brief Corta `text` a `width` columnas (sin contar los códigos ANSI) y rellena con espacios. */
string Fit(const string& text, size_t width) {
    string out;
    size_t used = 0, i = 0;
    while (i < text.size() && used < width) {
        if (text[i] == '\033') {
            size_t j = i + 1;
            if (j < text.size() && text[j] == '[') {
                ++j;
                while (j < text.size() && (text[j] < '@' || text[j] > '~')) ++j;
            }
            j = j < text.size() ? j + 1 : text.size();
            out.append(text, i, j - i);
            i = j;
            continue;
        }
        unsigned char c = static_cast<unsigned char>(text[i]);
        size_t len = (c & 0x80) == 0 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4;
        out.append(text, i, len);
        i += len;
        ++used;
    }
    return out + kReset + string(width - used, ' ');
}

/** @brief Repite `piece` `n` veces (sirve para los trazos UTF-8 de los bordes). */
string Repeat(const string& piece, size_t n) {
    string out;
    for (size_t i = 0; i < n; ++i) out += piece;
    return out;
}

/** @brief Separa `text` en líneas. */
Lines SplitLines(const string& text) {
    Lines lines;
    istringstream in(text);
    string line;
    for (size_t i = 0; getline(in, line); ++i) lines.push_back(line, i);
    return lines;
}

/** @brief Quita espacios a ambos lados. */
string Trim(const string& text) {
    size_t from = text.find_first_not_of(" \t");
    if (from == string::npos) return "";
    return text.substr(from, text.find_last_not_of(" \t") - from + 1);
}

/** @brief Elementos como texto en orden: compara dos contenedores sin importar su orden interno. */
template <typename Container>
string SortedItems(const Container& container) {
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

/** @brief Teclas que entiende el estudio. */
enum class Key { None, Up, Down, Left, Right, Enter, Escape, Backspace, PageUp, PageDown, Quit, Char };

/** @brief Pone la terminal en modo crudo y pantalla alterna; el destructor la deja como estaba. */
class Terminal {
    termios m_old{};
    bool    m_active = false;
public:
    Terminal() {
        if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) return;
        tcgetattr(STDIN_FILENO, &m_old);
        termios raw = m_old;
        raw.c_lflag &= ~(ICANON | ECHO | ISIG | IEXTEN);
        raw.c_iflag &= ~(IXON | ICRNL);
        raw.c_cc[VMIN]  = 0;
        raw.c_cc[VTIME] = 2;   // espera hasta 0.2 s: así se redibuja si cambia el tamaño
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
        cout << "\033[?1049h\033[?25l" << flush;
        m_active = true;
    }
    ~Terminal() {
        if (!m_active) return;
        cout << kReset << "\033[2J\033[?25h\033[?1049l" << flush;
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &m_old);
    }
    bool active() const { return m_active; }

    /** @brief Filas y columnas de la terminal. */
    void size(size_t& rows, size_t& cols) const {
        winsize ws{};
        if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0) {
            rows = ws.ws_row;
            cols = ws.ws_col;
        } else {
            rows = 30;
            cols = 100;
        }
    }

    /** @brief Lee una tecla; `None` si no se presionó nada en 0.2 s. */
    Key read(char& ch) const {
        char c = 0;
        if (::read(STDIN_FILENO, &c, 1) != 1) return Key::None;
        if (c == '\r' || c == '\n') return Key::Enter;
        if (c == 127 || c == 8) return Key::Backspace;
        if (c == 3) return Key::Quit;   // Ctrl+C
        if (c != '\033') {
            ch = c;
            return Key::Char;
        }
        char a = 0, b = 0, t = 0;
        if (::read(STDIN_FILENO, &a, 1) != 1 || ::read(STDIN_FILENO, &b, 1) != 1) return Key::Escape;
        if (a != '[' && a != 'O') return Key::None;
        if (b == 'A') return Key::Up;
        if (b == 'B') return Key::Down;
        if (b == 'C') return Key::Right;
        if (b == 'D') return Key::Left;
        if ((b == '5' || b == '6') && ::read(STDIN_FILENO, &t, 1) == 1 && t == '~')
            return b == '5' ? Key::PageUp : Key::PageDown;
        return Key::None;
    }
};

/** @brief Arma un cuadro en memoria con posiciones absolutas y lo escribe de una vez (sin parpadeo). */
class Screen {
    ostringstream m_out;
public:
    Screen() { m_out << "\033[H"; }
    void text(size_t row, size_t col, size_t width, const string& s) {
        m_out << "\033[" << row << ";" << col << "H" << Fit(s, width);
    }
    void box(size_t row, size_t col, size_t height, size_t width, const string& title, const string& color) {
        size_t titleWidth = visible_length(title);
        string top = "┌─ " + kBold + title + kReset + color + " " + Repeat("─", width > titleWidth + 5 ? width - titleWidth - 5 : 0) + "┐";
        text(row, col, width, color + top);
        for (size_t r = 1; r + 1 < height; ++r) {
            m_out << "\033[" << row + r << ";" << col << "H" << color << "│" << kReset;
            m_out << "\033[" << row + r << ";" << col + width - 1 << "H" << color << "│" << kReset;
        }
        text(row + height - 1, col, width, color + "└" + Repeat("─", width - 2) + "┘");
    }
    string str() const { return m_out.str(); }
};

/** @brief Una acción del menú: su nombre y lo que pide escribir (vacío = nada). */
struct Action {
    const char* name;
    const char* prompt;
};

/** @brief Un módulo del estudio: sus acciones, su vista y sus métricas. */
class Module {
public:
    virtual ~Module() = default;
    virtual string title() const = 0;
    virtual string color() const = 0;
    virtual size_t count() const = 0;
    virtual Action action(size_t i) const = 0;
    /** @brief Ejecuta la acción `i`; devuelve el resultado en una línea. @throws std::runtime_error si falla. */
    virtual string run(size_t i, const string& input) = 0;
    virtual string view(size_t width) const = 0;
    virtual string metrics() const = 0;
};

const Action kBPlusActions[] = {
    {"Insertar", "Clave a insertar"},        {"Eliminar", "Clave a eliminar"},
    {"Buscar", "Clave a buscar"},            {"Rango", "Desde y hasta (ej. 25 60)"},
    {"Guardar", ""},                         {"Cargar lo guardado", ""},
    {"Cargar registros", "Archivo con lineas valor,ref"}, {"Reiniciar", ""}};

class BPlusModule : public Module {
public:
    using Tree = BPlusTree<BPlusTreeAscTraits<TX>>;
private:
    Tree   m_tree{4};
    string m_marked;   // claves de la última operación, entre espacios: " 25 30 "
    string m_summary;
    string m_file = "output/estudio_bplus.txt";

    void seed() {
        m_tree.clear();
        TX keys[] = {10, 20, 30, 40, 50, 60, 70, 80, 25, 35};
        for (TX k : keys) m_tree.push_back(k, k * 10);
    }
    /** @brief Pinta los números marcados del texto. */
    string highlight(const string& line) const {
        string out;
        size_t i = 0;
        while (i < line.size()) {
            if (!isdigit(static_cast<unsigned char>(line[i]))) {
                out += line[i++];
                continue;
            }
            size_t j = i;
            while (j < line.size() && isdigit(static_cast<unsigned char>(line[j]))) ++j;
            string number = line.substr(i, j - i);
            if (m_marked.find(" " + number + " ") != string::npos) out += kOrange + kBold + number + kReset;
            else out += number;
            i = j;
        }
        return out;
    }
public:
    BPlusModule() { seed(); }
    Tree& tree() { return m_tree; }
    string title() const override { return "Arbol B+"; }
    string color() const override { return kTeal; }
    size_t count() const override { return sizeof(kBPlusActions) / sizeof(Action); }
    Action action(size_t i) const override { return kBPlusActions[i]; }

    string run(size_t i, const string& input) override {
        istringstream in(input);
        TX a = 0, b = 0;
        m_marked.clear();
        m_summary.clear();
        if (i <= 2 && !(in >> a)) return "escribe un numero";
        if (i == 0) {
            m_tree.push_back(a, a * 10);
            m_marked = " " + to_string(a) + " ";
            return "insertado " + to_string(a) + " (ref " + to_string(a * 10) + ")";
        }
        if (i == 1) return (m_tree.remove(a) ? "eliminado " : "no existe ") + to_string(a);
        if (i == 2) {
            Ref ref = 0;
            if (!m_tree.find(a, ref)) return to_string(a) + " no existe";
            m_marked = " " + to_string(a) + " ";
            return to_string(a) + " encontrado, ref " + to_string(ref);
        }
        if (i == 3) {
            if (!(in >> a >> b)) return "escribe dos numeros: desde hasta";
            string keys = " ";
            size_t n = m_tree.range(a, b, [&](const auto& node) { keys += to_string(node.getValue()) + " "; });
            m_marked = keys;
            m_summary = "range(" + to_string(a) + ", " + to_string(b) + "):" + keys + "-> " + to_string(n) + " claves";
            return "range: " + to_string(n) + " claves, un descenso y luego next() por las hojas";
        }
        if (i == 4) { m_tree.save(m_file); return "guardado en " + m_file; }
        if (i == 5) { m_tree.load(m_file); return "cargado desde " + m_file; }
        if (i == 6) return to_string(m_tree.loadRecords(Trim(input))) + " registros cargados desde " + Trim(input);
        seed();
        return "arbol reiniciado con las 10 claves de la demo";
    }

    string view(size_t) const override {
        ostringstream os;
        m_tree.print_tree(os);
        Lines lines = SplitLines(os.str());
        string out;
        for (size_t i = 0; i < lines.size(); ++i) out += highlight(lines[i].getValue()) + "\n";
        if (!m_summary.empty()) out += "\n" + kOrange + m_summary + kReset + "\n";
        out += "\n" + kGray + "Las claves de arriba son copias (separadores); los datos estan en las hojas." + kReset;
        return out;
    }
    string metrics() const override {
        return "Claves     " + to_string(m_tree.size()) + "\nAltura     " + to_string(m_tree.height()) +
               "\nOrden      4\nArchivo    " + (filesystem::exists(m_file) ? kGreen + "guardado" : kGray + "sin guardar");
    }
};

/** @brief Posición en km de una ciudad, para la heurística en línea recta. */
struct Point {
    double x, y;
};

const Action kGraphActions[] = {
    {"Camino Dijkstra vs A*", "Origen y destino (ej. Lima Puno)"},
    {"Agregar arista", "Origen destino km (ej. Puno \"San Martin\" 1500)"},
    {"Agregar ciudad", "Nombre de la ciudad"},
    {"Recorrido BFS", "Ciudad inicial"}, {"Recorrido DFS", "Ciudad inicial"},
    {"Guardar", ""}, {"Cargar lo guardado", ""}, {"Reiniciar", ""}};

class GraphModule : public Module {
public:
    using G = Graph<GraphTraits<string, TX>>;
private:
    G      m_graph;
    HashTable<HashTableTraits<string, Point>> m_pos;
    Lines  m_path;
    TX     m_cost = 0;
    size_t m_dijkstra = 0, m_astar = 0;
    string m_traversal;
    string m_file = "output/estudio_grafo.txt";

    void seed() {
        m_graph.clear();
        m_graph.addEdge("Lima", "Ica", 300);
        m_graph.addEdge("Lima", "Huancayo", 310);
        m_graph.addEdge("Ica", "Arequipa", 700);
        m_graph.addEdge("Huancayo", "Cusco", 600);
        m_graph.addEdge("Arequipa", "Cusco", 500);
        m_graph.addEdge("Arequipa", "Puno", 290);
        m_graph.addEdge("Cusco", "Puno", 390);
        m_graph.addVertex("San Martin");
        m_path = Lines();
        m_dijkstra = m_astar = 0;
        m_traversal.clear();
    }
    bool onPath(const string& u, const string& v) const {
        for (size_t k = 0; k + 1 < m_path.size(); ++k) {
            const string& a = m_path[k].getValue();
            const string& b = m_path[k + 1].getValue();
            if ((a == u && b == v) || (a == v && b == u)) return true;
        }
        return false;
    }
    bool inPath(const string& v) const {
        for (size_t k = 0; k < m_path.size(); ++k)
            if (m_path[k].getValue() == v) return true;
        return false;
    }
    string bar(const string& name, size_t value, size_t max, const string& color) const {
        size_t len = max ? (value * 30 + max - 1) / max : 0;
        return name + color + Repeat("█", len) + kReset + " " + to_string(value) + " vertices";
    }
public:
    GraphModule() {
        m_pos["Lima"]       = Point{-77.04 * 108.6, -12.05 * 111};
        m_pos["Ica"]        = Point{-75.73 * 108.6, -14.07 * 111};
        m_pos["Huancayo"]   = Point{-75.21 * 108.6, -12.07 * 111};
        m_pos["Arequipa"]   = Point{-71.54 * 108.6, -16.41 * 111};
        m_pos["Cusco"]      = Point{-71.97 * 108.6, -13.53 * 111};
        m_pos["Puno"]       = Point{-70.02 * 108.6, -15.84 * 111};
        m_pos["San Martin"] = Point{-76.36 * 108.6,  -6.49 * 111};
        seed();
    }
    G& graph() { return m_graph; }
    string title() const override { return "Grafo y A*"; }
    string color() const override { return kPink; }
    size_t count() const override { return sizeof(kGraphActions) / sizeof(Action); }
    Action action(size_t i) const override { return kGraphActions[i]; }

    string run(size_t i, const string& input) override {
        istringstream in(input);
        string from, to;
        TX km = 0;
        if (i == 0) {
            if (!(in >> quoted(from) >> quoted(to))) return "escribe origen y destino";
            auto identity = [](const TX& e) { return e; };
            auto zero     = [](const string&, const string&) { return TX(0); };
            auto straight = [this](const string& a, const string& b) -> TX {
                Point p{0, 0}, q{0, 0};
                if (!m_pos.find(a, p) || !m_pos.find(b, q)) return 0;   // sin coordenadas: 0, sigue siendo admisible
                double dx = p.x - q.x, dy = p.y - q.y;
                return (TX)std::sqrt(dx * dx + dy * dy);
            };
            Lines dijkstraPath, astarPath;
            TX dijkstraCost = 0;
            m_dijkstra = m_astar = 0;
            bool found = m_graph.aStar(from, to, identity, zero, dijkstraPath, dijkstraCost, &m_dijkstra);
            m_graph.aStar(from, to, identity, straight, astarPath, m_cost, &m_astar);
            m_path = astarPath;
            if (!found) return "no hay camino de " + from + " a " + to;
            return "camino de " + to_string(m_path.size()) + " ciudades, costo " + to_string(m_cost) +
                   " (Dijkstra expandio " + to_string(m_dijkstra) + ", A* " + to_string(m_astar) + ")";
        }
        if (i == 1) {
            if (!(in >> quoted(from) >> quoted(to) >> km)) return "escribe origen destino km";
            m_graph.addEdge(from, to, km);
            return "arista " + from + " - " + to + " (" + to_string(km) + " km) agregada";
        }
        if (i == 2) {
            string name = Trim(input);
            if (name.empty()) return "escribe un nombre";
            return m_graph.addVertex(name) ? name + " agregada" : name + " ya existia";
        }
        if (i == 3 || i == 4) {
            from = Trim(input);
            string order;
            auto visit = [&](const string& v) { order += (order.empty() ? "" : " → ") + v; };
            bool ok = i == 3 ? m_graph.bfs(from, visit) : m_graph.dfs(from, visit);
            if (!ok) return from + " no existe";
            m_traversal = (i == 3 ? "BFS: " : "DFS: ") + order;
            return m_traversal;
        }
        if (i == 5) { m_graph.save(m_file); return "guardado en " + m_file; }
        if (i == 6) { m_graph.load(m_file); return "cargado desde " + m_file; }
        seed();
        return "grafo reiniciado";
    }

    string view(size_t) const override {
        string out;
        for (size_t i = 0; i < m_graph.size(); ++i) {
            const string& name = m_graph.vertex(i);
            out += (inPath(name) ? kOrange + kBold + name + kReset : kBold + name + kReset) + kGray + " → " + kReset;
            for (const auto& edge : m_graph.edgesOf(i)) {
                const string& to = m_graph.vertex((size_t)edge.getRef());
                string text = to + "(" + to_string(edge.getValue()) + ")";
                out += (onPath(name, to) ? kOrange + text + kReset : text) + " ";
            }
            out += "\n";
        }
        if (m_path.size() > 0) {
            out += "\n" + kOrange + kBold + "Camino: ";
            for (size_t k = 0; k < m_path.size(); ++k) out += (k ? " → " : "") + m_path[k].getValue();
            out += "  = " + to_string(m_cost) + " km" + kReset + "\n\nVertices expandidos (cuanto trabajo hizo cada uno):\n";
            size_t max = m_dijkstra > m_astar ? m_dijkstra : m_astar;
            out += bar("Dijkstra (h = 0)    ", m_dijkstra, max, kGray) + "\n";
            out += bar("A* (linea recta)    ", m_astar, max, kPink) + "\n";
        }
        if (!m_traversal.empty()) out += "\n" + m_traversal + "\n";
        return out;
    }
    string metrics() const override {
        return "Ciudades   " + to_string(m_graph.size()) + "\nAristas    " + to_string(m_graph.edges()) +
               "\nDijkstra   " + to_string(m_dijkstra) + " exp.\nA*         " + to_string(m_astar) + " exp.";
    }
};

const Action kRTreeActions[] = {
    {"Buscar zona", "x1 y1 x2 y2 (ej. 0 50 50 100)"}, {"Insertar lugar", "x y nombre (ej. 12 12 Mi Casa)"},
    {"Guardar", ""}, {"Cargar lo guardado", ""}, {"Reiniciar", ""}};

class RTreeModule : public Module {
public:
    using Tree = RTree<RTreeTraits<string, double>>;
    using Box  = Tree::Box;
private:
    Tree   m_tree{4};
    Box    m_zone{0, 0};
    bool   m_hasZone = false;
    string m_found;   // nombres encontrados entre '|'
    string m_file = "output/estudio_rtree.txt";

    void seed() {
        m_tree.clear();
        const char* names[] = {"Colegio", "Hospital", "Mercado", "Banco", "Comisaria", "Biblioteca", "Cine",
                               "Farmacia", "Grifo", "Panaderia", "Museo", "Plaza", "Iglesia", "Teatro", "Hotel"};
        double xy[][2] = {{10, 80}, {25, 70}, {40, 85}, {15, 55}, {70, 80}, {85, 90}, {60, 60},
                          {90, 65}, {20, 20}, {35, 30}, {75, 25}, {50, 75}, {55, 78}, {30, 50}, {80, 10}};
        for (size_t i = 0; i < 15; ++i) m_tree.insert(Box(xy[i][0], xy[i][1]), names[i]);
        m_tree.insert(Box(50, 5, 70, 20), "Estadio");
        m_tree.insert(Box(45, 35, 60, 50), "Parque");
        m_tree.insert(Box(5, 30, 18, 45), "Lago");
        m_tree.insert(Box(78, 40, 95, 55), "Universidad");
        m_tree.insert(Box(88, 5, 99, 30), "Aeropuerto");
        m_hasZone = false;
        m_found.clear();
    }
    bool found(const string& name) const { return m_found.find("|" + name + "|") != string::npos; }
public:
    RTreeModule() { seed(); }
    Tree& tree() { return m_tree; }
    string title() const override { return "R-Tree"; }
    string color() const override { return kIndigo; }
    size_t count() const override { return sizeof(kRTreeActions) / sizeof(Action); }
    Action action(size_t i) const override { return kRTreeActions[i]; }

    string run(size_t i, const string& input) override {
        istringstream in(input);
        double x1 = 0, y1 = 0, x2 = 0, y2 = 0;
        if (i == 0) {
            if (!(in >> x1 >> y1 >> x2 >> y2) || x1 > x2 || y1 > y2) return "escribe x1 y1 x2 y2 con x1 <= x2 e y1 <= y2";
            m_zone = Box(x1, y1, x2, y2);
            m_hasZone = true;
            m_found = "|";
            size_t n = 0;
            m_tree.search(m_zone, [&](const auto& entry) { m_found += entry.value + "|"; ++n; });
            return to_string(n) + " lugares en la zona (baja solo por las cajas que la tocan)";
        }
        if (i == 1) {
            string name;
            if (!(in >> x1 >> y1) || !getline(in, name) || Trim(name).empty()) return "escribe x y nombre";
            m_tree.insert(Box(x1, y1), Trim(name));
            m_found = "|" + Trim(name) + "|";
            m_hasZone = false;
            return Trim(name) + " insertado en (" + to_string((int)x1) + ", " + to_string((int)y1) + ")";
        }
        if (i == 2) { m_tree.save(m_file); return "guardado en " + m_file; }
        if (i == 3) { m_tree.load(m_file); return "cargado desde " + m_file; }
        seed();
        return "R-Tree reiniciado con los 20 lugares";
    }

    /** @brief Mapa de 0 a 100 en cada eje: letras = lugares, rojo = zona buscada, naranja = encontrados. */
    string map(size_t width) const {
        size_t cols = width < 62 ? width - 2 : 60, rows = cols * 2 / 5;
        string cells(rows * cols, ' '), kind(rows * cols, ' ');   // kind: z = zona, a = área, f = encontrado, p = punto
        auto cell = [&](double x, double y, size_t& r, size_t& c) {
            c = (size_t)(x * (cols - 1) / 100.0);
            r = (size_t)((100.0 - y) * (rows - 1) / 100.0);
        };
        auto rect = [&](const Box& b, char glyph, char k) {
            size_t r1, c1, r2, c2;
            cell(b.minX, b.maxY, r1, c1);
            cell(b.maxX, b.minY, r2, c2);
            for (size_t r = r1; r <= r2; ++r)
                for (size_t c = c1; c <= c2; ++c)
                    if (r == r1 || r == r2 || c == c1 || c == c2) {
                        cells[r * cols + c] = glyph;
                        kind[r * cols + c] = k;
                    }
        };
        for (const auto& node : m_tree) {
            const auto& e = node.getValue();
            if (e.box.area() > 0) rect(e.box, '.', found(e.value) ? 'f' : 'a');
        }
        if (m_hasZone) rect(m_zone, '+', 'z');
        for (const auto& node : m_tree) {
            const auto& e = node.getValue();
            size_t r, c;
            cell((e.box.minX + e.box.maxX) / 2, (e.box.minY + e.box.maxY) / 2, r, c);
            cells[r * cols + c] = e.value.empty() ? '?' : e.value[0];
            kind[r * cols + c] = found(e.value) ? 'f' : 'p';
        }
        string out = kGray + "┌" + Repeat("─", cols) + "┐  (100, 100)" + kReset + "\n";
        for (size_t r = 0; r < rows; ++r) {
            out += kGray + "│" + kReset;
            for (size_t c = 0; c < cols; ++c) {
                char k = kind[r * cols + c];
                string glyph(1, cells[r * cols + c]);
                if (k == 'f') out += kOrange + kBold + glyph + kReset;
                else if (k == 'z') out += kRed + glyph + kReset;
                else if (k == 'a') out += kGreen + glyph + kReset;
                else if (k == 'p') out += kIndigo + kBold + glyph + kReset;
                else out += glyph;
            }
            out += kGray + "│" + kReset + "\n";
        }
        out += kGray + "└" + Repeat("─", cols) + "┘" + kReset + "\n";
        out += kGray + "(0,0)  " + kIndigo + "A" + kGray + " inicial del lugar · " + kGreen + "..." + kGray + " con area · " +
               kRed + "+++" + kGray + " zona · " + kOrange + "naranja" + kGray + " encontrado" + kReset + "\n";
        return out;
    }

    string view(size_t width) const override {
        ostringstream os;
        m_tree.print_tree(os);
        string out = map(width) + "\n" + kBold + "Paginas (cada caja es el MBR de sus hijos):" + kReset + "\n";
        Lines lines = SplitLines(os.str());
        for (size_t i = 0; i < lines.size(); ++i) {
            string line = lines[i].getValue(), painted;
            istringstream words(line);
            size_t lead = line.find_first_not_of(" │├└─");
            painted = line.substr(0, lead == string::npos ? line.size() : lead);
            string word;
            while (words >> word) {
                if (word.find_first_of("│├└─") != string::npos) continue;
                painted += (found(word) ? kOrange + kBold + word + kReset : word) + " ";
            }
            out += painted + "\n";
        }
        return out;
    }
    string metrics() const override {
        size_t n = 0;
        for (size_t i = 0; i < m_found.size(); ++i) n += m_found[i] == '|';
        return "Lugares    " + to_string(m_tree.size()) + "\nAltura     " + to_string(m_tree.height()) +
               "\nM          4 (min 2)\nResaltados " + to_string(n ? n - 1 : 0);
    }
};

const Action kFileActions[] = {
    {"Verificar persistencia", ""}, {"Probar archivo corrupto", ""},
    {"Listar output/", ""}, {"Ver archivo", "Ruta del archivo"}};

class FilesModule : public Module {
    BPlusModule& m_bplus;
    GraphModule& m_graph;
    RTreeModule& m_rtree;
    string m_report;

    /** @brief Guarda `live`, lo lee en una copia nueva y compara. */
    template <typename Container>
    string roundTrip(const string& name, Container& live, const string& file) {
        live.save(file);
        Container copy;
        copy.load(file);
        ostringstream a, b;
        a << live;
        b << copy;
        bool same = a.str() == b.str();
        bool ok = same || SortedItems(live) == SortedItems(copy);
        string size = to_string(filesystem::file_size(file));
        return Fit(name, 14) + Fit(file, 30) + Fit(size + " bytes", 12) +
               (ok ? kGreen + (same ? "OK" : "OK (mismo contenido, otro orden)") : kRed + "FALLA") + kReset;
    }
    /** @brief Escribe un archivo cortado y comprueba que `load` falla sin tocar `live`. */
    template <typename Container>
    string corrupt(const string& name, Container& live, const string& text) {
        string file = "output/estudio_corrupto.txt";
        ofstream(file, ios::trunc) << text;
        ostringstream before, after;
        before << live;
        string error;
        try {
            live.load(file);
        } catch (const runtime_error& e) {
            error = e.what();
        }
        after << live;
        bool ok = !error.empty() && before.str() == after.str();
        return Fit(name, 14) + Fit("\"" + text + "\"", 34) + (ok ? kGreen + "rechazado, sin cambios" : kRed + "FALLA") + kReset;
    }
public:
    FilesModule(BPlusModule& b, GraphModule& g, RTreeModule& r) : m_bplus(b), m_graph(g), m_rtree(r) {}
    string title() const override { return "Archivos"; }
    string color() const override { return kAmber; }
    size_t count() const override { return sizeof(kFileActions) / sizeof(Action); }
    Action action(size_t i) const override { return kFileActions[i]; }

    string run(size_t i, const string& input) override {
        if (i == 0) {
            m_report = kBold + "Guardar y volver a leer las estructuras actuales (save -> load en una copia nueva)" + kReset + "\n\n" +
                       roundTrip("Arbol B+", m_bplus.tree(), "output/estudio_bplus.txt") + "\n" +
                       roundTrip("Grafo", m_graph.graph(), "output/estudio_grafo.txt") + "\n" +
                       roundTrip("R-Tree", m_rtree.tree(), "output/estudio_rtree.txt") + "\n\n" + kGray +
                       "save escribe en ruta.tmp y lo renombra al terminar: si algo falla, el archivo anterior queda intacto." + kReset;
            return "persistencia verificada en las 3 estructuras (los archivos quedaron guardados)";
        }
        if (i == 1) {
            m_report = kBold + "Leer archivos invalidos: el contenedor no debe cambiar" + kReset + "\n\n" +
                       corrupt("Arbol B+", m_bplus.tree(), "[(10,100),(20,2") + "\n" +
                       corrupt("Arbol B+", m_bplus.tree(), "[{10;100}]") + "\n" +
                       corrupt("Grafo", m_graph.graph(), "0 [(\"Lima\" [(300,9)],0)]") + "\n" +
                       corrupt("R-Tree", m_rtree.tree(), "[({9,9,1,1} \"Mal\",0)]") + "\n\n" + kGray +
                       "Se lee todo a un buffer y solo se publica si el formato es valido (lectura en dos fases)." + kReset;
            return "4 archivos invalidos probados";
        }
        if (i == 2) {
            m_report = kBold + "Archivos en output/" + kReset + "\n\n";
            if (filesystem::exists("output"))
                for (const auto& entry : filesystem::directory_iterator("output"))
                    if (entry.is_regular_file())
                        m_report += Fit(entry.path().filename().string(), 40) + to_string(entry.file_size()) + " bytes\n";
            return "archivos listados";
        }
        string path = Trim(input);
        ifstream file(path);
        if (!file) throw runtime_error("no se puede abrir " + path);
        m_report = kBold + path + kReset + "  (" + to_string(filesystem::file_size(path)) + " bytes)\n\n";
        string line;
        for (size_t n = 0; n < 40 && getline(file, line); ++n) m_report += line + "\n";
        return "mostrando " + path;
    }
    string view(size_t) const override {
        if (!m_report.empty()) return m_report;
        return kGray + "Elige una accion: verifica que las tres estructuras se guardan y se leen bien,\n"
                       "prueba archivos corruptos o mira el contenido de output/." + kReset;
    }
    string metrics() const override {
        size_t files = 0;
        if (filesystem::exists("output"))
            for (const auto& entry : filesystem::directory_iterator("output")) files += entry.is_regular_file();
        return "Archivos   " + to_string(files) + "\nCarpeta    output/";
    }
};

/** @brief Estado de la pantalla: módulo, acción elegida, desplazamiento, edición y registro. */
struct State {
    size_t tab = 0;
    size_t selected[4] = {0, 0, 0, 0};
    size_t scroll = 0;
    bool   editing = false;
    string input;
    string log[5];   // últimas 5 líneas, la más reciente al final
};

void AddLog(State& state, const string& line) {
    for (size_t i = 0; i + 1 < 5; ++i) state.log[i] = state.log[i + 1];
    state.log[4] = line;
}

string Draw(Module* modules[], const State& state, size_t rows, size_t cols) {
    Screen screen;
    if (rows < 26 || cols < 96) {
        screen.text(1, 1, cols, kBold + "Agranda la terminal (minimo 96 x 26; ahora " + to_string(cols) + " x " +
                                    to_string(rows) + "). q para salir." + kReset);
        for (size_t r = 2; r <= rows; ++r) screen.text(r, 1, cols, "");
        return "\033[2J" + screen.str();
    }
    Module& m = *modules[state.tab];
    string color = m.color();

    // Encabezado con las pestañas
    string tabs;
    for (size_t i = 0; i < 4; ++i) {
        string name = " " + to_string(i + 1) + " " + modules[i]->title() + " ";
        tabs += i == state.tab ? "\033[7m" + modules[i]->color() + kBold + name + kReset + " " : kGray + name + kReset + " ";
    }
    screen.box(1, 1, 3, cols, "AEDAv · Estudio de estructuras", color);
    screen.text(2, 2, cols - 2, " " + tabs + kGray + "   C++23 · Arbol B+ · Grafo con A* · R-Tree · VTK" + kReset);

    size_t left = 34, viewTop = 4, logHeight = 7, viewHeight = rows - viewTop - logHeight;

    // Acciones
    size_t actionsHeight = m.count() + 2;
    screen.box(viewTop, 1, actionsHeight, left, "Acciones", color);
    for (size_t i = 0; i < m.count(); ++i) {
        bool sel = i == state.selected[state.tab];
        string text = sel ? color + kBold + "▶ " + m.action(i).name + kReset : "  " + string(m.action(i).name);
        if (m.action(i).prompt[0] != '\0') text += kGray + " …" + kReset;
        screen.text(viewTop + 1 + i, 2, left - 2, " " + text);
    }
    // Métricas
    size_t metricsTop = viewTop + actionsHeight, metricsHeight = viewHeight - actionsHeight;
    screen.box(metricsTop, 1, metricsHeight, left, "Metricas", color);
    Lines metrics = SplitLines(m.metrics());
    for (size_t r = 1; r + 1 < metricsHeight; ++r)
        screen.text(metricsTop + r, 2, left - 2, " " + (r - 1 < metrics.size() ? metrics[r - 1].getValue() : string()));

    // Vista de la estructura, con desplazamiento
    size_t viewWidth = cols - left;
    Lines lines = SplitLines(m.view(viewWidth - 4));
    size_t visible = viewHeight - 2;
    size_t maxScroll = lines.size() > visible ? lines.size() - visible : 0;
    size_t scroll = state.scroll < maxScroll ? state.scroll : maxScroll;
    string where = lines.size() > visible ? "  lineas " + to_string(scroll + 1) + "-" + to_string(scroll + visible) +
                                                " de " + to_string(lines.size()) + " (PgUp/PgDn)" : "";
    screen.box(viewTop, left + 1, viewHeight, viewWidth, m.title() + where, color);
    for (size_t r = 0; r < visible; ++r)
        screen.text(viewTop + 1 + r, left + 2, viewWidth - 2, " " + (scroll + r < lines.size() ? lines[scroll + r].getValue() : string()));

    // Registro de resultados
    size_t logTop = viewTop + viewHeight;
    screen.box(logTop, 1, logHeight, cols, "Resultado", color);
    for (size_t i = 0; i < 5; ++i) screen.text(logTop + 1 + i, 2, cols - 2, " " + state.log[i]);

    // Pie: ayuda o línea de entrada
    if (state.editing)
        screen.text(rows, 1, cols, color + kBold + "› " + m.action(state.selected[state.tab]).prompt + ": " + kReset +
                                       state.input + "█" + kGray + "    Enter aceptar · Esc cancelar" + kReset);
    else
        screen.text(rows, 1, cols, kGray + " ←/→ o 1-4 modulo · ↑/↓ accion · Enter ejecutar · PgUp/PgDn desplazar · q salir" + kReset);
    return screen.str();
}

/** @brief Ejecuta la acción elegida, mide su tiempo y lo anota en el registro. */
void RunAction(Module& m, State& state, const string& input) {
    size_t i = state.selected[state.tab];
    string head = m.color() + kBold + "[" + m.title() + "] " + kReset + m.action(i).name +
                  (input.empty() ? "" : " " + kGray + input + kReset) + " → ";
    auto start = chrono::steady_clock::now();
    try {
        string result = m.run(i, input);
        auto us = chrono::duration_cast<chrono::microseconds>(chrono::steady_clock::now() - start).count();
        AddLog(state, head + result + kGray + "  (" + to_string(us) + " µs)" + kReset);
    } catch (const exception& e) {
        AddLog(state, head + kRed + "error: " + e.what() + kReset);
    }
    state.scroll = 0;
}

} // namespace

void Explorer() {
    Terminal term;
    if (!term.active()) {
        cout << "El explorador necesita una terminal interactiva: ejecutalo con ./main --explorar desde la terminal.\n";
        return;
    }
    filesystem::create_directories("output");
    BPlusModule bplus;
    GraphModule graph;
    RTreeModule rtree;
    FilesModule files(bplus, graph, rtree);
    Module* modules[] = {&bplus, &graph, &rtree, &files};
    State state;
    AddLog(state, kGray + "Bienvenido. Elige una accion con ↑/↓ y presiona Enter; cambia de modulo con ←/→." + kReset);

    size_t lastRows = 0, lastCols = 0;
    bool dirty = true;
    while (true) {
        size_t rows, cols;
        term.size(rows, cols);
        if (rows != lastRows || cols != lastCols) {
            cout << "\033[2J";
            dirty = true;
            lastRows = rows;
            lastCols = cols;
        }
        if (dirty) {
            cout << Draw(modules, state, rows, cols) << flush;
            dirty = false;
        }
        char ch = 0;
        Key key = term.read(ch);
        if (key == Key::None) continue;
        dirty = true;
        Module& m = *modules[state.tab];
        size_t& sel = state.selected[state.tab];

        if (state.editing) {
            if (key == Key::Enter) {
                state.editing = false;
                RunAction(m, state, state.input);
            } else if (key == Key::Escape || key == Key::Quit) {
                state.editing = false;
            } else if (key == Key::Backspace && !state.input.empty()) {
                while (!state.input.empty() && (state.input.back() & 0xC0) == 0x80) state.input.pop_back();
                if (!state.input.empty()) state.input.pop_back();
            } else if (key == Key::Char && (unsigned char)ch >= 32) {
                state.input += ch;
            }
            continue;
        }
        if (key == Key::Quit || (key == Key::Char && (ch == 'q' || ch == 'Q'))) break;
        if (key == Key::Char && ch >= '1' && ch <= '4') { state.tab = (size_t)(ch - '1'); state.scroll = 0; }
        else if (key == Key::Right) { state.tab = (state.tab + 1) % 4; state.scroll = 0; }
        else if (key == Key::Left) { state.tab = (state.tab + 3) % 4; state.scroll = 0; }
        else if (key == Key::Up) sel = sel ? sel - 1 : m.count() - 1;
        else if (key == Key::Down) sel = (sel + 1) % m.count();
        else if (key == Key::PageDown) state.scroll += 5;
        else if (key == Key::PageUp) state.scroll = state.scroll > 5 ? state.scroll - 5 : 0;
        else if (key == Key::Enter) {
            if (m.action(sel).prompt[0] == '\0') RunAction(m, state, "");
            else { state.editing = true; state.input.clear(); }
        }
    }
}
