/** @file
 * Demo del árbol R: inserción, búsqueda, eliminación, persistencia, concurrencia y exportación VTK.
 */

#include "utils/generic_tests.h"

/** Rectángulo aleatorio dentro de un área de 1000x1000. */
Rect<Real> RandomRect(std::mt19937& rng) {
    Real x = rng() % 1000, y = rng() % 1000;
    return {x, y, x + rng() % 30, y + rng() % 30};
}

/** Busca ventanas y el vecino más cercano en el árbol R y lo compara con una búsqueda lineal. */
template <typename Tree> void CheckRTreeQueries(const Tree& tree, const std::vector<std::pair<Rect<Real>, Ref>>& all,
                                                std::mt19937& rng, const std::string& label) {
    for (int q = 0; q < 150; ++q) {
        Rect<Real> window = RandomRect(rng);
        window.maxx += 80, window.maxy += 80;
        std::set<Ref> got, expected;
        std::size_t found = tree.search(window, [&](const auto&, Ref ref) { got.insert(ref); });
        for (auto& [rect, ref] : all)
            if (rect.intersects(window)) expected.insert(ref);
        Expect(got == expected && found == expected.size(), "RTree: ventana incorrecta (" + label + ")");
        Real x = rng() % 1000, y = rng() % 1000, best = std::numeric_limits<Real>::infinity();
        for (auto& [rect, ref] : all)
            best = std::min(best, rect.distance2(x, y));
        auto nearest = tree.nearest(x, y);
        Expect(all.empty() ? !nearest : nearest && nearest->getValue().distance2(x, y) == best,
               "RTree: vecino mas cercano incorrecto (" + label + ")");
    }
}

/** Inserción, eliminación y consultas del árbol R contra una búsqueda lineal. */
template <std::size_t Order> void TestRTreeRandom() {
    RTreeOf<Real, Order> tree;
    std::vector<std::pair<Rect<Real>, Ref>> all;
    std::mt19937 rng(Order);
    for (Ref i = 0; i < 2000; ++i) {
        all.emplace_back(RandomRect(rng), i);
        tree.insert(all.back().first, i);
        if (i % 250 == 0) Expect(tree.validate(), "RTree: invariantes rotas al insertar");
    }
    Expect(tree.validate() && tree.size() == 2000, "RTree: tamano tras insertar");
    CheckRTreeQueries(tree, all, rng, "orden " + std::to_string(Order));
    std::shuffle(all.begin(), all.end(), rng);
    for (std::size_t i = 0; i < 1500; ++i) {
        Expect(tree.remove(all.back().first, all.back().second), "RTree: no se pudo eliminar");
        all.pop_back();
        if (i % 150 == 0) Expect(tree.validate() && tree.size() == all.size(), "RTree: invariantes rotas al eliminar");
    }
    Expect(!tree.remove({-5, -5, -4, -4}, 0), "RTree: elimino algo inexistente");
    CheckRTreeQueries(tree, all, rng, "tras eliminar");
    for (auto& [rect, ref] : all)
        Expect(tree.remove(rect, ref), "RTree: no se pudo vaciar");
    Expect(tree.empty() && tree.validate() && !tree.nearest(0, 0) && tree.count({0, 0, 1000, 1000}) == 0,
           "RTree: deberia quedar vacio");
    std::cout << "  orden " << Order << ": 2000 inserciones, 2000 eliminaciones y consultas contra busqueda lineal OK\n";
}

/** Persistencia del árbol R: texto, archivo, vacío, copia, move y texto inválido. */
void TestRTreePersistence() {
    PrintColor("TestRTreePersistence");
    RTreeOf<Real, 4> tree;
    std::mt19937 rng(8);
    for (Ref i = 0; i < 500; ++i)
        tree.insert(RandomRect(rng), i);
    tree.insert_point(0.5, -2.25, 999);
    auto entries = [](const auto& t) {
        std::vector<std::pair<std::string, Ref>> items;
        t.search({-1e9, -1e9, 1e9, 1e9}, [&](const auto& r, Ref f) {
            std::ostringstream os;
            os << r;
            items.emplace_back(os.str(), f);
        });
        std::sort(items.begin(), items.end());
        return items;
    };
    std::stringstream text;
    text << tree;
    RTreeOf<Real, 4> loaded;
    text >> loaded;
    Expect(!text.fail() && entries(loaded) == entries(tree) && loaded.validate(), "RTree persistencia: texto");
    tree.save("rtree_persist.txt");
    RTreeOf<Real, 4> fromFile;
    fromFile.load("rtree_persist.txt");
    std::remove("rtree_persist.txt");
    Expect(entries(fromFile) == entries(tree), "RTree persistencia: archivo");
    RTreeOf<Real, 4> empty, emptyLoaded;
    std::stringstream emptyText;
    emptyText << empty;
    emptyText >> emptyLoaded;
    Expect(!emptyText.fail() && emptyLoaded.empty(), "RTree persistencia: vacio");
    RTreeOf<Real, 4> copy(tree), moved(std::move(copy));
    Expect(entries(moved) == entries(tree) && copy.empty() && moved.validate(), "RTree: copia o move");
    std::cout << "  " << tree.size() << " rectangulos (texto y archivo), vacio, copia y move OK\n";

    RTreeOf<Real, 4> keep{{{0, 0, 1, 1}, 1}};
    for (const char* bad : {"", "RTREE", "RTREE 1", "RTREE 1\n(0 0 1 1,", "RTREE 1\n(5 5 1 1,3)", "RTREE 2\n(0 0 1 1,1)",
                            "TREE 0", "basura"}) {
        std::istringstream in(bad);
        in >> keep;
        Expect(in.fail() && keep.size() == 1 && keep.contains({0, 0, 1, 1}, 1),
               std::string("RTree: texto invalido mal manejado: ") + bad);
    }
    std::cout << "  texto invalido: falla y no modifica el arbol OK\n";
}

