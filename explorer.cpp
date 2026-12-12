/**
 * @file explorer.cpp
 * @ingroup demos
 * @brief Estudio interactivo de pantalla completa (`make explorar`): Árbol B+, grafo con A*, R-Tree y archivos.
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
#include "demos/demos.h"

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
const string kBlue   = "\033[38;2;66;135;245m";    // R-Tree: MBR de las hojas
const string kPurple = "\033[38;2;171;71;188m";    // R-Tree: MBR de niveles altos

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

/** @brief Resultado de una operación de archivo: `ok` si salió bien, o `error: why` en rojo. */
string Outcome(bool done, const string& ok, const string& why) {
    return done ? ok : kRed + "error: " + why + kReset;
}

/** @brief `true` si `path` existe; sin excepciones (un error del sistema cuenta como "no existe"). */
bool Exists(const string& path) {
    error_code error;
    return filesystem::exists(path, error);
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
enum class Key { None, Up, Down, Left, Right, Enter, Escape, Backspace, PageUp, PageDown, F5, Quit, Char };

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
        char u = 0;
        if (b == '1' && ::read(STDIN_FILENO, &t, 1) == 1 && t == '5' && ::read(STDIN_FILENO, &u, 1) == 1 && u == '~')
            return Key::F5;    // ESC [ 1 5 ~ (xterm, VS Code)
        if (b == '[' && ::read(STDIN_FILENO, &t, 1) == 1 && t == 'E')
            return Key::F5;    // ESC [ [ E (consola de Linux)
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
    /** @brief Ejecuta la acción `i`; devuelve el resultado en una línea (los errores van en rojo, sin excepciones). */
    virtual string run(size_t i, const string& input) = 0;
    virtual string view(size_t width) const = 0;
    virtual string metrics() const = 0;
    /** @brief Invariantes de la estructura, verificados en cada redibujo: una línea ✓/✗ por regla. */
    virtual string invariants() const { return ""; }
};

/** @brief Lienzo de caracteres con un "tipo" por celda; al imprimir, el tipo decide el trazo y el color. */
struct Grid {
    size_t rows, cols;
    string cells, kind;
    Grid(size_t r, size_t c) : rows(r), cols(c), cells(r * c, ' '), kind(r * c, ' ') {}
    void put(size_t r, size_t c, char glyph, char k) {
        if (r >= rows || c >= cols) return;
        cells[r * cols + c] = glyph;
        kind[r * cols + c] = k;
    }
    char at(size_t r, size_t c) const { return r < rows && c < cols ? cells[r * cols + c] : ' '; }
    void text(size_t r, size_t c, const string& s, char k) {
        for (size_t i = 0; i < s.size(); ++i) put(r, c + i, s[i], k);
    }
};

/** @brief Junta las reglas verificadas: `error` vacío = se cumple (✓); si no, ✗ y el motivo debajo. */
struct Checks {
    string out;
    void add(const string& rule, const string& error) {
        if (error.empty()) out += kGreen + "✓ " + kReset + rule + "\n";
        else out += kRed + kBold + "✗ " + rule + kReset + "\n" + kRed + "  " + error + kReset + "\n";
    }
};

/** @brief Guarda solo el primer error de cada regla (el resto sería ruido). */
void FirstError(string& slot, const string& message) {
    if (slot.empty()) slot = message;
}

const Action kBPlusActions[] = {
    {"Insertar", "Clave a insertar"},        {"Eliminar", "Clave a eliminar"},
    {"Buscar", "Clave a buscar"},            {"Rango", "Desde y hasta (ej. 25 60)"},
    {"Guardar", ""},                         {"Cargar lo guardado", ""},
    {"Cargar registros", "Archivo con lineas valor,ref"}, {"Cambiar vista (arbol/texto)", ""}, {"Reiniciar", ""}};

