#include "LiquidGlassAPI.h"
#include "Core/EngineContext.h"

#include <exception>

namespace {

lg::core::EngineContext& GetEngine() noexcept
{
    static lg::core::EngineContext s_engine;
    return s_engine;
}

} // namespace

LG_API int32_t LG_Initialize(const LGInitDesc* desc)
{
    if (!desc)
    {
        GetEngine().SetLastError("LG_Initialize called with null LGInitDesc pointer.");
        return LG_ERR_INVALID_ARG;
    }

    try
    {
        return GetEngine().Initialize(*desc);
    }
    catch (const std::exception& ex)
    {
        GetEngine().SetLastError(std::string("Unhandled C++ exception in LG_Initialize: ") + ex.what());
        return LG_ERR_INTERNAL_EXCEPTION;
    }
    catch (...)
    {
        GetEngine().SetLastError("Unknown C++ exception in LG_Initialize.");
        return LG_ERR_INTERNAL_EXCEPTION;
    }
}

LG_API void LG_Shutdown(void)
{
    try
    {
        GetEngine().Shutdown();
    }
    catch (...)
    {
    }
}

LG_API void LG_OnBeforeResize(void)
{
    try
    {
        GetEngine().OnBeforeResize();
    }
    catch (...)
    {
    }
}

LG_API int32_t LG_SetFontFamily(const wchar_t* familyNameUtf16)
{
    try
    {
        return GetEngine().SetFontFamily(familyNameUtf16);
    }
    catch (...)
    {
        return LG_ERR_INTERNAL_EXCEPTION;
    }
}

LG_API void LG_SetGlobalBlurRadius(float radiusMultiplier)
{
    try
    {
        GetEngine().SetGlobalBlurRadius(radiusMultiplier);
    }
    catch (...)
    {
    }
}

LG_API void LG_BeginFrame(const LGInputState* input)
{
    if (!input)
    {
        return;
    }

    try
    {
        GetEngine().BeginFrame(*input);
    }
    catch (...)
    {
    }
}

LG_API void LG_SubmitSdfRect(const LGSdfRectPrimitive* primitive)
{
    if (!primitive)
    {
        return;
    }

    try
    {
        GetEngine().SubmitSdfRect(*primitive);
    }
    catch (...)
    {
    }
}

LG_API void LG_SubmitGlassRect(const LGGlassRectPrimitive* primitive)
{
    if (!primitive)
    {
        return;
    }

    try
    {
        GetEngine().SubmitGlassRect(*primitive);
    }
    catch (...)
    {
    }
}

LG_API int32_t LG_EndFrame(LGFrameResult* outResult)
{
    if (!outResult)
    {
        return LG_ERR_INVALID_ARG;
    }

    try
    {
        return GetEngine().EndFrame(*outResult);
    }
    catch (const std::exception& ex)
    {
        GetEngine().SetLastError(std::string("Unhandled C++ exception in LG_EndFrame: ") + ex.what());
        return LG_ERR_INTERNAL_EXCEPTION;
    }
    catch (...)
    {
        GetEngine().SetLastError("Unknown C++ exception in LG_EndFrame.");
        return LG_ERR_INTERNAL_EXCEPTION;
    }
}

LG_API int32_t LG_ExecuteCommandBuffer(
    const LGInputState*   input,
    const uint8_t*        commandBuffer,
    uint32_t              commandBufferBytes,
    LGEventRecord*        outEvents,
    uint32_t              maxEvents,
    LGComputedNodeLayout* outLayouts,
    uint32_t              maxLayouts,
    LGFrameResult*        outResult)
{
    if (!input || !commandBuffer || !outResult)
    {
        return LG_ERR_INVALID_ARG;
    }

    try
    {
        return GetEngine().ExecuteCommandBuffer(
            *input, commandBuffer, commandBufferBytes,
            outEvents, maxEvents, outLayouts, maxLayouts, *outResult);
    }
    catch (const std::exception& ex)
    {
        GetEngine().SetLastError(std::string("Unhandled C++ exception in LG_ExecuteCommandBuffer: ") + ex.what());
        return LG_ERR_INTERNAL_EXCEPTION;
    }
    catch (...)
    {
        GetEngine().SetLastError("Unknown C++ exception in LG_ExecuteCommandBuffer.");
        return LG_ERR_INTERNAL_EXCEPTION;
    }
}

LG_API int32_t LG_IsInitialized(void)
{
    return GetEngine().IsInitialized() ? 1 : 0;
}

LG_API const char* LG_GetLastError(void)
{
    return GetEngine().GetLastError();
}