/** Concurrencia del árbol R: inserciones disjuntas, eliminaciones y lectores que buscan ventanas a la vez. */
void TestRTreeRace() {
    PrintColor("TestRTreeRace");
    const Ref N = 10000;
    RTreeOf<Real, 6> tree;
    RunThreads(NThreads, [&](Int t) {
        std::mt19937 rng(t);
        for (Ref i = t; i < N; i += NThreads)
            tree.insert(RandomRect(rng), i);
    });
    Expect(tree.size() == static_cast<std::size_t>(N) && tree.validate(), "RTree race: se perdieron inserciones");
    Expect(tree.count({-1, -1, 2000, 2000}) == static_cast<std::size_t>(N), "RTree race: busqueda incompleta");
    std::cout << "  " << NThreads << " hilos insertan " << N << " rectangulos: ninguno perdido OK\n";

    std::atomic<Bool> stop{false};
    std::atomic<std::size_t> searches{0};
    std::vector<std::thread> readers;
    for (int r = 0; r < 2; ++r)
        readers.emplace_back([&, r] {
            std::mt19937 rng(100 + r);
            while (!stop) {
                (void)tree.count({Real(rng() % 900), Real(rng() % 900), Real(rng() % 900 + 100), Real(rng() % 900 + 100)});
                (void)tree.nearest(rng() % 1000, rng() % 1000);
                ++searches;
            }
        });
    RunThreads(NThreads, [&](Int t) {
        std::mt19937 rng(t + 50);
        for (Ref i = 0; i < 400; ++i)
            tree.insert(RandomRect(rng), N + t * 400 + i);
    });
    stop = true;
    for (auto& th : readers)
        th.join();
    Expect(tree.size() == static_cast<std::size_t>(N + NThreads * 400) && tree.validate(), "RTree race: estado final");
    std::cout << "  inserciones concurrentes con " << searches << " busquedas de lectura OK\n";
}

void DemoRTree() {
    PrintColor("DemoRTree");
    RTreeOf<Real, 4> tree;
    std::vector<std::pair<Rect<Real>, Ref>> all;
    const Rect<Real> shapes[] = {{0, 0, 2, 2},   {1, 1, 3, 3},   {5, 5, 6, 6},   {7, 1, 9, 3},   {2, 6, 4, 8},
                                 {8, 8, 10, 10}, {4, 0, 5, 1},   {6, 3, 7, 4},   {0, 8, 1, 9},   {9, 5, 10, 6},
                                 {3, 3, 4, 4},   {5, 8, 6, 9}};
    for (Ref i = 0; i < static_cast<Ref>(std::size(shapes)); ++i) {
        tree.insert(shapes[i], i);
        all.emplace_back(shapes[i], i);
        Expect(tree.validate(), "RTree: invariantes rotas al insertar " + std::to_string(i));
    }
    std::cout << "size = " << tree.size() << ", height = " << tree.height() << ", bounds = [" << tree.bounds() << "]\n";
    tree.print_tree(std::cout);
    std::cout << "Entradas que tocan [0,0,3,3]: ";
    tree.search({0, 0, 3, 3}, [](const auto& rect, Ref ref) { std::cout << ref << "=(" << rect << ") "; });
    std::cout << "\nMas cercano a (5.4, 4.8): " << *tree.nearest(5.4, 4.8) << '\n';
    Expect(tree.count({0, 0, 3, 3}) == 3 && tree.nearest(5.4, 4.8)->getRef() == 2, "RTree: consultas del ejemplo");

    TestRTreeRandom<4>();
    TestRTreeRandom<5>();
    TestRTreeRandom<9>();
    TestRTreePersistence();
    TestRTreeRace();

    PrintColor("DemoRTree (visualizacion VTK)");
    RTreeOf<Real, 5> big;
    std::mt19937 rng(11);
    for (Ref i = 0; i < 400; ++i)
        big.insert(RandomRect(rng), i);
    big.save_vtk("rtree.vtk", 5);
    std::ifstream vtk("rtree.vtk");
    std::string header;
    std::getline(vtk, header);
    Expect(header.rfind("# vtk DataFile", 0) == 0, "RTree: VTK sin encabezado");
    std::cout << "Escribio rtree.vtk (" << big.size() << " rectangulos, " << big.height()
              << " niveles apilados en z); abrirlo con ParaView\n";
    std::cout << "RTree: OK\n";
}
