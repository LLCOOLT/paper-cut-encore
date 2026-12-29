// The functions of Windows that a replay's video is made with (extern/paper_cut/settings/features/video_encoder_mf.cpp).
// Windows' "N" editions come without them, and a program that has them in its import table does not even start there. So
// they are looked up when a video is made; without them the export writes its pictures one by one, as on such a Windows
// it says it does.
#ifdef _WIN32
// The console's intrinsics are macros here, and Windows' headers have functions of the same names.
#undef __crc32b
#undef __crc32h
#undef __crc32w
#undef __crc32d
#undef __crc32cb
#undef __crc32ch
#undef __crc32cw
#undef __crc32cd
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

namespace {

template <typename Function> Function* Find(const wchar_t* library, const char* name) {
    const HMODULE module = LoadLibraryExW(library, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return module == nullptr ? nullptr : reinterpret_cast<Function*>(reinterpret_cast<void*>(GetProcAddress(module, name)));
}

const wchar_t PLATFORM[] = L"mfplat.dll", WRITER[] = L"mfreadwrite.dll";

}  // namespace

#define PCE_LOOK_UP(library, name, ...)                             \
    static decltype(&::name) const s_Function = Find<decltype(::name)>(library, #name); \
    return s_Function == nullptr ? E_NOTIMPL : s_Function(__VA_ARGS__)

extern "C" {

HRESULT WINAPI MFStartup(ULONG version, DWORD flags) { PCE_LOOK_UP(PLATFORM, MFStartup, version, flags); }
HRESULT WINAPI MFShutdown() { PCE_LOOK_UP(PLATFORM, MFShutdown); }
HRESULT WINAPI MFCreateMediaType(IMFMediaType** type) { PCE_LOOK_UP(PLATFORM, MFCreateMediaType, type); }
HRESULT WINAPI MFCreateAttributes(IMFAttributes** attributes, UINT32 size) {
    PCE_LOOK_UP(PLATFORM, MFCreateAttributes, attributes, size);
}
HRESULT WINAPI MFCreateMemoryBuffer(DWORD size, IMFMediaBuffer** buffer) { PCE_LOOK_UP(PLATFORM, MFCreateMemoryBuffer, size, buffer); }
HRESULT WINAPI MFCreateSample(IMFSample** sample) { PCE_LOOK_UP(PLATFORM, MFCreateSample, sample); }
HRESULT WINAPI MFCreateSinkWriterFromURL(LPCWSTR url, IMFByteStream* stream, IMFAttributes* attributes, IMFSinkWriter** writer) {
    PCE_LOOK_UP(WRITER, MFCreateSinkWriterFromURL, url, stream, attributes, writer);
}

}  // extern "C"
#endif
