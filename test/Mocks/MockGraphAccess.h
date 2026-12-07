#pragma once

#include <IGraphAccess.h>

class MockGraphAccess final : public IGraphAccess
{
public:
    void RunWithGraphLocked(FunctionRef<void()> action) noexcept override
    {
        m_locked = true;
        action();
        m_locked = false;
    }

    bool IsLocked() const noexcept { return m_locked; }

private:
    bool m_locked = false;
};
