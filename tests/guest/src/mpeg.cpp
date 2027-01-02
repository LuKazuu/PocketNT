// The legacy DirectShow MPEG class must resolve to the inbox DTV-DVD decoder
// through the kernel's pntmpeg alias.
#include <windows.h>
#include <dshow.h>
#include <qedit.h>
#include <wmcodecdsp.h>
#include <stdio.h>
#include <wchar.h>

// A 1-second, 1280x72060 MPEG-1 testsrc clip, made with:
//   ffmpeg -f lavfi -i testsrc=size=1280x720:rate=60 -frames:v 60 -an \
//          -c:v mpeg1video -r 60 -b:v 2M -g 30 -bf 2 -f mpeg mpeg1.mpg
static const wchar_t kClip[] = L"C:\\t\\mpeg1.mpg";
static const CLSID kSampleGrabber = {0xc1f400a0, 0x3f08, 0x11d3, {0x9f, 0x0b, 0x00, 0x60, 0x08, 0x03, 0x9e, 0x37}};
static const CLSID kNullRenderer = {0xc1f400a4, 0x3f08, 0x11d3, {0x9f, 0x0b, 0x00, 0x60, 0x08, 0x03, 0x9e, 0x37}};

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

static void free_media_type(AM_MEDIA_TYPE* type) {
    if (!type) return;
    if (type->cbFormat && type->pbFormat) CoTaskMemFree(type->pbFormat);
    CoTaskMemFree(type);
}

static bool pin_has_major(IPin* pin, const GUID& major) {
    IEnumMediaTypes* types = nullptr;
    if (FAILED(pin->EnumMediaTypes(&types)) || !types) return false;
    AM_MEDIA_TYPE* type = nullptr;
    bool found = false;
    while (!found && types->Next(1, &type, nullptr) == S_OK) {
        found = type && type->majortype == major;
        free_media_type(type);
    }
    types->Release();
    return found;
}

static IPin* find_pin(IBaseFilter* filter, PIN_DIRECTION direction, const GUID* major) {
    IEnumPins* pins = nullptr;
    if (FAILED(filter->EnumPins(&pins)) || !pins) return nullptr;
    IPin* pin = nullptr;
    IPin* found = nullptr;
    while (!found && pins->Next(1, &pin, nullptr) == S_OK) {
        PIN_DIRECTION actual = PINDIR_INPUT;
        if (SUCCEEDED(pin->QueryDirection(&actual)) && actual == direction &&
            (!major || pin_has_major(pin, *major))) {
            found = pin;
            pin = nullptr;
        }
        if (pin) pin->Release();
    }
    pins->Release();
    return found;
}

class FrameCounter final : public ISampleGrabberCB {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (iid == __uuidof(IUnknown) || iid == __uuidof(ISampleGrabberCB)) {
            *out = static_cast<ISampleGrabberCB*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs_); }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG n = InterlockedDecrement(&refs_);
        if (!n) delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE SampleCB(double, IMediaSample* sample) override {
        BYTE* data = nullptr;
        if (sample && SUCCEEDED(sample->GetPointer(&data)) && data && sample->GetActualDataLength() > 0)
            InterlockedIncrement(&frames_);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE BufferCB(double, BYTE*, long) override { return S_OK; }
    bool any() const { return InterlockedCompareExchange(&frames_, 0, 0) > 0; }

private:
    volatile LONG refs_ = 1;
    mutable volatile LONG frames_ = 0;
};

