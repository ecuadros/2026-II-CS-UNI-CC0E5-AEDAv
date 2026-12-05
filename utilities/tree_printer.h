#ifndef __TREE_PRINTER_H__
#define __TREE_PRINTER_H__

#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <deque>
#include <algorithm>
#include "printcolored.h"

#ifdef _WIN32
extern "C" int __stdcall SetConsoleOutputCP(unsigned int);
#endif

namespace utilities {

inline std::vector<std::string> splitUtf8(const std::string& s) {
    std::vector<std::string> chars;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        size_t len = (c < 0x80) ? 1 : ((c & 0xE0) == 0xC0 ? 2 : ((c & 0xF0) == 0xE0 ? 3 : 4));
        chars.push_back(s.substr(i, len));
        i += len;
    }
    return chars;
}

template <typename TreeType, typename LabelFn>
void PrintUnicodeTree(const TreeType& tree, std::ostream& os, LabelFn labelFn) {
#ifdef _WIN32
    static const bool utf8_ok = (SetConsoleOutputCP(65001) != 0);
    (void)utf8_ok;
#endif
    static const Color levelColors[] = {
        Color::Cyan, Color::Green, Color::Yellow,
        Color::Blue, Color::Magenta, Color::Red
    };

    tree.with_lock([&]() {
        auto root = tree.GetRoot();
        if (!root) return;

        using NodePtr = decltype(root);
        struct Box {
            NodePtr node;
            std::vector<std::string> glyphs;
            int width = 0, height = 0;
            int cx = 0, shiftL = 0, shiftR = 0;
            Box *left = nullptr, *right = nullptr;
        };

        std::deque<Box> pool;
        auto measure = [&](auto& self, NodePtr n) -> Box* {
            if (!n) return nullptr;
            auto glyphs = splitUtf8(labelFn(n));
            int tw = static_cast<int>(glyphs.size());

            Box* l = self(self, n->m_pChild[0]);
            Box* r = self(self, n->m_pChild[1]);

            Box b{n, std::move(glyphs), tw, 1, tw / 2, 0, 0, l, r};
            constexpr int gap = 3;

            if (l && r) {
                b.shiftR = l->width + gap;
                b.cx = (l->cx + b.shiftR + r->cx) / 2;
                if (b.cx < tw / 2) {
                    int pad = tw / 2 - b.cx;
                    b.shiftL += pad;
                    b.shiftR += pad;
                    b.cx = tw / 2;
                }
                b.width  = std::max(b.shiftR + r->width, b.cx - tw / 2 + tw);
                b.height = 1 + std::max(l->height, r->height);
            } else if (l) {
                b.cx     = std::max(tw / 2, l->cx + 2);
                b.width  = std::max(l->width, b.cx - tw / 2 + tw);
                b.height = 1 + l->height;
            } else if (r) {
                b.cx     = tw / 2;
                b.shiftR = std::max(0, b.cx + 2 - r->cx);
                b.width  = std::max(tw, b.shiftR + r->width);
                b.height = 1 + r->height;
            }

            pool.push_back(std::move(b));
            return &pool.back();
        };

        Box* rootBox = measure(measure, root);
        std::vector<std::vector<std::string>> grid(
            2 * rootBox->height - 1,
            std::vector<std::string>(rootBox->width, " ")
        );

        auto place = [&](auto& self, Box* b, int x0, int depth) -> int {
            int row = depth * 2;
            int mx  = x0 + b->cx;
            int tx  = mx - static_cast<int>(b->glyphs.size()) / 2;
            for (int i = 0; i < static_cast<int>(b->glyphs.size()); ++i)
                grid[row][tx + i] = b->glyphs[i];

            if (!b->left && !b->right) return mx;

            int lx = b->left  ? self(self, b->left,  x0 + b->shiftL, depth + 1) : mx;
            int rx = b->right ? self(self, b->right, x0 + b->shiftR, depth + 1) : mx;
            auto& link = grid[row + 1];

            for (int col = lx; col <= rx; ++col) link[col] = "─";
            if (b->left)  link[lx] = "┌";
            if (b->right) link[rx] = "┐";
            link[mx] = (b->left && b->right) ? "┴" : (b->left ? "┘" : "└");
            return mx;
        };

        place(place, rootBox, 0, 0);

        for (size_t r = 0; r < grid.size(); ++r) {
            const auto& line = grid[r];
            size_t len = line.size();
            while (len > 0 && line[len - 1] == " ") --len;

            std::string out;
            for (size_t c = 0; c < len; ++c) out += line[c];
            PrintColored(os, out, levelColors[(r / 2) % 6]);
        }
    });
}

template <typename TreeType>
void PrintUnicodeTree(const TreeType& tree, std::ostream& os = std::cout) {
    PrintUnicodeTree(tree, os, [](auto n) {
        std::ostringstream ss;
        ss << n->getValue();
        return ss.str();
    });
}

/**
 * @brief Dibuja un arbol multicamino generico usando lambdas de texto y navegacion de hijos.
 * @tparam TreeType Tipo del arbol con `with_lock` y `GetRoot()`.
 * @tparam LabelFn Callable `std::string(PagePtr)` que formatea las claves de una pagina.
 * @tparam ChildrenFn Callable `std::vector<PagePtr>(PagePtr)` que retorna los hijos no nulos.
 * @param tree Instancia del arbol a imprimir.
 * @param labelFn Funcion que serializa el texto de cada pagina (p. ej. `"[10, 20]"`).
 * @param childrenFn Funcion que entrega los hijos directos de cada pagina.
 * @param os Flujo de salida destino.
 */