/** @brief Módulo 1: Árbol B+ (insertar, borrar, buscar, rango, guardar y cargar) con sus invariantes. */
class BPlusModule : public Module {
public:
    using Tree = BPlusTree<BPlusTreeAscTraits<TX>>;
    using Page = Tree::Page;
private:
    static constexpr size_t kGap = 4;   // espacio entre páginas hermanas: ahí cabe el enlace " ◄► "
    Tree   m_tree{4};
    bool   m_graphic = true;   // true = árbol dibujado; false = texto de print_tree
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
    bool marked(TX key) const { return m_marked.find(" " + to_string(key) + " ") != string::npos; }
    static string pageText(const Page* p) {
        string s = "[";
        for (size_t i = 0; i < p->size(); ++i) s += (i ? " " : "") + to_string(p->key(i).getValue());
        return s + "]";
    }
    static size_t labelWidth(const Page* p) {
        size_t w = 2;
        for (size_t i = 0; i < p->size(); ++i) w += to_string(p->key(i).getValue()).size() + (i ? 1 : 0);
        return w;
    }
    /** @brief Columnas que ocupa el subárbol: lo que sea más ancho, la etiqueta o sus hijos lado a lado. */
    static size_t subtreeWidth(const Page* p) {
        size_t w = labelWidth(p);
        if (p->isLeaf()) return w;
        size_t sum = 0;
        for (size_t i = 0; i <= p->size(); ++i) sum += subtreeWidth(p->child(i)) + (i ? kGap : 0);
        return sum > w ? sum : w;
    }
    /** @brief Escribe `[a|b|c]`: separadores internos en teal, claves de hoja en negrita, marcadas en naranja. */
    void label(Grid& g, size_t row, size_t col, const Page* p) const {
        g.put(row, col++, '[', 's');
        for (size_t i = 0; i < p->size(); ++i) {
            if (i) g.put(row, col++, '|', 's');
            TX key = p->key(i).getValue();
            string text = to_string(key);
            g.text(row, col, text, marked(key) ? 'h' : p->isLeaf() ? 'k' : 'i');
            col += text.size();
        }
        g.put(row, col, ']', 's');
    }
    /** @brief Última hoja dibujada, para unirla con la siguiente. */
    struct LeafCursor {
        const Page* prev = nullptr;
        size_t      end  = 0;   // primera columna libre después de su ']'
    };
    /**
     * @brief Dibuja `p` en las columnas [left, left + subtreeWidth(p)) y la fila `2 * depth`.
     *
     * Las hojas se unen con ◄─► solo si `next()` apunta de verdad a la hoja de al lado; si no, el enlace sale en rojo.
     * @return Columna del centro de la etiqueta (de ahí sube el trazo hacia el padre).
     */
    size_t place(Grid& g, const Page* p, size_t left, size_t depth, LeafCursor& cur) const {
        size_t w = subtreeWidth(p), lw = labelWidth(p), row = depth * 2;
        if (p->isLeaf()) {
            size_t start = left + (w - lw) / 2;
            label(g, row, start, p);
            if (cur.prev) {
                char k = cur.prev->next() == p ? 'l' : 'x';
                g.put(row, cur.end + 1, '<', k);
                for (size_t c = cur.end + 2; c + 2 < start; ++c) g.put(row, c, '-', k);
                g.put(row, start - 2, '>', k);
            }
            cur.prev = p;
            cur.end = start + lw;
            return start + lw / 2;
        }
        size_t total = 0;
        for (size_t i = 0; i <= p->size(); ++i) total += subtreeWidth(p->child(i)) + (i ? kGap : 0);
        size_t x = left + (w - total) / 2, first = 0, last = 0;
        for (size_t i = 0; i <= p->size(); ++i) {
            size_t c = place(g, p->child(i), x, depth + 1, cur);
            g.put(row + 1, c, 'v', 'l');
            if (i == 0) first = c;
            last = c;
            x += subtreeWidth(p->child(i)) + kGap;
        }
        for (size_t c = first + 1; c < last; ++c)
            if (g.at(row + 1, c) != 'v') g.put(row + 1, c, '-', 'l');
        g.put(row + 1, first, '(', 'l');
        g.put(row + 1, last, ')', 'l');
        size_t mid = (first + last) / 2, start = mid > left + lw / 2 ? mid - lw / 2 : left;
        if (start + lw > left + w) start = left + w - lw;
        label(g, row, start, p);
        size_t center = start + lw / 2;
        g.put(row + 1, center, g.at(row + 1, center) == '-' ? '^' : '+', 'l');
        return center;
    }
    /** @brief El árbol completo como texto con colores ANSI. */
    string drawTree() const {
        const Page* root = m_tree.root();
        if (!root || root->empty()) return kGray + "(vacio)" + kReset + "\n";
        Grid g(m_tree.height() * 2 - 1, subtreeWidth(root));
        LeafCursor cur;
        place(g, root, 0, 0, cur);
        string out;
        for (size_t r = 0; r < g.rows; ++r) {
            for (size_t c = 0; c < g.cols; ++c) {
                char k = g.kind[r * g.cols + c], ch = g.cells[r * g.cols + c];
                string glyph(1, ch);
                if (k == 'l' || k == 'x') {
                    switch (ch) {
                        case '-': glyph = "─"; break;
                        case 'v': glyph = "┬"; break;
                        case '^': glyph = "┴"; break;
                        case '+': glyph = "┼"; break;
                        case '(': glyph = "┌"; break;
                        case ')': glyph = "┐"; break;
                        case '<': glyph = "◄"; break;
                        case '>': glyph = "►"; break;
                    }
                    out += (k == 'x' ? kRed + kBold : kGray) + glyph + kReset;
                } else if (k == 's') out += kGray + (ch == '|' ? string("│") : glyph) + kReset;
                else if (k == 'i') out += kTeal + glyph + kReset;
                else if (k == 'k') out += kBold + glyph + kReset;
                else if (k == 'h') out += kOrange + kBold + glyph + kReset;
                else out += glyph;
            }
            out += "\n";
        }
        return out;
    }

    /** @brief Lo que encontró el recorrido de verificación: el primer error de cada regla. */
    struct Audit {
        string order, fill, depth, bounds, parents, chain;
        size_t leafDepth = 0, keys = 0;
        bool   sawLeaf = false;
        const Page* prevLeaf = nullptr;
    };
    /** @brief Recorre en orden: cada clave de `p` debe estar en [lo, hi) (los separadores del padre). */
    void audit(const Page* p, size_t depth, bool hasLo, TX lo, bool hasHi, TX hi, Audit& a) const {
        Tree::Compare before;
        for (size_t i = 1; i < p->size(); ++i)
            if (!before(p->key(i - 1).getValue(), p->key(i).getValue())) FirstError(a.order, pageText(p) + " desordenada");
        bool root = p == m_tree.root();
        size_t least = root ? 1 : m_tree.minKeys();
        if (p->size() < least || p->size() > m_tree.maxKeys())
            FirstError(a.fill, pageText(p) + " tiene " + to_string(p->size()) + " claves");
        for (size_t i = 0; i < p->size(); ++i) {
            TX k = p->key(i).getValue();
            if ((hasLo && before(k, lo)) || (hasHi && !before(k, hi)))
                FirstError(a.bounds, to_string(k) + " fuera de [" + (hasLo ? to_string(lo) : "-inf") + ", " +
                                         (hasHi ? to_string(hi) : "+inf") + ")");
        }
        if (p->isLeaf()) {
            if (!a.sawLeaf) a.leafDepth = depth, a.sawLeaf = true;
            else if (depth != a.leafDepth)
                FirstError(a.depth, pageText(p) + " en nivel " + to_string(depth) + ", otras en " + to_string(a.leafDepth));
            if (a.prevLeaf && a.prevLeaf->next() != p)
                FirstError(a.chain, "next() de " + pageText(a.prevLeaf) + " no va a " + pageText(p));
            a.prevLeaf = p;
            a.keys += p->size();
            return;
        }
        for (size_t i = 0; i <= p->size(); ++i) {
            const Page* child = p->child(i);
            if (!child) { FirstError(a.fill, pageText(p) + " sin hijo " + to_string(i)); continue; }
            if (child->parent() != p) FirstError(a.parents, "padre de " + pageText(child) + " incorrecto");
            audit(child, depth + 1, i ? true : hasLo, i ? p->key(i - 1).getValue() : lo,
                  i < p->size() ? true : hasHi, i < p->size() ? p->key(i).getValue() : hi, a);
        }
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
        string why;
        if (i == 4) return Outcome(m_tree.save(m_file, &why), "guardado en " + m_file, why);
        if (i == 5) return Outcome(m_tree.load(m_file, &why), "cargado desde " + m_file, why);
        if (i == 6) {
            size_t n = 0;
            bool done = m_tree.loadRecords(Trim(input), &n, &why);
            return Outcome(done, to_string(n) + " registros cargados desde " + Trim(input), why);
        }
        if (i == 7) {
            m_graphic = !m_graphic;
            return m_graphic ? "vista de arbol (paginas, trazos y hojas enlazadas)" : "vista de texto (print_tree)";
        }
        seed();
        return "arbol reiniciado con las 10 claves de la demo";
    }

