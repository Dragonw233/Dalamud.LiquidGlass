#include "Layout/CommandBuffer.h"
#include <cstdio>

namespace lg::layout {

void CommandBufferReader::Fail(const char* reason) noexcept
{
    m_error = true;
    char buf[192]{};
    std::snprintf(buf, sizeof(buf), "Malformed command buffer at byte %u (cmd #%u): %s", m_cursor, m_readCount, reason);
    m_errorText = buf;
}

bool CommandBufferReader::Validate(std::string& outError) noexcept
{
    if (!m_data || m_size < sizeof(LGCommandBufferHeader))
    {
        Fail("buffer is null or smaller than LGCommandBufferHeader");
        outError = m_errorText;
        return false;
    }

    const auto* header = reinterpret_cast<const LGCommandBufferHeader*>(m_data);
    if (header->magic != LG_CMD_BUFFER_MAGIC)
    {
        Fail("bad magic (expected 'LGCB')");
        outError = m_errorText;
        return false;
    }

    if (header->version != LG_ABI_VERSION)
    {
        Fail("protocol version mismatch");
        outError = m_errorText;
        return false;
    }

    if (header->totalByteSize < sizeof(LGCommandBufferHeader) || header->totalByteSize > m_size)
    {
        Fail("declared totalByteSize exceeds supplied buffer");
        outError = m_errorText;
        return false;
    }

    m_declaredCount = header->commandCount;
    m_cursor        = static_cast<uint32_t>(sizeof(LGCommandBufferHeader));
    m_end           = header->totalByteSize;
    return true;
}

bool CommandBufferReader::Next(const LGCmdHeader*& outCmd) noexcept
{
    outCmd = nullptr;
    if (m_error || m_cursor >= m_end)
    {
        return false;
    }

    if (m_end - m_cursor < sizeof(LGCmdHeader))
    {
        Fail("truncated command header");
        return false;
    }

    const auto* cmd = reinterpret_cast<const LGCmdHeader*>(m_data + m_cursor);

    // 每条指令必须 8 字节对齐且长度不越界，杜绝 C# 端协议错误导致读越界崩溃游戏
    if (cmd->byteSize < sizeof(LGCmdHeader) || (cmd->byteSize & 7u) != 0u || cmd->byteSize > m_end - m_cursor)
    {
        Fail("invalid command byteSize");
        return false;
    }

    if (m_readCount >= m_declaredCount)
    {
        Fail("more commands than declared in header");
        return false;
    }

    m_cursor += cmd->byteSize;
    ++m_readCount;
    outCmd = cmd;
    return true;
}

} // namespace lg::layout
