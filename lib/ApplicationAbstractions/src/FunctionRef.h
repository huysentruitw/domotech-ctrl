#pragma once

#include <functional>
#include <memory>
#include <type_traits>
#include <utility>

// Non-owning reference to a callable, for callback parameters that are only invoked during the call.
// Unlike std::function it never allocates (std::function heap-allocates lambdas whose captures exceed
// its small internal buffer) and is two pointers in size. The referenced callable must outlive the
// FunctionRef, which always holds for a lambda passed directly as an argument.
template<typename Signature>
class FunctionRef;

template<typename R, typename... Args>
class FunctionRef<R(Args...)> final
{
public:
    template<typename F, typename = std::enable_if_t<
        !std::is_same_v<std::decay_t<F>, FunctionRef> && std::is_invocable_r_v<R, F&, Args...>>>
    FunctionRef(F&& callable) noexcept
        : m_callable(const_cast<void*>(static_cast<const void*>(std::addressof(callable))))
        , m_invoke([](void* callable, Args... args) -> R
            {
                return std::invoke(*static_cast<std::remove_reference_t<F>*>(callable), std::forward<Args>(args)...);
            })
    {
    }

    R operator()(Args... args) const
    {
        return m_invoke(m_callable, std::forward<Args>(args)...);
    }

private:
    void* m_callable;
    R (*m_invoke)(void*, Args...);
};
