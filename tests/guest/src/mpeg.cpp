// The legacy DirectShow MPEG class must resolve to the inbox DTV-DVD decoder
// through the kernel's pntmpeg alias.
#include <windows.h>
#include <dshow.h>
#include <wmcodecdsp.h>
#include <stdio.h>
#include <wchar.h>

static bool contains_ignore_case(const wchar_t* text, const wchar_t* part) {
    const size_t n = wcslen(part);
    for (; *text; ++text) if (_wcsnicmp(text, part, n) == 0) return true;
    return false;
}

static bool class_from_pntmpeg(const wchar_t* clsid) {
    wchar_t path[128] = L"";
    wcscpy(path, L"CLSID\\");
    wcscat(path, clsid);
    wcscat(path, L"\\InprocServer32");
    wchar_t value[512] = L"";
    DWORD bytes = sizeof value;
    return RegGetValueW(HKEY_CLASSES_ROOT, path, nullptr, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ,
                        nullptr, value, &bytes) == ERROR_SUCCESS &&
           contains_ignore_case(value, L"pntmpeg.dll");
}

int main() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    printf("DTV class is from pntmpeg: %d\n", class_from_pntmpeg(L"{212690FB-83E5-4526-8FD7-74478B7939CD}"));
    printf("MPEG MFT class is from pntmpeg: %d\n",
           class_from_pntmpeg(L"{2D709E52-123F-49B5-9CBC-9AF5CDE28FB9}"));

    wchar_t target[80] = L"";
    DWORD bytes = sizeof target;
    const LONG alias = RegGetValueW(HKEY_CLASSES_ROOT, L"CLSID\\{FEB50740-7BEF-11CE-9BD9-0000E202599C}\\TreatAs",
                                    nullptr, RRF_RT_REG_SZ, nullptr, target, &bytes);
    printf("legacy class redirects to DTV: %d\n",
           alias == ERROR_SUCCESS && _wcsicmp(target, L"{212690FB-83E5-4526-8FD7-74478B7939CD}") == 0);

    IBaseFilter* filter = nullptr;
    const HRESULT hr = CoCreateInstance(CLSID_CMpegVideoCodec, nullptr, CLSCTX_INPROC_SERVER, IID_IBaseFilter,
                                        reinterpret_cast<void**>(&filter));
    printf("legacy class instantiates: %08lx\n", static_cast<unsigned long>(hr));
    if (SUCCEEDED(hr)) {
        CLSID id;
        printf("legacy class is DTV: %d\n",
               SUCCEEDED(filter->GetClassID(&id)) && IsEqualCLSID(id, CLSID_CMPEG2VidDecoderDS));
        filter->Release();
    }

    CoUninitialize();
    return 0;
}
