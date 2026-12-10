#ifndef __HASH_TABLE_H__
#define __HASH_TABLE_H__

#include <cstddef>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

#include "mixins.h"
#include "GeneralContainer.h"
#include "AVLtree.h"

// Traits de un bucket: cada bucket es un AVL_Tree que reutiliza el mismo
// valor, referencia y comparador que la tabla.
template <typename Traits>
struct HashTableBucketTraits : public BinaryTreeTraits<typename Traits::value_type, typename Traits::Ref> {
    using value_type = typename Traits::value_type;
    using Ref        = typename Traits::Ref;
    using Compare    = typename Traits::Compare;
};

template <typename Traits, TX Dir>
class HashTableIterator;

// Traits propios de la tabla hash: reutiliza los nodos y recorridos del
// BinaryTree y agrega la funcion de dispersion. Como en MerkleTree, se
// combina con AscendingTraits/DescendingTraits para fijar el comparador.
template <typename T, typename _Ref, typename _Hash = std::hash<T>>
struct HashTableTraits : public BinaryTreeTraits<T, _Ref> {
    using Hash = _Hash;
};

template <typename T, typename _Ref, typename _Hash = std::hash<T>>
struct HashTableAscTraits : public AscendingTraits<T, _Ref>, public HashTableTraits<T, _Ref, _Hash> {
    using ForwardIterator  = HashTableIterator<HashTableAscTraits, 0>;
    using BackwardIterator = HashTableIterator<HashTableAscTraits, 1>;
};

template <typename T, typename _Ref, typename _Hash = std::hash<T>>
struct HashTableDescTraits : public DescendingTraits<T, _Ref>, public HashTableTraits<T, _Ref, _Hash> {
    using ForwardIterator  = HashTableIterator<HashTableDescTraits, 0>;
    using BackwardIterator = HashTableIterator<HashTableDescTraits, 1>;
};

// Recorre la tabla bucket por bucket; dentro de cada bucket usa el iterador
// in-order del AVL (directo o inverso segun Dir).
template <typename Traits, TX Dir>
class HashTableIterator : public GeneralIterator<HashTableIterator<Traits, Dir>, typename Traits::Node> {
public:
    using Node              = typename Traits::Node;
    using Bucket            = AVL_Tree<HashTableBucketTraits<Traits>>;
    using MySelf            = HashTableIterator<Traits, Dir>;
    using Parent            = GeneralIterator<MySelf, Node>;
    using BucketIterator    = std::conditional_t<Dir == 0,
                                                 typename Bucket::ForwardIterator,
                                                 typename Bucket::BackwardIterator>;
private:
    const Bucket*  m_pBuckets = nullptr;
    size_t         m_bucketCount = 0;
    size_t         m_bucket = 0;
    BucketIterator m_iter;

    // GeneralIterator compara por m_ptr; nullptr representa el final.
    void sync() {
        Parent::m_ptr = (m_pBuckets && m_iter != BucketIterator(nullptr)) ? &(*m_iter) : nullptr;
    }

    // Pasa al siguiente bucket no vacio en la direccion del recorrido.
    bool seekNextBucket() {
        while (true) {
            if constexpr (Dir == 0) {
                if (m_bucket + 1 >= m_bucketCount) return false;
                ++m_bucket;
                m_iter = m_pBuckets[m_bucket].begin();
            } else {
                if (m_bucket == 0) return false;
                --m_bucket;
                m_iter = m_pBuckets[m_bucket].rbegin();
            }
            if (m_iter != BucketIterator(nullptr)) return true;
        }
    }

public:
    HashTableIterator() : Parent(nullptr), m_iter(nullptr) {}

    HashTableIterator(const Bucket* buckets, size_t count)
        : Parent(nullptr), m_pBuckets(buckets), m_bucketCount(count), m_iter(nullptr) {
        if (!m_pBuckets || m_bucketCount == 0) return;

        if constexpr (Dir == 0) {
            for (m_bucket = 0; m_bucket < m_bucketCount; ++m_bucket) {
                m_iter = m_pBuckets[m_bucket].begin();
                if (m_iter != BucketIterator(nullptr)) { sync(); return; }
            }
        } else {
            m_bucket = m_bucketCount;
            while (m_bucket > 0) {
                --m_bucket;
                m_iter = m_pBuckets[m_bucket].rbegin();
                if (m_iter != BucketIterator(nullptr)) { sync(); return; }
            }
        }
    }

    MySelf& operator++() {
        if (!Parent::m_ptr) return *this;

        ++m_iter;
        if (m_iter != BucketIterator(nullptr)) {
            sync();
            return *this;
        }

        if (!seekNextBucket()) {
            Parent::m_ptr = nullptr;
            m_iter = BucketIterator(nullptr);
            return *this;
        }

        sync();
        return *this;
    }
};