static bool decode_one_second() {
    IGraphBuilder* graph = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FilterGraph, nullptr, CLSCTX_INPROC_SERVER, IID_IGraphBuilder,
                                reinterpret_cast<void**>(&graph))))
        return false;

    IBaseFilter* source = nullptr;
    IBaseFilter* splitter = nullptr;
    IBaseFilter* decoder = nullptr;
    IBaseFilter* grabber_filter = nullptr;
    IBaseFilter* null_renderer = nullptr;
    ISampleGrabber* grabber = nullptr;
    IMediaControl* control = nullptr;
    IMediaEvent* events = nullptr;
    bool ok = false;
    FrameCounter* counter = nullptr;

    if (SUCCEEDED(graph->AddSourceFilter(kClip, L"MPEG-1 source", &source)) &&
        SUCCEEDED(CoCreateInstance(CLSID_MPEG1Splitter, nullptr, CLSCTX_INPROC_SERVER, IID_IBaseFilter,
                                   reinterpret_cast<void**>(&splitter))) &&
        SUCCEEDED(CoCreateInstance(CLSID_CMpegVideoCodec, nullptr, CLSCTX_INPROC_SERVER, IID_IBaseFilter,
                                   reinterpret_cast<void**>(&decoder))) &&
        SUCCEEDED(CoCreateInstance(kSampleGrabber, nullptr, CLSCTX_INPROC_SERVER, IID_IBaseFilter,
                                   reinterpret_cast<void**>(&grabber_filter))) &&
        SUCCEEDED(grabber_filter->QueryInterface(__uuidof(ISampleGrabber), reinterpret_cast<void**>(&grabber))) &&
        SUCCEEDED(CoCreateInstance(kNullRenderer, nullptr, CLSCTX_INPROC_SERVER, IID_IBaseFilter,
                                   reinterpret_cast<void**>(&null_renderer)))) {
        AM_MEDIA_TYPE wanted = {};
        wanted.majortype = MEDIATYPE_Video;
        wanted.subtype = GUID_NULL;
        wanted.formattype = GUID_NULL;
        counter = new FrameCounter;
        ok = SUCCEEDED(grabber->SetMediaType(&wanted)) &&
             SUCCEEDED(grabber->SetCallback(counter, 0)) &&
             SUCCEEDED(graph->AddFilter(splitter, L"MPEG-1 splitter")) &&
             SUCCEEDED(graph->AddFilter(decoder, L"MPEG video decoder")) &&
             SUCCEEDED(graph->AddFilter(grabber_filter, L"frame grabber")) &&
             SUCCEEDED(graph->AddFilter(null_renderer, L"null renderer"));
    }

    IPin* source_out = ok ? find_pin(source, PINDIR_OUTPUT, nullptr) : nullptr;
    IPin* splitter_in = ok ? find_pin(splitter, PINDIR_INPUT, nullptr) : nullptr;
    IPin* splitter_out = ok ? find_pin(splitter, PINDIR_OUTPUT, &MEDIATYPE_Video) : nullptr;
    IPin* decoder_in = ok ? find_pin(decoder, PINDIR_INPUT, &MEDIATYPE_Video) : nullptr;
    IPin* decoder_out = ok ? find_pin(decoder, PINDIR_OUTPUT, &MEDIATYPE_Video) : nullptr;
    IPin* grabber_in = ok ? find_pin(grabber_filter, PINDIR_INPUT, nullptr) : nullptr;
    IPin* grabber_out = ok ? find_pin(grabber_filter, PINDIR_OUTPUT, nullptr) : nullptr;
    IPin* renderer_in = ok ? find_pin(null_renderer, PINDIR_INPUT, nullptr) : nullptr;

    ok = ok && source_out && splitter_in && splitter_out && decoder_in && decoder_out &&
         grabber_in && grabber_out && renderer_in &&
         SUCCEEDED(graph->Connect(source_out, splitter_in)) &&
         SUCCEEDED(graph->Connect(splitter_out, decoder_in)) &&
         SUCCEEDED(graph->Connect(decoder_out, grabber_in)) &&
         SUCCEEDED(graph->Connect(grabber_out, renderer_in)) &&
         SUCCEEDED(graph->QueryInterface(IID_IMediaControl, reinterpret_cast<void**>(&control))) &&
         SUCCEEDED(graph->QueryInterface(IID_IMediaEvent, reinterpret_cast<void**>(&events)));

    if (ok && SUCCEEDED(control->Run())) {
        long event = 0;
        events->WaitForCompletion(30000, &event);
        control->Stop();
    }

    IPin* pins[] = {source_out, splitter_in, splitter_out, decoder_in,
                    decoder_out, grabber_in, grabber_out, renderer_in};
    for (IPin* pin : pins)
        if (pin) pin->Release();
    if (control) control->Release();
    if (events) events->Release();
    if (grabber) grabber->Release();
    if (null_renderer) null_renderer->Release();
    if (grabber_filter) grabber_filter->Release();
    if (decoder) decoder->Release();
    if (splitter) splitter->Release();
    if (source) source->Release();
    if (graph) graph->Release();

    const bool frames = ok && counter && counter->any();
    if (counter) counter->Release();
    return frames;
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

    printf("MPEG-1 picture decoded: %d\n", decode_one_second());

    CoUninitialize();
    return 0;
}
