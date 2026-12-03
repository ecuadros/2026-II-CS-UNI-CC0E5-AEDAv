/** @file
 * Demo del árbol B+: pruebas genéricas, rangos, operaciones aleatorias, persistencia y concurrencia.
 */

#include "utils/generic_tests.h"

/** Prueba `lower_bound`, `upper_bound` y `range` del B+ contra un recorrido completo y sigue las hojas enlazadas. */
void TestBPlusRange() {
    PrintColor("TestBPlusRange");
    BPlusTreeOf<TX, std::less<TX>, 4> tree;
    std::mt19937 rng(99);
    std::vector<TX> keys(1500);
    std::iota(keys.begin(), keys.end(), 0);
    std::shuffle(keys.begin(), keys.end(), rng);
    for (TX k : keys)
        tree.insert(k * 3, k);
    Expect(tree.validate(), "B+: arbol invalido tras insertar");
    for (TX probe = -2; probe <= 4505; ++probe) {
        auto lo = tree.lower_bound(probe), hi = tree.upper_bound(probe);
        TX expectLo = probe <= 0 ? 0 : (probe + 2) / 3 * 3, expectHi = probe < 0 ? 0 : (probe / 3 + 1) * 3;
        Expect((expectLo > 4497) == (lo == std::as_const(tree).end()) && (expectLo > 4497 || (*lo).getValue() == expectLo),
               "B+: lower_bound incorrecto en " + std::to_string(probe));
        Expect((expectHi > 4497) == (hi == std::as_const(tree).end()) && (expectHi > 4497 || (*hi).getValue() == expectHi),
               "B+: upper_bound incorrecto en " + std::to_string(probe));
    }
    std::vector<TX> got;
    std::size_t visited = tree.range(100, 130, [&](const auto& node) { got.push_back(node.getValue()); });
    Expect(visited == 10 && got.front() == 102 && got.back() == 129 && std::is_sorted(got.begin(), got.end()),
           "B+: range(100,130) incorrecto");
    Expect(tree.range(5000, 6000, [](const auto&) {}) == 0 && tree.range(130, 100, [](const auto&) {}) == 0,
           "B+: range vacio incorrecto");
    std::cout << "  " << tree.leaf_count() << " hojas enlazadas, altura " << tree.height()
              << ", range(100,130) visito " << visited << " claves OK\n";
}

/** Inserta y elimina al azar comparando con un std::map y validando las invariantes cada cierto tiempo. */
template <std::size_t Order> void TestBPlusRandom() {
    BPlusTreeOf<TX, std::less<TX>, Order> tree;
    std::map<TX, Ref> model;
    std::mt19937 rng(Order);
    for (int i = 0; i < 20000; ++i) {
        TX key = rng() % 1500;
        if (rng() % 3) Expect(tree.insert(key, key * 2) == model.emplace(key, key * 2).second, "B+: insert difiere del modelo");
        else Expect(tree.remove(key) == (model.erase(key) > 0), "B+: remove difiere del modelo");
        if (i % 400 == 0) Expect(tree.validate(), "B+: invariantes rotas");
    }
    Expect(tree.validate() && tree.size() == model.size(), "B+: tamano difiere del modelo");
    auto expected = model.begin();
    for (auto&& node : tree) {
        Expect(node.getValue() == expected->first && node.getRef() == expected->second, "B+: recorrido difiere del modelo");
        ++expected;
    }
    auto reverse = model.rbegin();
    for (auto it = tree.rbegin(); it != tree.rend(); ++it, ++reverse)
        Expect((*it).getValue() == reverse->first, "B+: recorrido inverso difiere del modelo");
    for (auto& [key, ref] : model)
        Expect(tree.remove(key), "B+: no se pudo vaciar");
    Expect(tree.empty() && tree.validate() && tree.begin() == tree.end(), "B+: deberia quedar vacio");
    std::cout << "  orden " << Order << ": 20000 operaciones aleatorias contra std::map OK\n";
}

/** Persistencia del B+: texto, archivo, registros `id valor`, copia, move y texto inválido. */
void TestBPlusPersistence() {
    PrintColor("TestBPlusPersistence");
    BPlusTreeOf<TX> empty;
    BPlusTreeOf<TX, std::less<TX>, 3> small;
    BPlusTreeOf<TX, std::less<TX>, 5> big;
    for (TX k : {42}) small.insert(k, 7);
    std::mt19937 rng(5);
    for (int i = 0; i < 3000; ++i)
        big.insert(static_cast<TX>(rng() % 100000) - 50000, i);
    auto roundTrip = [](const auto& tree, const std::string& label) {
        std::stringstream text;
        text << tree;
        std::remove_cvref_t<decltype(tree)> loaded;
        text >> loaded;
        Expect(!text.fail() && Sorted(tree) == Sorted(loaded) && loaded.validate(), "B+ persistencia: " + label);
        tree.save("bplus_persist.txt");
        std::remove_cvref_t<decltype(tree)> fromFile;
        fromFile.load("bplus_persist.txt");
        tree.save_records("bplus_records.txt");
        std::remove_cvref_t<decltype(tree)> fromRecords;
        fromRecords.load_records("bplus_records.txt");
        std::remove("bplus_persist.txt");
        std::remove("bplus_records.txt");
        Expect(Sorted(tree) == Sorted(fromFile) && Sorted(tree) == Sorted(fromRecords) && fromFile.validate(),
               "B+ persistencia por archivo: " + label);
        std::cout << "  " << label << ": " << tree.size() << " elementos (texto, archivo y registros) OK\n";
    };
    roundTrip(empty, "vacio");
    roundTrip(small, "un elemento");
    roundTrip(big, "3000 aleatorios, orden 5");

    BPlusTreeOf<TX, std::less<TX>, 5> copy(big), moved(std::move(copy));
    Expect(Sorted(moved) == Sorted(big) && copy.empty() && moved.validate(), "B+: copia o move incorrectos");
    static_assert(NothrowMovable<BPlusTreeOf<TX>> && OptionalLookup<BPlusTreeOf<TX>> && RangeQueryable<BPlusTreeOf<TX>>);

    BPlusTreeOf<TX> keep{{1, 10}, {2, 20}};
    const auto before = Sorted(keep);
    for (const char* bad : {"", "[", "[(1,2)", "[(1,2),]", "(1,2)", "[(a,b)]", "basura"}) {
        std::istringstream in(bad);
        in >> keep;
        Expect(in.fail() && Sorted(keep) == before, std::string("B+: texto invalido mal manejado: ") + bad);
    }
    std::cout << "  texto invalido: falla y no modifica el arbol OK\n";
}