    string view(size_t width) const override {
        string out;
        if (m_graphic) {
            out = drawTree();
            size_t need = m_tree.root() && !m_tree.root()->empty() ? subtreeWidth(m_tree.root()) : 0;
            if (need > width)
                out += kGray + "(el arbol mide " + to_string(need) + " columnas y caben " + to_string(width) +
                       ": agranda la terminal o usa 'Cambiar vista')" + kReset + "\n";
            out += "\n" + kTeal + "teal" + kGray + " separadores (copias) · " + kReset + kBold + "negrita" + kReset + kGray +
                   " datos en hojas · ◄─► next() entre hojas · " + kRed + "rojo" + kGray + " enlace roto" + kReset + "\n";
        } else {
            ostringstream os;
            m_tree.print_tree(os);
            Lines lines = SplitLines(os.str());
            for (size_t i = 0; i < lines.size(); ++i) out += highlight(lines[i].getValue()) + "\n";
            out += "\n" + kGray + "Las claves de arriba son copias (separadores); los datos estan en las hojas." + kReset + "\n";
        }
        if (!m_summary.empty()) out += "\n" + kOrange + m_summary + kReset + "\n";
        return out;
    }
    string invariants() const override {
        const Page* root = m_tree.root();
        if (!root || root->empty()) return kGray + "(arbol vacio)" + kReset;
        Audit a;
        audit(root, 0, false, 0, false, 0, a);
        if (root->parent()) FirstError(a.parents, "la raiz tiene padre");
        if (a.prevLeaf && a.prevLeaf->next()) FirstError(a.chain, "la ultima hoja tiene next()");
        string count = a.keys == m_tree.size() ? "" : to_string(a.keys) + " en hojas, size() = " + to_string(m_tree.size());
        Checks c;
        c.add("Claves ordenadas por pagina", a.order);
        c.add("Claves/pagina " + to_string(m_tree.minKeys()) + ".." + to_string(m_tree.maxKeys()) + " (raiz 1..)", a.fill);
        c.add("Hojas a igual profundidad", a.depth);
        c.add("Separadores acotan hijos", a.bounds);
        c.add("Puntero al padre", a.parents);
        c.add("Hojas enlazadas por next()", a.chain);
        c.add("Claves en hojas = size()", count);
        return c.out;
    }
    string metrics() const override {
        return "Claves     " + to_string(m_tree.size()) + "\nAltura     " + to_string(m_tree.height()) +
               "\nOrden      4\nArchivo    " + (Exists(m_file) ? kGreen + "guardado" : kGray + "sin guardar");
    }
};

const long kKmPerCell = 100;   // escala de la malla del grafo
const long kGridMax   = 20;    // casillas por eje, para que la malla quepa en pantalla

/** @brief Casilla entera (x, y) de una ciudad en la malla, para la heurística en línea recta. */
struct Point {
    double x, y;
};

const Action kGraphActions[] = {
    {"Camino Dijkstra vs A*", "Origen y destino (ej. Lima Puno)"},
    {"Agregar arista", "Origen destino km (ej. Puno \"San Martin\" 1500)"},
    {"Agregar ciudad", "Nombre x y enteros (ej. Iquitos 4 14); 1 cuadro = 100 km"},
    {"Recorrido BFS", "Ciudad inicial"}, {"Recorrido DFS", "Ciudad inicial"},
    {"Guardar", ""}, {"Cargar lo guardado", ""}, {"Reiniciar", ""}};

