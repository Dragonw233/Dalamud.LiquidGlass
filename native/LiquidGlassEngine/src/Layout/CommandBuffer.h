#pragma once

#include "LiquidGlassAPI.h"
#include <cstddef>
#include <cstdint>
#include <string>

namespace lg::layout {

// 零拷贝、带完整边界校验的扁平指令缓冲区只读游标。
// C# 端 CommandWriter 写入的二进制流在此被原地解释，不做任何堆分配。
class CommandBufferReader final
{
public:
    CommandBufferReader(const uint8_t* data, uint32_t byteSize) noexcept
        : m_data(data), m_size(byteSize)
    {
    }

    // 校验魔数 / 版本 / 总长度，并将游标定位到第一条指令
    bool Validate(std::string& outError) noexcept;

    // 读取下一条指令；返回 false 表示流结束或格式错误（通过 HasError 区分）
    bool Next(const LGCmdHeader*& outCmd) noexcept;

    bool               HasError() const noexcept { return m_error; }
    const std::string& GetError() const noexcept { return m_errorText; }
    uint32_t           GetDeclaredCommandCount() const noexcept { return m_declaredCount; }

    // 以强类型视图访问指令负载，同时校验 byteSize 足以容纳目标结构体
    template <typename T>
    static const T* As(const LGCmdHeader* cmd) noexcept
    {
        if (!cmd || cmd->byteSize < sizeof(T))
        {
            return nullptr;
        }
        return reinterpret_cast<const T*>(cmd);
    }

private:
    void Fail(const char* reason) noexcept;

    const uint8_t* m_data          = nullptr;
    uint32_t       m_size          = 0;
    uint32_t       m_cursor        = 0;
    uint32_t       m_end           = 0;
    uint32_t       m_declaredCount = 0;
    uint32_t       m_readCount     = 0;
    bool           m_error         = false;
    std::string    m_errorText;
};

} // namespace lg::layout
