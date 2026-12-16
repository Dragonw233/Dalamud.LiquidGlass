#include "Graphics/ShaderCompiler.h"
#include <cstdio>

namespace lg::gfx {

bool ShaderCompiler::CompileFromMemory(
    std::string_view sourceCode,
    const char* sourceName,
    const char* entryPoint,
    const char* targetProfile,
    Microsoft::WRL::ComPtr<ID3DBlob>& outBytecode,
    std::string& outError) noexcept
{
    UINT compileFlags = D3DCOMPILE_ENABLE_STRICTNESS;
#if defined(_DEBUG)
    compileFlags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#else
    compileFlags |= D3DCOMPILE_OPTIMIZATION_LEVEL3;
#endif

    Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;
    HRESULT hr = D3DCompile(
        sourceCode.data(),
        sourceCode.size(),
        sourceName,
        nullptr,
        nullptr,
        entryPoint,
        targetProfile,
        compileFlags,
        0,
        outBytecode.ReleaseAndGetAddressOf(),
        errorBlob.ReleaseAndGetAddressOf());

    if (FAILED(hr))
    {
        char header[160]{};
        std::snprintf(
            header,
            sizeof(header),
            "D3DCompile failed for %s [%s / %s] (HRESULT=0x%08X): ",
            sourceName ? sourceName : "<memory>",
            entryPoint ? entryPoint : "",
            targetProfile ? targetProfile : "",
            static_cast<unsigned int>(hr));

        outError = header;
        if (errorBlob && errorBlob->GetBufferPointer())
        {
            outError.append(
                static_cast<const char*>(errorBlob->GetBufferPointer()),
                errorBlob->GetBufferSize());
        }
        return false;
    }

    return true;
}

} // namespace lg::gfx