/** @brief Módulo 2: grafo de ciudades en una malla, con A* contra Dijkstra, BFS y DFS. */
class GraphModule : public Module {
public:
    using G = Graph<GraphTraits<string, TX>>;
private:
    G      m_graph;
    Lines  m_path;
    Lines  m_tree;    // aristas del árbol de BFS/DFS, de dos en dos: padre, hijo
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
        // Malla del primer cuadrante: 1 cuadro = 100 km (posiciones aproximadas del mapa real).
        m_graph.place("Lima", 0, 5);
        m_graph.place("Ica", 1, 3);
        m_graph.place("Huancayo", 2, 5);
        m_graph.place("Arequipa", 6, 0);
        m_graph.place("Cusco", 6, 3);
        m_graph.place("Puno", 8, 1);
        m_graph.place("San Martin", 1, 11);
        m_path = Lines();
        m_tree = Lines();
        m_dijkstra = m_astar = 0;
        m_traversal.clear();
    }
    /** @brief Casilla de `v` en la malla; `false` si no tiene posición. */
    bool at(const string& v, Point& p) const { return m_graph.position(v, p.x, p.y); }
    bool adjacent(const string& u, const string& v) const {
        size_t i = 0, j = 0;
        if (!m_graph.indexOf(u, i) || !m_graph.indexOf(v, j)) return false;
        for (const auto& edge : m_graph.edgesOf(i))
            if ((size_t)edge.getRef() == j) return true;
        return false;
    }
    bool onPath(const string& u, const string& v) const {
        for (size_t k = 0; k + 1 < m_path.size(); ++k) {
            const string& a = m_path[k].getValue();
            const string& b = m_path[k + 1].getValue();
            if ((a == u && b == v) || (a == v && b == u)) return true;
        }
        for (size_t k = 0; k + 1 < m_tree.size(); k += 2) {
            const string& a = m_tree[k].getValue();
            const string& b = m_tree[k + 1].getValue();
            if ((a == u && b == v) || (a == v && b == u)) return true;
        }
        return false;
    }
    bool inPath(const string& v) const {
        for (size_t k = 0; k < m_path.size(); ++k)
            if (m_path[k].getValue() == v) return true;
        for (size_t k = 0; k < m_tree.size(); ++k)
            if (m_tree[k].getValue() == v) return true;
        return false;
    }
    string bar(const string& name, size_t value, size_t max, const string& color) const {
        size_t len = max ? (value * 30 + max - 1) / max : 0;
        return name + color + Repeat("█", len) + kReset + " " + to_string(value) + " vertices";
    }
