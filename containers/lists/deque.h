/**
 * @file deque.h
 * @ingroup lists
 * @brief Deque sobre la lista doble, y `Queue` / `Stack` construidos sobre el deque.
 */

#ifndef __DEQUE_H__
#define __DEQUE_H__
#include <utility>
#include "double_linked_list.h"
#include "../core/mixins.h"

/** @brief Rasgos del deque: los de la lista doble. */
template <typename T>
struct DequeTraits : public AscendingTraits<T>, public DoubleLinkedListTraits<T> {};

template <typename Traits, template <typename> typename... Mixins>
class BaseDeque;

/** @brief Deque con sus mixins (sin `Applicable`: no se reordena). */
template <typename Traits>
using Deque = BaseDeque<Traits, Callable, Searchable, Reversible, Printable, Readable>;

/**
 * @brief Cola de dos extremos: insertar y sacar por delante y por detrás en O(1).
 * @tparam Traits `DequeTraits<T>`.
 * @tparam Mixins Mixins del contenedor.
 */
template <typename Traits, template <typename> typename... Mixins>
class BaseDeque : public BaseDoubleLinkedList<Traits, Mixins...> {
public:
    using Parent = BaseDoubleLinkedList<Traits, Mixins...>;
    using List   = BaseLinkedList<Traits, Mixins...>;
    using typename List::value_type;
    using typename List::Node;
    using typename List::NodePtr;
protected:
    using List::m_pRoot;
    using List::m_pTail;
    using List::m_mutex;
    size_t m_size = 0;

public:
    BaseDeque() = default;
    BaseDeque(const BaseDeque& other) { this->copy_from(other); }
    BaseDeque(BaseDeque&& other) noexcept { *this = std::move(other); }
    BaseDeque& operator=(const BaseDeque& other) {
        this->copy_from(other);
        return *this;
    }
    BaseDeque& operator=(BaseDeque&& other) noexcept {
        this->move_from(other, [&] {
            m_pRoot = std::exchange(other.m_pRoot, nullptr);
            m_pTail = std::exchange(other.m_pTail, nullptr);
            m_size  = std::exchange(other.m_size, 0);
        });
        return *this;
    }

    /** @brief Inserta al final. */
    void push_back(const value_type& value, Ref ref = 0) override {
        std::lock_guard lock(m_mutex);
        List::push_back(value, ref);
        ++m_size;
    }
    /** @brief Inserta al inicio. */
    void push_front(const value_type& value, Ref ref = 0);
    /** @brief Saca el primero; si está vacío devuelve un nodo vacío. */
    Node pop_front();
    /** @brief Saca el último; si está vacío devuelve un nodo vacío. */
    Node pop_back();

    Node& front() { return *m_pRoot; }
    Node& back()  { return *m_pTail; }

    size_t size() const { std::lock_guard lock(m_mutex); return m_size; }

    void clear() override {
        std::lock_guard lock(m_mutex);
        List::clear();
        m_size = 0;
    }
};

template <typename Traits, template <typename> typename... Mixins>
void BaseDeque<Traits, Mixins...>::push_front(const value_type& value, Ref ref) {
    std::lock_guard lock(m_mutex);
    NodePtr node = new Node(value, ref, m_pRoot);
    if (m_pRoot) m_pRoot->m_pPrev = node;
    else         m_pTail = node;
    m_pRoot = node;
    ++m_size;
}

template <typename Traits, template <typename> typename... Mixins>
auto BaseDeque<Traits, Mixins...>::pop_front() -> Node {
    std::lock_guard lock(m_mutex);
    if (!m_pRoot) return Node();
    NodePtr old = m_pRoot;
    Node result(old->getValue(), old->getRef(), nullptr);
    m_pRoot = old->m_pNext;
    if (m_pRoot) m_pRoot->m_pPrev = nullptr;
    else         m_pTail = nullptr;
    delete old;
    --m_size;
    return result;
}

