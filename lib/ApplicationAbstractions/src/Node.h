#pragma once

#include "Pin.h"

#include <cstddef>
#include <iterator>
#include <memory>
#include <span>
#include <string>
#include <vector>

class WeakPinView final
{
public:
    class Iterator final
    {
    public:
        using iterator_category = std::input_iterator_tag;
        using value_type = std::weak_ptr<Pin>;
        using difference_type = std::ptrdiff_t;
        using pointer = void;
        using reference = std::weak_ptr<Pin>;

        explicit Iterator(const std::shared_ptr<Pin>* pin) noexcept : m_pin(pin) {}

        std::weak_ptr<Pin> operator*() const noexcept { return *m_pin; }
        Iterator& operator++() noexcept { ++m_pin; return *this; }
        bool operator==(const Iterator& other) const noexcept = default;

    private:
        const std::shared_ptr<Pin>* m_pin;
    };

    explicit WeakPinView(std::span<const std::shared_ptr<Pin>> pins) noexcept : m_pins(pins) {}

    std::size_t size() const noexcept { return m_pins.size(); }
    bool empty() const noexcept { return m_pins.empty(); }
    std::weak_ptr<Pin> operator[](std::size_t index) const noexcept { return m_pins[index]; }
    std::weak_ptr<Pin> back() const noexcept { return m_pins.back(); }

    Iterator begin() const noexcept { return Iterator(m_pins.data()); }
    Iterator end() const noexcept { return Iterator(m_pins.data() + m_pins.size()); }

private:
    std::span<const std::shared_ptr<Pin>> m_pins;
};

class Node
{
public:
    const std::string& GetId() const noexcept { return m_id; }

    WeakPinView GetInputPins() const noexcept
    {
        return WeakPinView(m_inputPins);
    }

    WeakPinView GetOutputPins() const noexcept
    {
        return WeakPinView(m_outputPins);
    }

protected:
    std::vector<std::shared_ptr<Pin>> m_inputPins;
    std::vector<std::shared_ptr<Pin>> m_outputPins;

    void SetId(std::string_view id) noexcept
    {
        m_id = std::string(id);
    }

private:
    std::string m_id;
};