template <typename Traits, template <typename> typename... Mixins>
class BaseHashTable;

template <typename Traits>
using HashTable = BaseHashTable<Traits, Callable, Applicable, Searchable, ReverseCallable, Printable, Readable>;

// Tabla hash con encadenamiento separado: cada bucket es un AVL_Tree.
// Si la clave ya existe, push_back/insert actualizan su referencia.
template <typename Traits, template <typename> typename... Mixins>
class BaseHashTable : public GeneralContainer<Traits, Mixins...> {
public:
    using MySelf = BaseHashTable;
    using Parent = GeneralContainer<Traits, Mixins...>;
    using typename Parent::value_type;
    using typename Parent::Ref;
    using typename Parent::Node;
    using typename Parent::NodePtr;
    using ForwardIterator   = typename Traits::ForwardIterator;
    using BackwardIterator  = typename Traits::BackwardIterator;
    using Compare           = typename Traits::Compare;
    using Hash              = typename Traits::Hash;
    using Bucket            = AVL_Tree<HashTableBucketTraits<Traits>>;

protected:
    using Parent::m_mutex;
    static constexpr size_t INITIAL_CAPACITY = 11;   // primo inicial
    static constexpr double MAX_LOAD_FACTOR  = 0.75; // umbral de rehash

    Bucket* m_buckets  = nullptr;
    size_t  m_capacity = 0;
    size_t  m_size     = 0;

    size_t indexOf(const value_type& value, size_t capacity) const {
        return Hash{}(value) % capacity;
    }

    static size_t nextPrime(size_t n);
    void resizeBuckets(size_t newCapacity); // asume m_mutex tomado
    bool internalInsert(const value_type& value, Ref ref);

public:
    BaseHashTable() = default;
    BaseHashTable(const BaseHashTable& another) { *this = another; }
    BaseHashTable(BaseHashTable&& another) noexcept { *this = std::move(another); }
    BaseHashTable(std::initializer_list<std::pair<value_type, Ref>> values) {
        for (const auto& v : values)
            push_back(v.first, v.second);
    }
    virtual ~BaseHashTable() { clear(); }

    BaseHashTable& operator=(const BaseHashTable& another);
    BaseHashTable& operator=(BaseHashTable&& another) noexcept;

    // Interfaz comun de contenedores + acceso tipo mapa.
    void push_back(const value_type& value, Ref ref) override { internalInsert(value, ref); }
    bool insert(const value_type& value, Ref ref) { return internalInsert(value, ref); }
    Ref& operator[](const value_type& key);

    void clear() override;
    size_t size() const {
        std::lock_guard lock(this->m_mutex);
        return m_size;
    }
    size_t capacity() const {
        std::lock_guard lock(this->m_mutex);
        return m_capacity;
    }
    double load_factor() const {
        std::lock_guard lock(this->m_mutex);
        return m_capacity ? static_cast<double>(m_size) / m_capacity : 0.0;
    }

    void rehash(size_t newCapacity) {
        std::lock_guard lock(this->m_mutex);
        resizeBuckets(newCapacity);
    }

    NodePtr findNodePtr(const value_type& value);
    bool contains(const value_type& value) { return findNodePtr(value) != nullptr; }
    Node& search(const value_type& value);
    Node remove(const value_type& value);

    ForwardIterator begin() const override { return ForwardIterator(m_buckets, m_capacity); }
    ForwardIterator end()   const override { return ForwardIterator(); }
    BackwardIterator rbegin() const { return BackwardIterator(m_buckets, m_capacity); }
    BackwardIterator rend()   const { return BackwardIterator(); }

    // Si la funcion modifica los valores, cambian las claves y sus hashes:
    // hay que reconstruir los buckets.
    template <typename Func, typename... Args>
    void ApplyFunction(Func func, Args&&... args) {
        std::lock_guard lock(this->m_mutex);
        Parent::ApplyFunction(func, std::forward<Args>(args)...);
        if (m_capacity) resizeBuckets(m_capacity);
    }

    template <typename Traits2, template <typename> typename... Mixins2>
    friend void print_hash_table(const BaseHashTable<Traits2, Mixins2...>& table);
};

template <typename Traits, template <typename> typename... Mixins>
auto BaseHashTable<Traits, Mixins...>::operator=(const BaseHashTable& another) -> BaseHashTable& {
    this->copy_from(another);
    return *this;
}

template <typename Traits, template <typename> typename... Mixins>
auto BaseHashTable<Traits, Mixins...>::operator=(BaseHashTable&& another) noexcept -> BaseHashTable& {
    this->move_from(another, [&]{
        m_buckets  = std::exchange(another.m_buckets, nullptr);
        m_capacity = std::exchange(another.m_capacity, 0);
        m_size     = std::exchange(another.m_size, 0);
    });
    return *this;
}