template <typename TreeType, typename LabelFn, typename ChildrenFn>
void PrintMultiwayTree(const TreeType& tree, LabelFn labelFn, ChildrenFn childrenFn, std::ostream& os = std::cout) {
#ifdef _WIN32
    static const bool utf8_ok = (SetConsoleOutputCP(65001) != 0);
    (void)utf8_ok;
#endif
    static const Color levelColors[] = {
        Color::Cyan, Color::Green, Color::Yellow,
        Color::Blue, Color::Magenta, Color::Red
    };

    tree.with_lock([&]() {
        auto root = tree.GetRoot();
        if (!root) return;

        using PagePtr = decltype(root);
        struct Box {
            std::vector<std::string> glyphs;
            int width = 0, height = 0, cx = 0;
            std::vector<Box*> children;
            std::vector<int>  shifts;
        };

        std::deque<Box> pool;
        constexpr int gap = 2;

        auto measure = [&](auto& self, PagePtr p) -> Box* {
            Box b;
            b.glyphs = splitUtf8(labelFn(p));
            int tw   = static_cast<int>(b.glyphs.size());
            b.width  = tw;
            b.height = 1;
            b.cx     = tw / 2;

            for (PagePtr child : childrenFn(p)) {
                if (child) b.children.push_back(self(self, child));
            }

            if (!b.children.empty()) {
                int cursor = 0;
                int maxH   = 0;
                for (size_t i = 0; i < b.children.size(); ++i) {
                    if (i > 0) cursor += gap;
                    b.shifts.push_back(cursor);
                    cursor += b.children[i]->width;
                    maxH    = std::max(maxH, b.children[i]->height);
                }

                int firstCx = b.shifts.front() + b.children.front()->cx;
                int lastCx  = b.shifts.back()  + b.children.back()->cx;
                b.cx = (firstCx + lastCx) / 2;
                if (b.cx < tw / 2) {
                    int pad = tw / 2 - b.cx;
                    for (int& s : b.shifts) s += pad;
                    cursor += pad;
                    b.cx = tw / 2;
                }
                b.width  = std::max(cursor, b.cx - tw / 2 + tw);
                b.height = 1 + maxH;
            }

            pool.push_back(std::move(b));
            return &pool.back();
        };

        Box* rootBox = measure(measure, root);
        std::vector<std::vector<std::string>> grid(
            2 * rootBox->height - 1,
            std::vector<std::string>(rootBox->width, " ")
        );

        auto place = [&](auto& self, Box* b, int x0, int depth) -> int {
            int row = depth * 2;
            int mx  = x0 + b->cx;
            int tx  = mx - static_cast<int>(b->glyphs.size()) / 2;
            for (int i = 0; i < static_cast<int>(b->glyphs.size()); ++i) {
                grid[row][tx + i] = b->glyphs[i];
            }
            if (b->children.empty()) return mx;

            std::vector<int> childX(b->children.size());
            for (size_t i = 0; i < b->children.size(); ++i) {
                childX[i] = self(self, b->children[i], x0 + b->shifts[i], depth + 1);
            }

            auto& link = grid[row + 1];
            int lx = std::min(mx, childX.front());
            int rx = std::max(mx, childX.back());
            for (int col = lx; col <= rx; ++col) link[col] = "─";

            if (childX.size() == 1) {
                int cx = childX[0];
                if (cx == mx)     link[mx] = "│";
                else if (cx < mx) { link[cx] = "┌"; link[mx] = "┘"; }
                else              { link[mx] = "└"; link[cx] = "┐"; }
            } else {
                link[childX.front()] = "┌";
                link[childX.back()]  = "┐";
                for (size_t i = 1; i + 1 < childX.size(); ++i) {
                    link[childX[i]] = "┬";
                }
                if (mx == childX.front())      link[mx] = "├";
                else if (mx == childX.back())  link[mx] = "┤";
                else {
                    bool onChild = false;
                    for (size_t i = 1; i + 1 < childX.size(); ++i) {
                        if (childX[i] == mx) { onChild = true; break; }
                    }
                    link[mx] = onChild ? "┼" : "┴";
                }
            }
            return mx;
        };

        place(place, rootBox, 0, 0);

        for (size_t r = 0; r < grid.size(); ++r) {
            const auto& line = grid[r];
            size_t len = line.size();
            while (len > 0 && line[len - 1] == " ") --len;

            std::string out;
            for (size_t c = 0; c < len; ++c) out += line[c];
            PrintColored(os, out, levelColors[(r / 2) % 6]);
        }
    });
}

/**
 * @brief Sobrecarga por defecto de `PrintMultiwayTree` para paginas con `m_entries` y `m_children`.
 * @tparam TreeType Tipo del arbol B/B*.
 * @param tree Instancia del arbol a dibujar.
 * @param os Flujo de salida destino.
 */
template <typename TreeType>
void PrintMultiwayTree(const TreeType& tree, std::ostream& os = std::cout) {
    using PagePtr = decltype(tree.GetRoot());
    PrintMultiwayTree(
        tree,
        [](PagePtr p) {
            std::ostringstream ss;
            ss << "[";
            for (size_t i = 0; i < p->m_count; ++i) {
                if (i > 0) ss << ", ";
                ss << p->m_entries[i].getValue();
            }
            ss << "]";
            return ss.str();
        },
        [](PagePtr p) {
            std::vector<PagePtr> kids;
            if (!p->isLeaf()) {
                kids.reserve(p->m_count + 1);
                for (size_t i = 0; i <= p->m_count; ++i) {
                    if (p->m_children[i]) kids.push_back(p->m_children[i]);
                }
            }
            return kids;
        },
        os
    );
}

}

#endif
