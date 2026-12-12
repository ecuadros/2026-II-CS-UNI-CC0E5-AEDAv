/**
 * @file demo_common.h
 * @brief Helpers genericos y suites parametrizadas por etiqueta/concept para los demos.
 */

#ifndef __DEMO_COMMON_H__
#define __DEMO_COMMON_H__

#include <algorithm>
#include <cassert>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#include "../types.h"
#include "../containers/GeneralNode.h"
#include "../utilities/printcolored.h"
#include "demo_tags.h"

inline const TX NThreads = 5;

inline void AddOne(GeneralNode<TX>& node) {
    node.value() += 1;
}

template <typename T>
void AddX(GeneralNode<T>& node, T x) {
    node.value() += x;
}

inline void Square(GeneralNode<TX>& node) {
    node.value() *= node.value();
}

template <typename T>
void ModX(GeneralNode<T>& node, T x) {
    node.value() %= x;
}

template <typename Node, typename T>
bool IsGreaterThan(Node& node, T threshold) {
    return node.getValue() > threshold;
}

template <typename Node>
void PrintNode(Node& node, std::ostream& os) {
    os << node << " ";
}

/** @brief Verifica serializacion y deserializacion exacta (`<<` y `>>`) para contenedores ordenados/lineales. */
template <demo::StreamSerializable Container>
void VerifyRoundtrip(const Container& src, const std::string& filename, const std::string& label) {
    std::ostringstream before;
    before << src;

    {
        std::ofstream out(filename, std::ios::trunc);
        assert(out.is_open());
        out << src << "\n";
    }

    Container restored;
    {
        std::ifstream in(filename);
        assert(in.is_open());
        assert(static_cast<bool>(in >> restored));
    }

    std::ostringstream after;
    after << restored;
    assert(before.str() == after.str());
    std::cout << "Roundtrip [" << label << "] (" << filename << "): OK -> " << after.str() << std::endl;
}

/** @brief Verifica serializacion `.txt` como multiset (independiente del orden de insercion, ideal para RTree). */
template <demo::StreamSerializable Container>
void VerifyMultisetRoundtrip(const Container& src, const std::string& filename, const std::string& label) {
    std::vector<std::string> expected;
    for (const auto& entry : src) {
        std::ostringstream itemSs;
        itemSs << entry;
        expected.push_back(itemSs.str());
    }
    std::sort(expected.begin(), expected.end());

    {
        std::ofstream out(filename, std::ios::trunc);
        assert(out.is_open());
        out << src << "\n";
    }

    Container restored;
    {
        std::ifstream in(filename);
        assert(in.is_open());
        assert(static_cast<bool>(in >> restored));
    }

    std::vector<std::string> actual;
    for (const auto& entry : restored) {
        std::ostringstream itemSs;
        itemSs << entry;
        actual.push_back(itemSs.str());
    }
    std::sort(actual.begin(), actual.end());

    assert(expected == actual);
    std::cout << "Roundtrip multiset [" << label << "] (" << filename << "): OK (" << actual.size() << " elementos)" << std::endl;
}

/** @brief Despacho generico de persistencia segun etiqueta (`SequenceTag`, `OrderedTreeTag`, `SpatialTreeTag`, `GraphTag`). */
template <demo::StreamSerializable Container>
void TestPersistenceByTag(const Container& src, const std::string& filename, const std::string& label) {
    using Tag = demo::ContainerTagT<Container>;
    if constexpr (std::is_same_v<Tag, demo::SpatialTreeTag>) {
        VerifyMultisetRoundtrip(src, filename, label);
    } else if constexpr (std::is_same_v<Tag, demo::GraphTag>) {
        {
            std::ofstream out(filename, std::ios::trunc);
            assert(out.is_open());
            out << src << "\n";
        }
        Container restored;
        {
            std::ifstream in(filename);
            assert(in.is_open());
            assert(static_cast<bool>(in >> restored));
        }
        assert(restored.equals(src));
        std::cout << "Roundtrip [" << label << "] (" << filename << "): OK" << std::endl;
    } else {
        VerifyRoundtrip(src, filename, label);
    }
}