public:
    GraphModule() {
        seed();
    }
    G& graph() { return m_graph; }

    /** @brief Distancia en línea recta en km; 0 si alguna ciudad no tiene coordenadas (sigue siendo admisible). */
    TX straightKm(const string& a, const string& b) const {
        Point p{0, 0}, q{0, 0};
        if (!at(a, p) || !at(b, q)) return 0;
        double dx = p.x - q.x, dy = p.y - q.y;
        return (TX)(kKmPerCell * std::sqrt(dx * dx + dy * dy));
    }

    /** @brief Ciudad que ya ocupa la casilla (x, y), o "" si está libre. */
    string cityAt(double x, double y) const {
        for (size_t i = 0; i < m_graph.size(); ++i) {
            Point p{0, 0};
            if (at(m_graph.vertex(i), p) && p.x == x && p.y == y) return m_graph.vertex(i);
        }
        return "";
    }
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
            auto straight = [this](const string& a, const string& b) { return straightKm(a, b); };
            Lines dijkstraPath, astarPath;
            TX dijkstraCost = 0;
            m_dijkstra = m_astar = 0;
            bool found = m_graph.aStar(from, to, identity, zero, dijkstraPath, dijkstraCost, &m_dijkstra);
            m_graph.aStar(from, to, identity, straight, astarPath, m_cost, &m_astar);
            m_path = astarPath;
            m_tree = Lines();
            m_traversal.clear();
            if (!found) return "no hay camino de " + from + " a " + to;
            return "camino de " + to_string(m_path.size()) + " ciudades, costo " + to_string(m_cost) +
                   " (Dijkstra expandio " + to_string(m_dijkstra) + ", A* " + to_string(m_astar) + ")";
        }
        if (i == 1) {
            if (!(in >> quoted(from) >> quoted(to) >> km)) return "escribe origen destino km";
            if (!m_graph.addEdge(from, to, km)) return kRed + "el peso no puede ser negativo" + kReset;
            string result = "arista " + from + " - " + to + " (" + to_string(km) + " km) agregada";
            TX line = straightKm(from, to);
            if (km < line)   // la heurística sobreestimaría: A* podría no dar el camino óptimo
                result += kAmber + "  aviso: es menor que la linea recta (" + to_string(line) + " km)" + kReset;
            return result;
        }
        if (i == 2) {
            string name;
            long x = 0, y = 0;
            if (!(in >> quoted(name)) || name.empty()) return "escribe nombre x y (ej. Iquitos 4 14)";
            bool hasCoords = static_cast<bool>(in >> x >> y);
            if (hasCoords && (x < 0 || y < 0 || x > kGridMax || y > kGridMax))
                return "x e y deben ser enteros entre 0 y " + to_string(kGridMax) + " (primer cuadrante)";
            if (hasCoords) {
                string other = cityAt((double)x, (double)y);
                if (!other.empty() && other != name)
                    return "(" + to_string(x) + ", " + to_string(y) + ") ya es de " + other + ": elige otra casilla";
            }
            bool added = m_graph.addVertex(name);
            if (hasCoords) m_graph.place(name, (double)x, (double)y);
            string result = name + (added ? " agregada" : " movida");
            if (hasCoords) return result + " en (" + to_string(x) + ", " + to_string(y) + "): ya aparece en la malla";
            return result + kGray + "  (sin x y: no se dibuja y A* usa h = 0 para ella)" + kReset;
        }
        if (i == 3 || i == 4) {
            from = Trim(input);
            string order;
            Lines seen, tree;
            // Padre de v: en BFS el primer visitado adyacente; en DFS el último (el tope de la pila).
            auto visit = [&](const string& v) {
                order += (order.empty() ? "" : " → ") + v;
                for (size_t k = 0; k < seen.size(); ++k) {
                    const string& u = seen[i == 3 ? k : seen.size() - 1 - k].getValue();
                    if (!adjacent(u, v)) continue;
                    tree.push_back(u);
                    tree.push_back(v);
                    break;
                }
                seen.push_back(v);
            };
            bool ok = i == 3 ? m_graph.bfs(from, visit) : m_graph.dfs(from, visit);
            if (!ok) return from + " no existe";
            m_path = Lines();
            m_tree = tree;
            if (tree.size() == 0) { m_tree.push_back(from); m_tree.push_back(from); }   // sin vecinos: solo se pinta el inicio
            m_traversal = (i == 3 ? "BFS: " : "DFS: ") + order;
            return m_traversal;
        }
        string why;
        if (i == 5) return Outcome(m_graph.save(m_file, &why), "guardado en " + m_file, why);
        if (i == 6) return Outcome(m_graph.load(m_file, &why), "cargado desde " + m_file, why);
        seed();
        return "grafo reiniciado";
    }

    /** @brief Malla del primer cuadrante: o = ciudad, . = carretera, * = camino encontrado (naranja). */
    string map(size_t width) const {
        long maxX = 0, maxY = 0;
        string missing;
        for (size_t i = 0; i < m_graph.size(); ++i) {
            Point p{0, 0};
            if (!at(m_graph.vertex(i), p)) {
                missing += (missing.empty() ? "" : ", ") + m_graph.vertex(i);
                continue;
            }
            if ((long)p.x > maxX) maxX = (long)p.x;
            if ((long)p.y > maxY) maxY = (long)p.y;
        }
        size_t cw = (width - 6) / (size_t)(maxX + 4);      // columnas por unidad (+3 deja sitio al nombre)
        if (cw > 6) cw = 6;
        if (cw < 2) cw = 2;
        size_t rh = cw >= 4 ? 2 : 1;                         // filas por unidad: una celda es el doble de alta que ancha
        size_t cols = (size_t)(maxX + 3) * cw + 1, rows = (size_t)maxY * rh + 1;
        string cells(rows * cols, ' '), kind(rows * cols, ' ');   // kind: g = malla, e = carretera, p = camino, c/o = ciudad
        auto cell = [&](const Point& p, size_t& r, size_t& c) {
            c = (size_t)p.x * cw;
            r = (size_t)(maxY - (long)p.y) * rh;
        };
        auto put = [&](size_t r, size_t c, char glyph, char k) {
            if (r >= rows || c >= cols) return;
            cells[r * cols + c] = glyph;
            kind[r * cols + c] = k;
        };
        for (size_t r = 0; r < rows; r += rh)                // puntos de la malla en cada entero
            for (size_t c = 0; c < cols; c += cw) put(r, c, '+', 'g');
        // Carreteras primero (el camino encima), luego ciudades y nombres.
        for (size_t pass = 0; pass < 2; ++pass)
            for (size_t i = 0; i < m_graph.size(); ++i) {
                const string& u = m_graph.vertex(i);
                Point a{0, 0}, b{0, 0};
                if (!at(u, a)) continue;
                for (const auto& edge : m_graph.edgesOf(i)) {
                    const string& v = m_graph.vertex((size_t)edge.getRef());
                    if (onPath(u, v) != (pass == 1) || !at(v, b)) continue;
                    size_t r1, c1, r2, c2;
                    cell(a, r1, c1);
                    cell(b, r2, c2);
                    double dr = (double)r2 - (double)r1, dc = (double)c2 - (double)c1;
                    long steps = (long)std::max(std::fabs(dr), std::fabs(dc));
                    for (long k = 1; k < steps; ++k)
                        put((size_t)std::lround(r1 + dr * k / steps), (size_t)std::lround(c1 + dc * k / steps),
                            pass ? '*' : '.', pass ? 'p' : 'e');
                }
            }
        for (size_t i = 0; i < m_graph.size(); ++i) {
            const string& name = m_graph.vertex(i);
            Point p{0, 0};
            if (!at(name, p)) continue;
            size_t r, c;
            cell(p, r, c);
            char k = inPath(name) ? 'o' : 'c';
            put(r, c, 'o', k);
            for (size_t j = 0; j < name.size(); ++j) put(r, c + 1 + j, name[j], k);
        }
        string out;
        for (size_t r = 0; r < rows; ++r) {
            string label = r % rh == 0 ? to_string(maxY - (long)(r / rh)) : "";
            out += kGray + string(3 - label.size(), ' ') + label + (r % rh == 0 ? " ┤" : " │") + kReset;
            for (size_t c = 0; c < cols; ++c) {
                char k = kind[r * cols + c];
                string glyph(1, cells[r * cols + c]);
                if (k == 'o' || k == 'p') out += kOrange + kBold + glyph + kReset;
                else if (k == 'c') out += kPink + kBold + glyph + kReset;
                else if (k == 'e' || k == 'g') out += kGray + glyph + kReset;
                else out += glyph;
            }
            out += "\n";
        }
        string axis = "    └", ticks = "     ";
        for (size_t c = 0; c < cols; ++c) {
            axis += c % cw == 0 ? "┬" : "─";
            string n = to_string(c / cw);
            if (c % cw == 0 && ticks.size() <= 5 + c) ticks += string(5 + c - ticks.size(), ' ') + n;
        }
        out += kGray + axis + "\n" + ticks + "  x" + kReset + "\n";
        out += kGray + "o ciudad · ... carretera · " + kOrange + "***" + kGray + " camino · 1 cuadro = " +
               to_string(kKmPerCell) + " km · h = distancia recta en la malla" + kReset + "\n";
        if (!missing.empty()) out += kGray + "Sin x y (no se dibujan): " + missing + kReset + "\n";
        return out;
    }

    string view(size_t width) const override {
        string out;
        if (m_path.size() > 0) {
            out += "\n" + kOrange + kBold + "Camino: ";
            for (size_t k = 0; k < m_path.size(); ++k) out += (k ? " → " : "") + m_path[k].getValue();
            out += "  = " + to_string(m_cost) + " km" + kReset + "\n\nVertices expandidos (cuanto trabajo hizo cada uno):\n";
            size_t max = m_dijkstra > m_astar ? m_dijkstra : m_astar;
            out += bar("Dijkstra (h = 0)    ", m_dijkstra, max, kGray) + "\n";
            out += bar("A* (linea recta)    ", m_astar, max, kPink) + "\n";
        }
        if (!m_traversal.empty()) out += "\n" + m_traversal + "\n";
        if (!out.empty()) out = out.substr(1) + "\n";   // sin la línea en blanco inicial
        out += map(width) + "\n" + kBold + "Lista de adyacencia:" + kReset + "\n";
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
        return out;
    }
    string invariants() const override {
        string refs, symmetric, index;
        for (size_t i = 0; i < m_graph.size(); ++i) {
            size_t j = 0;
            if (!m_graph.indexOf(m_graph.vertex(i), j) || j != i)
                FirstError(index, m_graph.vertex(i) + " no esta en el indice " + to_string(i));
            for (const auto& edge : m_graph.edgesOf(i)) {
                size_t v = (size_t)edge.getRef();
                if (v >= m_graph.size()) { FirstError(refs, m_graph.vertex(i) + " apunta a " + to_string(v)); continue; }
                if (m_graph.directed()) continue;
                bool back = false;
                for (const auto& other : m_graph.edgesOf(v))
                    back = back || ((size_t)other.getRef() == i && other.getValue() == edge.getValue());
                if (!back) FirstError(symmetric, "falta " + m_graph.vertex(v) + " -> " + m_graph.vertex(i));
            }
        }
        Checks c;
        c.add("Aristas a vertices validos", refs);
        if (m_graph.directed()) c.out += kGray + "– Dirigido: sin simetria" + kReset + "\n";
        else c.add("Simetria (no dirigido)", symmetric);
        c.add("Indice hash = posicion", index);
        return c.out;
    }
    string metrics() const override {
        return "Ciudades   " + to_string(m_graph.size()) + "\nAristas    " + to_string(m_graph.edges()) +
               "\nDijkstra   " + to_string(m_dijkstra) + " exp.\nA*         " + to_string(m_astar) + " exp.";
    }
};

