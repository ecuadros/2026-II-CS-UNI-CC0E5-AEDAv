/**
 * @file demo_vector.cpp
 * @ingroup demos
 * @brief Vector, contenedor propio con mixins elegidos y condición de carrera.
 */

#include "demo_utils.h"

void DemoVector() {
    cout << styled(" █ Pruebas del contenedor Vector ").pure_black().bg_bright_yellow() << "\n\n";
    // Dejamos los archivos vacios para que TestContainer acumule (append)
    // el estado del container tras cada paso
    ofstream("vector.txt", ios::trunc).close();

    // Cada elemento es una pareja (valor, ref) que e guarda en un Node;
    // el constructor initializer_list arma el Vector inicial de una vez
    Vector<VectorAscTraits<TX>> vec({{0, 10}, {1, 11}, {2, 12}, {3, 13}, {4, 14}});
    TestContainer(vec, {{5, 15}, {6, 16}, {7, 17}, {8, 18}, {9, 19}}, "vector.txt");
    TestTraversal(vec, 5);

    ofstream("vector_str.txt", ios::trunc).close();
    Vector<VectorAscTraits<string>> strVec;
    TestContainer(strVec, {{"Hello", 1}, {"World", 2}}, "vector_str.txt");
    TestTraversal(strVec, "Hello");
}


// Callable
template <typename V, typename PrinterType>
concept IsCallableWith = requires(const V& v, PrinterType p) { v.call(p, std::cout); };
// Searchable
template <typename V, typename PredType, typename KeyType>
concept IsSearchableWith = requires(const V& v, PredType pred, const KeyType& key) { v.FirstThat(pred, key); };
// Applicable
template <typename V, typename MapperFunc>
concept IsApplicableWith = requires(V& v, MapperFunc f) { v.ApplyFunction(f); };
// Printable
template <typename V>
concept IsPrintable = requires(std::ostream& os, const V& v) { os << v; };

/** @brief Prueba un `Vector` de un tipo propio (requiere `<<`). */
void TestCustomVector() {
    BaseVector<VectorAscTraits<TX>, Callable, Applicable, Searchable, Reversible> 
        vec({{0, 10}, {1, 11}, {2, 12}, {3, 13}, {4, 14}});
    auto rev = vec.reversed();
    using RevView = decltype(rev);
    using Node    = typename RevView::Node;

    cout << "Si a continuación no hay mensajes de error, "
         << "el contenedor ajustó sus mixins a lo pedido por el cliente." << endl;

    // Validamos Callable
    static_assert(
        IsCallableWith<RevView, decltype(&PrintNode<Node>)>,
        "Test Fallido: RevView debería ser Callable."
    );

    // Validamos Searchable
    static_assert(
        IsSearchableWith<RevView, decltype(&IsGreaterThan<Node, TX>), TX>,
        "Test Fallido: RevView debería ser Searchable con claves TX."
    );

    // Verificamos que Applicable y Printable fallan exitosamente
    static_assert(
        !IsApplicableWith<RevView, decltype(&AddOne)>,
        "Test Fallido: RevView NO debería permitir ApplyFunction."
    );
    static_assert(
        !IsPrintable<RevView>,
        "Test Fallido: RevView NO debería conservar el comportamiento Printable."
    );
}


void DemoCustomContainer() {
    TestCustomVector();
}

// Insertamos muchos elementos (generados en un loop, no a mano)
// concurrentemente y comparamos cuantos deberian haber entrado contra
// cuantos entraron realmente. Si push_back no estuviera sincronizado
// (sin el mutex/lock_guard actual) esto perderia inserciones o crashearia;
// con el mutex protegiendo push_back/resize, deberia dar siempre 0 perdidas.
void DemoRaceCondition() {
    const size_t N = 200000;

    vector<pair<TX, Ref>> values(N);
    for (size_t i = 0; i < N; ++i)
        values[i] = {static_cast<TX>(i), static_cast<Ref>(i)};

    Vector<VectorAscTraits<TX>> vec;

    // Insercion concurrente: NThreads workers insertando en paralelo sobre
    // el mismo Vector, cada uno con un subconjunto entrelazado (stride)
    size_t n = values.size();
    vector<thread> workers;
    for (size_t t = 0; t < NThreads; ++t) {
        workers.emplace_back([&vec, &values, n, t](){
            for (size_t i = t; i < n; i += NThreads)
                vec.push_back(values[i].first, values[i].second);
        });
    }
    for (auto &worker : workers)
        worker.join();

    TXX expectedSum = 0;
    for (auto &v : values) expectedSum += v.first;

    TXX actualSum = 0;
    for (size_t i = 0; i < vec.size(); ++i) actualSum += vec[i].getValue();

    cout << "DemoRaceCondition: se esperaban " << N << " elementos, "
         << "el Vector quedo con " << vec.size() << endl;
    cout << "  suma esperada = " << expectedSum
         << ", suma obtenida = " << actualSum << endl;

    if (vec.size() != N || actualSum != expectedSum)
        cout << "  *** Race condition detectada: se perdieron inserciones (push_back / resize sin sincronizar) ***" << endl;
    else
        cout << "  No se perdio ningun elemento: el mutex de push_back/resize "
             << "sincroniza correctamente las inserciones concurrentes" << endl;
}