template <typename Traits, template <typename> typename... Mixins>
auto BaseDeque<Traits, Mixins...>::pop_back() -> Node {
    std::lock_guard lock(m_mutex);
    if (!m_pTail) return Node();
    NodePtr old = m_pTail;
    Node result(old->getValue(), old->getRef(), nullptr);
    m_pTail = old->m_pPrev;
    if (m_pTail) m_pTail->m_pNext = nullptr;
    else         m_pRoot = nullptr;
    delete old;
    --m_size;
    return result;
}

template <typename Traits, template <typename> typename... Mixins>
class BaseQueue;

/** @brief Cola (FIFO) con sus mixins. */
template <typename Traits>
using Queue = BaseQueue<Traits, Callable, Printable, Readable>;

/**
 * @brief Cola FIFO: entra por detrás y sale por delante. Usa un `Deque` por dentro.
 */
template <typename Traits, template <typename> typename... Mixins>
class BaseQueue : public GeneralContainer<Traits, Mixins...> {
public:
    using Parent = GeneralContainer<Traits, Mixins...>;
    using typename Parent::value_type;
    using typename Parent::Node;
    using typename Parent::ForwardIterator;
protected:
    using Parent::m_mutex;
    Deque<Traits> m_data;
public:
    BaseQueue() = default;
    BaseQueue(const BaseQueue& other) { this->copy_from(other); }
    BaseQueue(BaseQueue&& other) noexcept { *this = std::move(other); }
    BaseQueue& operator=(const BaseQueue& other) {
        this->copy_from(other);
        return *this;
    }
    BaseQueue& operator=(BaseQueue&& other) noexcept {
        this->move_from(other, [&] { m_data = std::move(other.m_data); });
        return *this;
    }

    /** @brief Encola al final. */
    void push_back(const value_type& value, Ref ref = 0) override {
        std::lock_guard lock(m_mutex);
        m_data.push_back(value, ref);
    }
    /** @brief Desencola el primero. */
    auto pop() { std::lock_guard lock(m_mutex); return m_data.pop_front(); }
    auto& front() { return m_data.front(); }
    size_t size() const { return m_data.size(); }
    void clear() override { std::lock_guard lock(m_mutex); m_data.clear(); }

    ForwardIterator begin() const override { return m_data.begin(); }
    ForwardIterator end()   const override { return m_data.end(); }
};

template <typename Traits, template <typename> typename... Mixins>
class BaseStack;

/** @brief Pila (LIFO) con sus mixins. */
template <typename Traits>
using Stack = BaseStack<Traits, Callable, Printable, Readable>;

/**
 * @brief Pila LIFO: entra y sale por detrás (el tope). Usa un `Deque` por dentro.
 */
template <typename Traits, template <typename> typename... Mixins>
class BaseStack : public GeneralContainer<Traits, Mixins...> {
public:
    using Parent = GeneralContainer<Traits, Mixins...>;
    using typename Parent::value_type;
    using typename Parent::Node;
    using typename Parent::ForwardIterator;
protected:
    using Parent::m_mutex;
    Deque<Traits> m_data;
public:
    BaseStack() = default;
    BaseStack(const BaseStack& other) { this->copy_from(other); }
    BaseStack(BaseStack&& other) noexcept { *this = std::move(other); }
    BaseStack& operator=(const BaseStack& other) {
        this->copy_from(other);
        return *this;
    }
    BaseStack& operator=(BaseStack&& other) noexcept {
        this->move_from(other, [&] { m_data = std::move(other.m_data); });
        return *this;
    }

    /** @brief Apila en el tope. */
    void push_back(const value_type& value, Ref ref = 0) override {
        std::lock_guard lock(m_mutex);
        m_data.push_back(value, ref);
    }
    /** @brief Desapila el tope. */
    auto pop() { std::lock_guard lock(m_mutex); return m_data.pop_back(); }
    auto& top() { return m_data.back(); }
    size_t size() const { return m_data.size(); }
    void clear() override { std::lock_guard lock(m_mutex); m_data.clear(); }

    ForwardIterator begin() const override { return m_data.begin(); }
    ForwardIterator end()   const override { return m_data.end(); }
};

#endif // __DEQUE_H__