const Action kRTreeActions[] = {
    {"Buscar zona", "x1 y1 x2 y2 (ej. 0 0 50 60)"}, {"Insertar lugar", "x y codigo  o  x1 y1 x2 y2 codigo (ej. 90 60 PCL)"},
    {"Guardar", ""}, {"Cargar lo guardado", ""}, {"Reiniciar", ""}};

/** @brief Módulo 3: R-Tree de ciudades; dibuja las cajas del árbol, busca por zona e inserta. */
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

    void seed() {   // 11 ciudades del Perú (código de 3 letras), ubicadas como en el mapa
        m_tree.clear();
        const char* code[] = {"PIU", "CIX", "TRU", "IQT", "LIM", "HYO", "ICA", "CUZ", "AQP", "PUN", "TCQ"};
        double xy[][2] = {{8, 90}, {12, 78}, {20, 68}, {70, 92}, {24, 45}, {38, 48},
                          {30, 28}, {64, 36}, {58, 12}, {84, 22}, {76, 4}};
        for (size_t i = 0; i < 11; ++i) m_tree.insert(Box(xy[i][0], xy[i][1]), code[i]);
        m_hasZone = false;
        m_found.clear();
    }
    bool found(const string& name) const { return m_found.find("|" + name + "|") != string::npos; }

    using Page = Tree::Page;
    static string boxText(const Box& b) {
        ostringstream os;
        os << b;
        return os.str();
    }
    /** @brief Lo que encontró el recorrido de verificación: el primer error de cada regla. */
    struct Audit {
        string contains, tight, levels, fill;
        size_t entries = 0;
    };
    /** @brief Verifica `p` contra la caja que su padre guarda para él (`parentBox`, nula en la raíz). */
    void audit(const Page* p, const Box* parentBox, Audit& a) const {
        bool root = p == m_tree.root();
        size_t least = root ? (p->isLeaf() ? 1 : 2) : m_tree.minEntries();
        if (p->size() < least || p->size() > m_tree.maxEntries())
            FirstError(a.fill, "pagina de nivel " + to_string(p->level()) + " con " + to_string(p->size()));
        Box all{0, 0};
        for (size_t i = 0; i < p->size(); ++i) {
            const Box& b = p->isLeaf() ? p->entry(i).value().box : p->box(i);
            all = i ? all.join(b) : b;
            if (parentBox && !parentBox->contains(b))
                FirstError(a.contains, boxText(*parentBox) + " no cubre " + boxText(b));
        }
        if (parentBox && p->size() && !(all == *parentBox))
            FirstError(a.tight, boxText(*parentBox) + " deberia ser " + boxText(all));
        if (p->isLeaf()) {
            a.entries += p->size();
            return;
        }
        for (size_t i = 0; i < p->size(); ++i) {
            const Page* child = p->child(i);
            if (child->level() + 1 != p->level())
                FirstError(a.levels, "hijo de nivel " + to_string(child->level()) + " bajo nivel " + to_string(p->level()));
            audit(child, &p->box(i), a);
        }
    }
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
            if (!(in >> x1 >> y1)) return "escribe x y nombre  o  x1 y1 x2 y2 nombre";
            auto at = in.tellg();
            bool area = (bool)(in >> x2 >> y2);   // si siguen dos números, es un rectángulo
            if (!area) {
                in.clear();
                in.seekg(at);
                x2 = x1;
                y2 = y1;
            }
            if (!getline(in, name) || Trim(name).empty()) return "falta el nombre";
            if (x1 > x2 || y1 > y2) return "el rectangulo debe tener x1 <= x2 e y1 <= y2";
            if (x1 < 0 || y1 < 0 || x2 > 100 || y2 > 100) return "el mapa va de 0 a 100 en cada eje";
            name = Trim(name);
            m_tree.insert(Box(x1, y1, x2, y2), name);
            m_found = "|" + name + "|";
            m_hasZone = false;
            ostringstream box;
            box << Box(x1, y1, x2, y2);
            return name + " insertado en " + box.str() + " (naranja en el mapa y en las paginas)";
        }
        string why;
        if (i == 2) return Outcome(m_tree.save(m_file, &why), "guardado en " + m_file, why);
        if (i == 3) return Outcome(m_tree.load(m_file, &why), "cargado desde " + m_file, why);
        seed();
        return "R-Tree reiniciado con las 11 ciudades";
    }

    /** @brief Llama a `f(caja, nivel)` por cada caja guardada en las páginas internas (los MBR del árbol). */
    template <typename F>
    void walkPages(const Page* p, F& f) const {
        if (!p || p->isLeaf()) return;
        for (size_t i = 0; i < p->size(); ++i) {
            f(p->box(i), p->level());
            walkPages(p->child(i), f);
        }
    }

    /**
     * @brief Mapa de 0 a 100 en cada eje: los lugares con su nombre corto y las cajas (MBR) del árbol.
     *
     * Azul = MBR de cada hoja; morado = MBR de los niveles de arriba; verde punteado = lugar con área.
     */
    string map(size_t width) const {
        size_t cols = width < 62 ? width - 2 : 60, rows = cols * 2 / 5;
        // kind: 'u' = MBR alto, 'l' = MBR de hoja, 'a' = área, 'z' = zona, 'f' = encontrado, 'p' = nombre
        string cells(rows * cols, ' '), kind(rows * cols, ' ');
        auto cell = [&](double x, double y, size_t& r, size_t& c) {
            c = (size_t)(x * (cols - 1) / 100.0);
            r = (size_t)((100.0 - y) * (rows - 1) / 100.0);
        };
        auto rect = [&](const Box& b, char glyph, char k, size_t pad = 0) {   // glyph 0 = líneas; pad = celdas de margen
            size_t r1, c1, r2, c2;
            cell(b.lo[0], b.hi[1], r1, c1);
            cell(b.hi[0], b.lo[1], r2, c2);
            r1 = r1 > pad ? r1 - pad : 0;
            c1 = c1 > 2 * pad ? c1 - 2 * pad : 0;
            r2 = r2 + pad < rows ? r2 + pad : rows - 1;
            size_t right = pad ? 2 * pad + 3 : 0;   // cajas del árbol: +3 para que el código quede adentro
            c2 = c2 + right < cols ? c2 + right : cols - 1;
            for (size_t r = r1; r <= r2; ++r)
                for (size_t c = c1; c <= c2; ++c) {
                    if (r != r1 && r != r2 && c != c1 && c != c2) continue;
                    char g = glyph;
                    if (!g) {   // esquinas a b / c d, bordes - y |
                        bool top = r == r1, bottom = r == r2, left = c == c1, right = c == c2;
                        g = top && left ? 'a' : top && right ? 'b' : bottom && left ? 'c' : bottom && right ? 'd'
                          : top || bottom ? '-' : '|';
                    }
                    cells[r * cols + c] = g;
                    kind[r * cols + c] = k;
                }
        };
        auto mbr = [&](const Box& b, size_t level) { if (level > 1) rect(b, 0, 'u', level); };   // margen: afuera de sus hijos
        auto leaf = [&](const Box& b, size_t level) { if (level == 1) rect(b, 0, 'l', 1); };
        walkPages(m_tree.root(), mbr);    // primero los grandes, encima los de las hojas
        walkPages(m_tree.root(), leaf);
        for (const auto& node : m_tree) {
            const auto& e = node.getValue();
            if (e.box.area() > 0) rect(e.box, '.', found(e.value) ? 'f' : 'a');
        }
        if (m_hasZone) rect(m_zone, 0, 'z');   // marco rojo
        for (const auto& node : m_tree) {   // código de 3 letras en la posición del lugar
            const auto& e = node.getValue();
            string tag;
            for (char ch : e.value)
                if (ch != ' ' && tag.size() < 3) tag += (char)toupper((unsigned char)ch);
            size_t r, c;
            cell((e.box.lo[0] + e.box.hi[0]) / 2, (e.box.lo[1] + e.box.hi[1]) / 2, r, c);
            if (e.box.area() > 0) c = c > tag.size() / 2 ? c - tag.size() / 2 : 0;   // en un área, centrado
            for (size_t k = 0; k < tag.size() && c + k < cols; ++k) {
                cells[r * cols + c + k] = tag[k];
                kind[r * cols + c + k] = found(e.value) ? 'f' : 'p';
            }
        }
        string out = kGray + "┌" + Repeat("─", cols) + "┐  (100, 100)" + kReset + "\n";
        for (size_t r = 0; r < rows; ++r) {
            out += kGray + "│" + kReset;
            for (size_t c = 0; c < cols; ++c) {
                char k = kind[r * cols + c], g = cells[r * cols + c];
                string glyph(1, g);
                if (k == 'u' || k == 'l' || k == 'z')   // líneas de caja
                    glyph = g == '-' ? "─" : g == '|' ? "│" : g == 'a' ? "┌" : g == 'b' ? "┐" : g == 'c' ? "└" : "┘";
                if (k == 'f') out += kOrange + kBold + glyph + kReset;
                else if (k == 'z') out += kRed + glyph + kReset;
                else if (k == 'a') out += kGreen + glyph + kReset;
                else if (k == 'l') out += kBlue + glyph + kReset;
                else if (k == 'u') out += kPurple + glyph + kReset;
                else if (k == 'p') out += kBold + glyph + kReset;
                else out += glyph;
            }
            out += kGray + "│" + kReset + "\n";
        }
        out += kGray + "└" + Repeat("─", cols) + "┘" + kReset + "\n";
        out += kGray + "PIU Piura · CIX Chiclayo · TRU Trujillo · IQT Iquitos · LIM Lima · HYO Huancayo\n"
               "ICA Ica · CUZ Cusco · AQP Arequipa · PUN Puno · TCQ Tacna" + kReset + "\n";
        out += kGray + "(0,0)  " + kBlue + "──" + kGray + " MBR de una hoja · " + kPurple + "──" + kGray +
               " MBR de nivel 1 · " + kGreen + "..." + kGray + " lugar con area\n       " + kRed + "──" + kGray +
               " zona buscada · " + kOrange + "naranja" + kGray + " encontrado o nuevo" + kReset + "\n";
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
    string invariants() const override {
        const Page* root = m_tree.root();
        if (!root || root->empty()) return kGray + "(arbol vacio)" + kReset;
        Audit a;
        audit(root, nullptr, a);
        string count = a.entries == m_tree.size() ? "" : to_string(a.entries) + " en hojas, size() = " + to_string(m_tree.size());
        Checks c;
        c.add("MBR cubre a sus hijos", a.contains);
        c.add("MBR minimo (ajustado)", a.tight);
        c.add("Niveles consistentes", a.levels);
        c.add("Entradas/pagina " + to_string(m_tree.minEntries()) + ".." + to_string(m_tree.maxEntries()), a.fill);
        c.add("Entradas en hojas = size()", count);
        return c.out;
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

/** @brief Módulo 4: verifica la persistencia de los tres módulos (guardar, leer y comparar). */
class FilesModule : public Module {
    BPlusModule& m_bplus;
    GraphModule& m_graph;
    RTreeModule& m_rtree;
    string m_report;

    /** @brief Guarda `live`, lo lee en una copia nueva y compara. */
    template <typename Container>
    string roundTrip(const string& name, Container& live, const string& file) {
        Container copy;
        string why;
        if (!live.save(file, &why) || !copy.load(file, &why))
            return Fit(name, 14) + Fit(file, 30) + kRed + "FALLA: " + why + kReset;
        ostringstream a, b;
        a << live;
        b << copy;
        bool same = a.str() == b.str();
        bool ok = same || SortedItems(live) == SortedItems(copy);
        error_code error;
        string size = to_string(filesystem::file_size(file, error));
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
        string why;
        bool rejected = !live.load(file, &why);
        after << live;
        bool ok = rejected && before.str() == after.str();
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
            if (m_report.find("FALLA") != string::npos)
                return kRed + "alguna estructura no se pudo guardar o leer: mira el detalle" + kReset;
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
            error_code error, entry;   // error: recorrer la carpeta · entry: consultar un archivo
            filesystem::directory_iterator it("output", error), end;
            for (; !error && it != end; it.increment(error))   // increment(error): avanza sin excepciones
                if (it->is_regular_file(entry))
                    m_report += Fit(it->path().filename().string(), 40) + to_string(it->file_size(entry)) + " bytes\n";
            return Outcome(!error, "archivos listados", "no se puede leer output/: " + error.message());
        }
        string path = Trim(input);
        ifstream file(path);
        if (!file) return Outcome(false, "", "no se puede abrir " + path);
        error_code error;
        m_report = kBold + path + kReset + "  (" + to_string(filesystem::file_size(path, error)) + " bytes)\n\n";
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
        error_code error, entry;
        filesystem::directory_iterator it("output", error), end;
        for (; !error && it != end; it.increment(error)) files += it->is_regular_file(entry);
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

/** @brief Agrega una línea al registro de resultados; conserva las 5 últimas. */
void AddLog(State& state, const string& line) {
    for (size_t i = 0; i + 1 < 5; ++i) state.log[i] = state.log[i + 1];
    state.log[4] = line;
}

/** @brief Arma la pantalla completa (pestañas, acciones, vista, invariantes y resultados) de `rows` x `cols`. */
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
    string inv = m.invariants(), panel = m.metrics();
    if (!inv.empty()) {
        Lines checks = SplitLines(inv), base = SplitLines(panel);
        if (base.size() + checks.size() + 2 <= metricsHeight - 2) {
            panel += "\n\n" + kBold + "Invariantes (en vivo)" + kReset + "\n" + inv;
        } else {   // no caben: una línea con el total y la primera regla que falla
            size_t ok = 0, bad = 0;
            string firstBad;
            for (size_t i = 0; i < checks.size(); ++i) {
                const string& line = checks[i].getValue();
                if (line.find("✓") != string::npos) ++ok;
                if (line.find("✗") != string::npos && bad++ == 0) firstBad = line;
            }
            panel += "\n" + (bad ? firstBad : kGreen + "✓ " + kReset + "Invariantes " + to_string(ok) + "/" + to_string(ok));
        }
    }
    screen.box(metricsTop, 1, metricsHeight, left, inv.empty() ? "Metricas" : "Metricas e invariantes", color);
    Lines metrics = SplitLines(panel);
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
        screen.text(rows, 1, cols, kGray + " ←/→ o 1-4 modulo · ↑/↓ accion · Enter ejecutar · PgUp/PgDn desplazar · F5 limpiar · q salir" + kReset);
    return screen.str();
}

/** @brief Ejecuta la acción elegida, mide su tiempo y lo anota en el registro. */
void RunAction(Module& m, State& state, const string& input) {
    size_t i = state.selected[state.tab];
    string head = m.color() + kBold + "[" + m.title() + "] " + kReset + m.action(i).name +
                  (input.empty() ? "" : " " + kGray + input + kReset) + " → ";
    auto start = chrono::steady_clock::now();
    string result = m.run(i, input);
    auto us = chrono::duration_cast<chrono::microseconds>(chrono::steady_clock::now() - start).count();
    AddLog(state, head + result + kGray + "  (" + to_string(us) + " µs)" + kReset);
    state.scroll = 0;
}

} // namespace

/** @brief Abre el estudio en la terminal y atiende el teclado hasta que se presiona q. */
void Explorer() {
    Terminal term;
    if (!term.active()) {
        cout << "El explorador necesita una terminal interactiva: ejecutalo con ./main --explorar desde la terminal.\n";
        return;
    }
    error_code error;
    filesystem::create_directories("output", error);   // si falla, cada guardado lo dira con su error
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
        else if (key == Key::F5) for (size_t i = 0; i < 5; ++i) state.log[i].clear();   // limpia Resultado
        else if (key == Key::PageUp) state.scroll = state.scroll > 5 ? state.scroll - 5 : 0;
        else if (key == Key::Enter) {
            if (m.action(sel).prompt[0] == '\0') RunAction(m, state, "");
            else { state.editing = true; state.input.clear(); }
        }
    }
}