template <typename Traits, template <typename> typename... Mixins>
size_t BaseHashTable<Traits, Mixins...>::nextPrime(size_t n) {
    auto isPrime = [](size_t x) {
        if (x < 2) return false;
        for (size_t d = 2; d * d <= x; ++d)
            if (x % d == 0) return false;
        return true;
    };
    while (!isPrime(n)) ++n;
    return n;
}

template <typename Traits, template <typename> typename... Mixins>
void BaseHashTable<Traits, Mixins...>::clear() {
    std::lock_guard lock(this->m_mutex);
    delete[] m_buckets;
    m_buckets  = nullptr;
    m_capacity = 0;
    m_size     = 0;
}

template <typename Traits, template <typename> typename... Mixins>
void BaseHashTable<Traits, Mixins...>::resizeBuckets(size_t newCapacity) {
    if (newCapacity == 0) newCapacity = 1;

    Bucket* newBuckets = new Bucket[newCapacity];
    for (size_t i = 0; i < m_capacity; ++i)
        for (const auto& node : m_buckets[i])
            newBuckets[indexOf(node.getValue(), newCapacity)].push_back(node.getValue(), node.getRef());

    delete[] m_buckets;
    m_buckets  = newBuckets;
    m_capacity = newCapacity;
}

template <typename Traits, template <typename> typename... Mixins>
bool BaseHashTable<Traits, Mixins...>::internalInsert(const value_type& value, Ref ref) {
    std::lock_guard lock(this->m_mutex);
    if (m_capacity == 0) resizeBuckets(INITIAL_CAPACITY);

    auto index = indexOf(value, m_capacity);
    if (auto found = m_buckets[index].findNodePtr(value)) {
        found->ref() = ref;
        return false;
    }

    m_buckets[index].push_back(value, ref);
    ++m_size;

    if (static_cast<double>(m_size) / m_capacity > MAX_LOAD_FACTOR)
        resizeBuckets(nextPrime(m_capacity * 2));
    return true;
}

template <typename Traits, template <typename> typename... Mixins>
auto BaseHashTable<Traits, Mixins...>::operator[](const value_type& key) -> Ref& {
    auto nodeptr = findNodePtr(key);
    if (!nodeptr) throw std::runtime_error("HashTable::operator[]: clave no encontrada");
    return nodeptr->ref();
}

template <typename Traits, template <typename> typename... Mixins>
auto BaseHashTable<Traits, Mixins...>::findNodePtr(const value_type& value) -> NodePtr {
    std::lock_guard lock(this->m_mutex);
    if (m_capacity == 0) return nullptr;
    return m_buckets[indexOf(value, m_capacity)].findNodePtr(value);
}

template <typename Traits, template <typename> typename... Mixins>
auto BaseHashTable<Traits, Mixins...>::search(const value_type& value) -> Node& {
    auto nodeptr = findNodePtr(value);
    if (!nodeptr) throw std::out_of_range("HashTable::search: clave no encontrada");
    return *nodeptr;
}

template <typename Traits, template <typename> typename... Mixins>
auto BaseHashTable<Traits, Mixins...>::remove(const value_type& value) -> Node {
    std::lock_guard lock(this->m_mutex);
    static Node nullNode;
    if (m_capacity == 0) return nullNode;

    auto index = indexOf(value, m_capacity);
    if (!m_buckets[index].findNodePtr(value)) return nullNode;

    Node removed = m_buckets[index].remove(value);
    --m_size;
    return removed;
}

// Imprime la tabla y el AVL de cada bucket no vacio.
template <typename Traits, template <typename> typename... Mixins>
void print_hash_table(const BaseHashTable<Traits, Mixins...>& table) {
    std::lock_guard lock(table.m_mutex);
    std::cout << "HashTable (size = " << table.m_size
              << ", capacity = " << table.m_capacity;
    if (table.m_capacity)
        std::cout << ", load factor = "
                  << static_cast<double>(table.m_size) / table.m_capacity;
    std::cout << ")\n";

    if (!table.m_capacity) {
        std::cout << "La tabla esta vacia.\n";
        return;
    }

    for (size_t i = 0; i < table.m_capacity; ++i) {
        size_t count = 0;
        for (const auto& node : table.m_buckets[i]) { (void)node; ++count; }
        if (count == 0) continue;

        std::cout << "Bucket " << i << " (" << count << " nodo(s)): [";
        std::string sep;
        for (const auto& node : table.m_buckets[i]) {
            std::cout << sep << node;
            sep = ", ";
        }
        std::cout << "]\n";
        print_tree(table.m_buckets[i]);
    }
}

#endif // __HASH_TABLE_H__