/** @brief Prueba generica de insercion concurrente multihilo para contenedores compatibles. */
template <demo::ConcurrentInsertable TreeContainer>
void TestConcurrentInsertByTag(TreeContainer& container, size_t numThreads, size_t itemsPerThread, const std::string& label) {
    using ValueT = typename TreeContainer::value_type;
    std::vector<std::thread> workers;
    for (size_t t = 0; t < numThreads; ++t) {
        workers.emplace_back([&container, t, itemsPerThread]() {
            for (size_t k = 0; k < itemsPerThread; ++k) {
                const ValueT val = static_cast<ValueT>(t * 1000 + k);
                container.insert(val, static_cast<Ref>(val));
            }
        });
    }
    for (auto& w : workers) w.join();

    const size_t expected = numThreads * itemsPerThread;
    assert(container.size() == expected);
    if constexpr (demo::BalancedTreeLike<TreeContainer>) {
        assert(container.isBalanced());
    }
    std::cout << "Concurrencia [" << label << "] (" << numThreads << " hilos x "
              << itemsPerThread << " elementos): " << container.size() << " OK" << std::endl;
}

template <typename Container>
void InsertElements(Container& container,
                    const std::vector<std::pair<typename Container::value_type, Ref>>& values) {
    for (const auto& v : values)
        container.push_back(v.first, v.second);
}

template <typename Container>
void TestContainer(Container& container,
                   const std::vector<std::pair<typename Container::value_type, Ref>>& values,
                   const std::string& filename) {
    InsertElements(container, values);

    std::cout << "Container using operator<<: ";
    std::cout << container << std::endl;

    std::ofstream of(filename, std::ios::app);
    of << container << std::endl;
    of.close();

    std::cout << "Container using cout directly: ";
    std::cout << container << std::endl;
}

template <typename Container>
void TestTraversal(Container& container) {
    using Node = typename Container::Node;

    std::cout << "Forward traversal:  [";
    container.call(PrintNode<Node>, std::cout);
    std::cout << "]" << std::endl;

    std::cout << "Backward traversal: [";
    container.rcall(PrintNode<Node>, std::cout);
    std::cout << "]" << std::endl;

    if (!container.empty()) {
        auto threshold = (*container.begin()).getValue();
        try {
            Node& found = container.FirstThat(IsGreaterThan<Node, decltype(threshold)>, threshold);
            std::cout << "FirstThat (primer valor > " << threshold << "): " << found << std::endl;
        } catch (const std::exception& e) {
            std::cout << "FirstThat: ningun valor es mayor que " << threshold << " (" << e.what() << ")" << std::endl;
        }
    }
}

template <typename Container>
void TestForwardTraversal(Container& container, const std::string& label = "LinkedList") {
    using Node = typename Container::Node;

    std::cout << "Recorrido call (" << label << "): [";
    container.call(PrintNode<Node>, std::cout);
    std::cout << "]" << std::endl;

    std::cout << "Recorrido con iteradores (" << label << "): [";
    for (auto&& node : container)
        std::cout << node << " ";
    std::cout << "]" << std::endl;

    if (container.begin() != container.end()) {
        auto threshold = (*container.begin()).getValue();
        try {
            Node& found = container.FirstThat(IsGreaterThan<Node, decltype(threshold)>, threshold);
            std::cout << "FirstThat (primer valor > " << threshold << "): " << found << std::endl;
        } catch (const std::exception& e) {
            std::cout << "FirstThat: ningun valor es mayor que " << threshold << " (" << e.what() << ")" << std::endl;
        }
    }
}

template <demo::OrderedTreeLike TreeContainer>
void DisplayTreeMetrics(const TreeContainer& tree) {
    std::cout << "  -> Altura: " << tree.height();
    if constexpr (demo::BalancedTreeLike<TreeContainer>) {
        std::cout << " | Balanceado: " << std::boolalpha << tree.isBalanced();
    }
    std::cout << " | Total nodos: " << tree.size() << std::endl;
}

#endif