/** Concurrencia del B+: inserciones disjuntas, inserción disputada y escritores con lectores que recorren. */
void TestBPlusRace() {
    PrintColor("TestBPlusRace");
    const TX N = 50000;
    BPlusTreeOf<TX> tree;
    RunThreads(NThreads, [&](Int t) {
        for (TX i = t; i < N; i += NThreads)
            tree.insert(i, i);
    });
    Expect(tree.size() == static_cast<std::size_t>(N) && tree.validate(), "B+ race: se perdieron inserciones");
    std::cout << "  " << NThreads << " hilos insertan " << N << " claves disjuntas: ninguna perdida OK\n";

    BPlusTreeOf<TX> unique;
    std::atomic<int> winners{0};
    RunThreads(NThreads, [&](Int) {
        for (TX i = 0; i < 10000; ++i)
            if (unique.insert(i, i)) ++winners;
    });
    Expect(winners == 10000 && unique.size() == 10000 && unique.validate(), "B+ race: insert acepto duplicados");
    std::cout << "  insert disputado: exactamente un ganador por clave OK\n";

    const TX M = 4000;
    BPlusTreeOf<TX> mixed;
    for (TX i = 0; i < M; ++i)
        mixed.insert(i, i);
    std::atomic<Bool> stop{false};
    std::atomic<std::size_t> reads{0};
    std::vector<std::thread> readers;
    for (int r = 0; r < 2; ++r)
        readers.emplace_back([&] {
            while (!stop) {
                TX previous = std::numeric_limits<TX>::min();
                mixed.call([&](const auto& node) {
                    if (node.getValue() <= previous) std::terminate();
                    previous = node.getValue();
                });
                (void)mixed.range(100, 200, [](const auto&) {});
                ++reads;
            }
        });
    RunThreads(NThreads, [&](Int t) {
        for (TX i = t; i < M; i += NThreads)
            if (i % 2 == 0) mixed.remove(i);
            else mixed.insert(M + i, i);
    });
    stop = true;
    for (auto& th : readers)
        th.join();
    Expect(mixed.validate() && mixed.size() == static_cast<std::size_t>(M), "B+ race: estado final incorrecto");
    for (TX i = 0; i < M; ++i)
        Expect(mixed.contains(i) == (i % 2 == 1), "B+ race: contenido final incorrecto");
    std::cout << "  insert/remove concurrentes con " << reads << " recorridos de lectura OK\n";
}

void DemoBPlusTree() {
    PrintColor("DemoBPlusTree");
    BPlusTreeOf<TX> container;
    TestContainer(container, Values<BPlusTreeOf<TX>>{{5, 50}, {1, 10}, {4, 40}, {2, 20}, {7, 70}, {3, 30}, {9, 90}, {8, 80}},
                  "BPlusTree.txt");
    TestTraversal(container, "BPlusTree");
    TestVisualize(container, "BPlusTree");
    container.clear();
    TestGenericContainer(container, "BPlusTree_persist.txt");
    TestInvalidRead(container, "BPlusTree");
    BPlusTreeOf<TX> copyAndClear;
    TestCopyAndClear(copyAndClear, "BPlusTree");
    TestApplyFunction(container);

    PrintColor("DemoBPlusTree (enteros, orden 3)");
    BPlusTreeOf<TX, std::less<TX>, 3> tree;
    for (TX k = 1; k <= 20; ++k) {
        Expect(tree.insert(k, k * k), "B+: insert fallo");
        Expect(tree.validate(), "B+: invariantes rotas al insertar " + std::to_string(k));
    }
    Expect(!tree.insert(5, 0), "B+: acepto un duplicado");
    std::cout << "size = " << tree.size() << ", height = " << tree.height() << ", hojas = " << tree.leaf_count() << '\n';
    tree.print_tree(std::cout);
    for (TX k : {1, 2, 3, 20, 19, 10, 11, 12})
        Expect(tree.remove(k) && tree.validate(), "B+: remove fallo en " + std::to_string(k));
    std::cout << "Tras eliminar 8 claves:\n";
    tree.print_tree(std::cout);
    PrintColor(tree);

    TestBPlusRange();
    PrintColor("TestBPlusRandom");
    TestBPlusRandom<3>();
    TestBPlusRandom<4>();
    TestBPlusRandom<7>();
    TestBPlusPersistence();
    TestBPlusRace();
    DemoRaceCondition<BPlusTreeOf<TX>>("BPlusTree");
    std::cout << "BPlusTree: OK\n";
}
