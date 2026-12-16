#pragma once

#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <string>
#include <string_view>

namespace lg::gfx {

class ShaderCompiler final
{
public:
    static bool CompileFromMemory(
        std::string_view sourceCode,
        const char* sourceName,
        const char* entryPoint,
        const char* targetProfile,
        Microsoft::WRL::ComPtr<ID3DBlob>& outBytecode,
        std::string& outError) noexcept;
};

} // namespace lg::gfx
