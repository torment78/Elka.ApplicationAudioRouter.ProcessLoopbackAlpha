#include "pch.h"
#include "EngineApi.h"

namespace
{
constexpr int MaxRouterChannels = ElkaPlMaxChannels;
constexpr int DefaultOutputChannels = 8;
constexpr int RouterSampleRate = 48000;
constexpr int MaxQueueFrames = RouterSampleRate / 5;
constexpr REFERENCE_TIME OutputBufferDuration = 200000;

const GUID SubFormatIeeeFloat = { 0x00000003, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 } };
const GUID IAgileObjectGuid = { 0x94ea2b94, 0xe9cc, 0x49e0, { 0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90 } };

constexpr wchar_t WasapiOutputPrefix[] = L"WASAPI:";
constexpr wchar_t AsioOutputPrefix[] = L"ASIO:";

using ASIOBool = long;
using ASIOError = long;
using ASIOSampleRate = double;
using ASIOSampleType = long;

constexpr ASIOBool ASIOFalse = 0;
constexpr ASIOBool ASIOTrue = 1;
constexpr ASIOError ASE_OK = 0;
constexpr ASIOError ASE_NotPresent = -1000;
constexpr ASIOError ASE_HWMalfunction = ASE_NotPresent + 1;
constexpr ASIOError ASE_InvalidParameter = ASE_NotPresent + 2;
constexpr ASIOError ASE_InvalidMode = ASE_NotPresent + 3;
constexpr ASIOError ASE_SPNotAdvancing = ASE_NotPresent + 4;
constexpr ASIOError ASE_NoClock = ASE_NotPresent + 5;
constexpr ASIOError ASE_NoMemory = ASE_NotPresent + 6;

constexpr ASIOSampleType ASIOSTInt16MSB = 0;
constexpr ASIOSampleType ASIOSTInt24MSB = 1;
constexpr ASIOSampleType ASIOSTInt32MSB = 2;
constexpr ASIOSampleType ASIOSTFloat32MSB = 3;
constexpr ASIOSampleType ASIOSTFloat64MSB = 4;
constexpr ASIOSampleType ASIOSTInt32MSB16 = 8;
constexpr ASIOSampleType ASIOSTInt32MSB18 = 9;
constexpr ASIOSampleType ASIOSTInt32MSB20 = 10;
constexpr ASIOSampleType ASIOSTInt32MSB24 = 11;
constexpr ASIOSampleType ASIOSTInt16LSB = 16;
constexpr ASIOSampleType ASIOSTInt24LSB = 17;
constexpr ASIOSampleType ASIOSTInt32LSB = 18;
constexpr ASIOSampleType ASIOSTFloat32LSB = 19;
constexpr ASIOSampleType ASIOSTFloat64LSB = 20;
constexpr ASIOSampleType ASIOSTInt32LSB16 = 24;
constexpr ASIOSampleType ASIOSTInt32LSB18 = 25;
constexpr ASIOSampleType ASIOSTInt32LSB20 = 26;
constexpr ASIOSampleType ASIOSTInt32LSB24 = 27;

constexpr long kAsioSelectorSupported = 1;
constexpr long kAsioEngineVersion = 2;
constexpr long kAsioResetRequest = 3;
constexpr long kAsioBufferSizeChange = 4;
constexpr long kAsioResyncRequest = 5;
constexpr long kAsioLatenciesChanged = 6;
constexpr long kAsioSupportsTimeInfo = 7;
constexpr long kAsioSupportsTimeCode = 8;

struct ASIOSamples
{
    unsigned long hi = 0;
    unsigned long lo = 0;
};

struct ASIOTimeStamp
{
    unsigned long hi = 0;
    unsigned long lo = 0;
};

struct ASIOTimeInfo
{
    double speed = 0.0;
    ASIOTimeStamp systemTime {};
    ASIOSamples samplePosition {};
    ASIOSampleRate sampleRate = 0.0;
    long flags = 0;
    char reserved[12] {};
};

struct ASIOTimeCode
{
    double speed = 0.0;
    ASIOSamples timeCodeSamples {};
    unsigned long flags = 0;
    char future[64] {};
};

struct ASIOTime
{
    long reserved[4] {};
    ASIOTimeInfo timeInfo {};
    ASIOTimeCode timeCode {};
};

struct ASIOClockSource
{
    long index = 0;
    long associatedChannel = 0;
    long associatedGroup = 0;
    ASIOBool isCurrentSource = ASIOFalse;
    char name[32] {};
};

struct ASIOChannelInfo
{
    long channel = 0;
    ASIOBool isInput = ASIOFalse;
    ASIOBool isActive = ASIOFalse;
    long channelGroup = 0;
    ASIOSampleType type = ASIOSTFloat32LSB;
    char name[32] {};
};

struct ASIOBufferInfo
{
    ASIOBool isInput = ASIOFalse;
    long channelNum = 0;
    void* buffers[2] {};
};

struct ASIOCallbacks
{
    void (*bufferSwitch)(long doubleBufferIndex, ASIOBool directProcess) = nullptr;
    void (*sampleRateDidChange)(ASIOSampleRate sampleRate) = nullptr;
    long (*asioMessage)(long selector, long value, void* message, double* opt) = nullptr;
    ASIOTime* (*bufferSwitchTimeInfo)(ASIOTime* params, long doubleBufferIndex, ASIOBool directProcess) = nullptr;
};

class IASIO : public IUnknown
{
public:
    virtual ASIOBool init(void* sysHandle) = 0;
    virtual void getDriverName(char* name) = 0;
    virtual long getDriverVersion() = 0;
    virtual void getErrorMessage(char* text) = 0;
    virtual ASIOError start() = 0;
    virtual ASIOError stop() = 0;
    virtual ASIOError getChannels(long* inputChannels, long* outputChannels) = 0;
    virtual ASIOError getLatencies(long* inputLatency, long* outputLatency) = 0;
    virtual ASIOError getBufferSize(long* minSize, long* maxSize, long* preferredSize, long* granularity) = 0;
    virtual ASIOError canSampleRate(ASIOSampleRate sampleRate) = 0;
    virtual ASIOError getSampleRate(ASIOSampleRate* sampleRate) = 0;
    virtual ASIOError setSampleRate(ASIOSampleRate sampleRate) = 0;
    virtual ASIOError getClockSources(ASIOClockSource* clocks, long* numSources) = 0;
    virtual ASIOError setClockSource(long reference) = 0;
    virtual ASIOError getSamplePosition(ASIOSamples* samplePosition, ASIOTimeStamp* timeStamp) = 0;
    virtual ASIOError getChannelInfo(ASIOChannelInfo* info) = 0;
    virtual ASIOError createBuffers(ASIOBufferInfo* bufferInfos, long numChannels, long bufferSize, ASIOCallbacks* callbacks) = 0;
    virtual ASIOError disposeBuffers() = 0;
    virtual ASIOError controlPanel() = 0;
    virtual ASIOError future(long selector, void* opt) = 0;
    virtual ASIOError outputReady() = 0;
};

enum class OutputBackend
{
    Wasapi,
    Asio
};

struct AsioDriverInfo
{
    std::wstring name;
    std::wstring clsidText;
    int outputChannels = 0;
};

template <typename T>
class ComPtr
{
public:
    ComPtr() = default;
    ~ComPtr() { Reset(); }

    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;

    T* Get() const { return value_; }
    T* operator->() const { return value_; }
    explicit operator bool() const { return value_ != nullptr; }

    T** Put()
    {
        Reset();
        return &value_;
    }

    void Attach(T* value)
    {
        Reset();
        value_ = value;
    }

    void Reset()
    {
        if (value_ != nullptr)
        {
            value_->Release();
            value_ = nullptr;
        }
    }

    T* Detach()
    {
        T* result = value_;
        value_ = nullptr;
        return result;
    }

private:
    T* value_ = nullptr;
};

struct OutputBus
{
    explicit OutputBus(std::wstring id, int channels, OutputBackend outputBackend)
        : deviceId(std::move(id)), backend(outputBackend), channelCount(std::clamp(channels, 1, MaxRouterChannels))
    {
        stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        readyEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    }

    ~OutputBus()
    {
        if (stopEvent != nullptr)
        {
            CloseHandle(stopEvent);
        }

        if (readyEvent != nullptr)
        {
            CloseHandle(readyEvent);
        }
    }

    std::wstring deviceId;
    OutputBackend backend = OutputBackend::Wasapi;
    int channelCount = DefaultOutputChannels;
    int activeChannelCount = 0;
    int sampleRate = RouterSampleRate;
    int prebufferFrames = RouterSampleRate / 100;
    int targetQueueFrames = RouterSampleRate / 50;
    int maxQueueFrames = MaxQueueFrames;
    std::array<bool, MaxRouterChannels> channelPrimed {};
    uint64_t underrunCount = 0;
    uint64_t overrunCount = 0;
    std::mutex mutex;
    std::array<std::deque<float>, MaxRouterChannels> queues;
    std::array<float, MaxRouterChannels> meters {};
    HANDLE stopEvent = nullptr;
    HANDLE readyEvent = nullptr;
    HRESULT initHr = E_FAIL;
    std::wstring error;
    std::thread thread;

    IASIO* asioDriver = nullptr;
    std::vector<ASIOBufferInfo> asioBuffers;
    std::vector<ASIOChannelInfo> asioChannels;
    long asioBufferSize = 0;
    int asioBufferChannels = 0;
};

struct CaptureRoute
{
    CaptureRoute(DWORD pid, int channel, int count, OutputBus* target)
        : processId(pid), channelStart(channel), channelCount(count), bus(target)
    {
        stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    }

    ~CaptureRoute()
    {
        if (audioClient != nullptr)
        {
            audioClient->Release();
        }

        if (stopEvent != nullptr)
        {
            CloseHandle(stopEvent);
        }
    }

    DWORD processId = 0;
    int channelStart = 0;
    int channelCount = 0;
    OutputBus* bus = nullptr;
    IAudioClient* audioClient = nullptr;
    HANDLE stopEvent = nullptr;
    std::wstring error;
    std::thread thread;
    double resampleSourcePosition = 0.0;
    int resampleInputRate = 0;
    int resampleTargetRate = 0;

};

struct AudioSessionSource
{
    DWORD processId = 0;
    std::wstring processName;
    std::wstring endpointName;
    std::wstring sessionName;
};

std::mutex g_stateMutex;
std::vector<std::unique_ptr<OutputBus>> g_buses;
std::vector<std::unique_ptr<CaptureRoute>> g_routes;
std::array<std::atomic<float>, MaxRouterChannels> g_meters {};
std::wstring g_status;
bool g_running = false;
std::atomic<OutputBus*> g_asioCallbackBus = nullptr;

void CopyWideText(const std::wstring& text, wchar_t* buffer, int bufferChars)
{
    if (buffer == nullptr || bufferChars <= 0)
    {
        return;
    }

    const size_t maxChars = static_cast<size_t>(bufferChars - 1);
    const size_t chars = std::min(maxChars, text.size());
    if (chars > 0)
    {
        memcpy(buffer, text.data(), chars * sizeof(wchar_t));
    }

    buffer[chars] = L'\0';
}

std::wstring HresultText(HRESULT hr)
{
    wchar_t text[32] {};
    swprintf_s(text, L"0x%08X", static_cast<unsigned int>(hr));
    return text;
}

void SetStatus(const std::wstring& status)
{
    std::lock_guard lock(g_stateMutex);
    g_status = status;
}

std::wstring AnsiToWide(const char* text)
{
    if (text == nullptr || text[0] == '\0')
    {
        return {};
    }

    const int length = MultiByteToWideChar(CP_ACP, 0, text, -1, nullptr, 0);
    if (length <= 1)
    {
        return {};
    }

    std::wstring result(static_cast<size_t>(length), L'\0');
    MultiByteToWideChar(CP_ACP, 0, text, -1, result.data(), length);
    if (!result.empty() && result.back() == L'\0')
    {
        result.pop_back();
    }

    return result;
}

std::wstring AsioErrorText(ASIOError error)
{
    switch (error)
    {
    case ASE_OK:
        return L"ASE_OK";
    case ASE_NotPresent:
        return L"ASE_NotPresent";
    case ASE_HWMalfunction:
        return L"ASE_HWMalfunction";
    case ASE_InvalidParameter:
        return L"ASE_InvalidParameter";
    case ASE_InvalidMode:
        return L"ASE_InvalidMode";
    case ASE_SPNotAdvancing:
        return L"ASE_SPNotAdvancing";
    case ASE_NoClock:
        return L"ASE_NoClock";
    case ASE_NoMemory:
        return L"ASE_NoMemory";
    default:
        return L"ASIO error " + std::to_wstring(error);
    }
}

std::wstring AsioDriverError(IASIO* driver, ASIOError error)
{
    std::wstring result = AsioErrorText(error);
    if (driver != nullptr)
    {
        char message[128] {};
        driver->getErrorMessage(message);
        std::wstring text = AnsiToWide(message);
        if (!text.empty())
        {
            result += L": " + text;
        }
    }

    return result;
}

bool StartsWithNoCase(const std::wstring& value, const wchar_t* prefix)
{
    const size_t prefixLength = wcslen(prefix);
    return value.size() >= prefixLength && _wcsnicmp(value.c_str(), prefix, prefixLength) == 0;
}

OutputBackend ParseOutputBackend(const std::wstring& id)
{
    return StartsWithNoCase(id, AsioOutputPrefix) ? OutputBackend::Asio : OutputBackend::Wasapi;
}

std::wstring StripOutputPrefix(const std::wstring& id, OutputBackend backend)
{
    const wchar_t* prefix = backend == OutputBackend::Asio ? AsioOutputPrefix : WasapiOutputPrefix;
    const size_t prefixLength = wcslen(prefix);
    if (id.size() >= prefixLength && _wcsnicmp(id.c_str(), prefix, prefixLength) == 0)
    {
        return id.substr(prefixLength);
    }

    return id;
}

std::wstring OutputBackendName(OutputBackend backend)
{
    return backend == OutputBackend::Asio ? L"ASIO" : L"WASAPI";
}

void* GetAsioSysHandle()
{
    HWND window = GetForegroundWindow();
    if (window == nullptr)
    {
        window = GetDesktopWindow();
    }

    return reinterpret_cast<void*>(window);
}

std::wstring ReadRegistryString(HKEY key, const wchar_t* valueName)
{
    DWORD type = 0;
    wchar_t value[1024] {};
    DWORD bytes = sizeof(value);
    const LONG result = RegQueryValueExW(key, valueName, nullptr, &type, reinterpret_cast<BYTE*>(value), &bytes);
    if (result != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ) || value[0] == L'\0')
    {
        return {};
    }

    return value;
}

HRESULT CreateAsioDriver(const std::wstring& clsidText, IASIO** driver)
{
    if (driver == nullptr)
    {
        return E_POINTER;
    }

    *driver = nullptr;

    CLSID clsid {};
    HRESULT hr = CLSIDFromString(clsidText.c_str(), &clsid);
    if (FAILED(hr))
    {
        return hr;
    }

    return CoCreateInstance(clsid, nullptr, CLSCTX_INPROC_SERVER, clsid, reinterpret_cast<void**>(driver));
}

bool ProbeAsioDriver(const std::wstring& clsidText, int& outputChannels, std::wstring& driverName)
{
    outputChannels = 0;

    IASIO* driver = nullptr;
    HRESULT hr = CreateAsioDriver(clsidText, &driver);
    if (FAILED(hr) || driver == nullptr)
    {
        return false;
    }

    const ASIOBool initialized = driver->init(GetAsioSysHandle());
    if (initialized != ASIOTrue)
    {
        driver->Release();
        return false;
    }

    char name[64] {};
    driver->getDriverName(name);
    std::wstring asioName = AnsiToWide(name);
    if (!asioName.empty())
    {
        driverName = asioName;
    }

    long inputCount = 0;
    long outputCount = 0;
    ASIOError error = driver->getChannels(&inputCount, &outputCount);
    driver->Release();

    if (error != ASE_OK || outputCount <= 0)
    {
        return false;
    }

    outputChannels = std::clamp<int>(outputCount, 1, MaxRouterChannels);
    return true;
}

std::vector<AsioDriverInfo> EnumerateAsioDrivers()
{
    std::vector<AsioDriverInfo> drivers;

    HKEY asioRoot = nullptr;
    LONG openResult = RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\ASIO", 0, KEY_READ | KEY_WOW64_64KEY, &asioRoot);
    if (openResult != ERROR_SUCCESS)
    {
        openResult = RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\ASIO", 0, KEY_READ, &asioRoot);
    }

    if (openResult != ERROR_SUCCESS || asioRoot == nullptr)
    {
        return drivers;
    }

    DWORD index = 0;
    wchar_t subkeyName[256] {};
    DWORD subkeyNameChars = ARRAYSIZE(subkeyName);
    while (RegEnumKeyExW(asioRoot, index, subkeyName, &subkeyNameChars, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS)
    {
        HKEY driverKey = nullptr;
        if (RegOpenKeyExW(asioRoot, subkeyName, 0, KEY_READ, &driverKey) == ERROR_SUCCESS)
        {
            std::wstring clsidText = ReadRegistryString(driverKey, L"CLSID");
            std::wstring name = ReadRegistryString(driverKey, L"Description");
            RegCloseKey(driverKey);

            if (name.empty())
            {
                name = subkeyName;
            }

            int outputChannels = 0;
            std::wstring probedName = name;
            if (!clsidText.empty() && ProbeAsioDriver(clsidText, outputChannels, probedName))
            {
                drivers.push_back(AsioDriverInfo { probedName.empty() ? name : probedName, clsidText, outputChannels });
            }
        }

        ++index;
        ZeroMemory(subkeyName, sizeof(subkeyName));
        subkeyNameChars = ARRAYSIZE(subkeyName);
    }

    RegCloseKey(asioRoot);

    std::sort(drivers.begin(), drivers.end(), [](const AsioDriverInfo& a, const AsioDriverInfo& b)
    {
        return _wcsicmp(a.name.c_str(), b.name.c_str()) < 0;
    });

    return drivers;
}std::wstring GetProcessName(DWORD processId)
{
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
    {
        return L"unknown";
    }

    PROCESSENTRY32W entry {};
    entry.dwSize = sizeof(entry);
    if (Process32FirstW(snapshot, &entry))
    {
        do
        {
            if (entry.th32ProcessID == processId)
            {
                CloseHandle(snapshot);
                return entry.szExeFile;
            }
        } while (Process32NextW(snapshot, &entry));
    }

    CloseHandle(snapshot);
    return L"unknown";
}

std::wstring ReadFriendlyName(IMMDevice* device)
{
    ComPtr<IPropertyStore> store;
    if (FAILED(device->OpenPropertyStore(STGM_READ, store.Put())))
    {
        return L"Unknown endpoint";
    }

    PROPVARIANT value;
    PropVariantInit(&value);

    std::wstring name = L"Unknown endpoint";
    if (SUCCEEDED(store->GetValue(PKEY_Device_FriendlyName, &value)) && value.vt == VT_LPWSTR && value.pwszVal != nullptr)
    {
        name = value.pwszVal;
    }

    PropVariantClear(&value);
    return name;
}

std::wstring SanitizeListField(std::wstring value)
{
    for (wchar_t& ch : value)
    {
        if (ch == L'\t' || ch == L'\r' || ch == L'\n')
        {
            ch = L' ';
        }
    }

    return value;
}

std::wstring ReadSessionDisplayName(IAudioSessionControl* control)
{
    if (control == nullptr)
    {
        return {};
    }

    LPWSTR name = nullptr;
    std::wstring result;
    if (SUCCEEDED(control->GetDisplayName(&name)) && name != nullptr)
    {
        result = name;
        CoTaskMemFree(name);
    }

    return result;
}

void AppendActiveAudioSessions(IMMDeviceEnumerator* enumerator, std::vector<AudioSessionSource>& sources)
{
    if (enumerator == nullptr)
    {
        return;
    }

    ComPtr<IMMDeviceCollection> collection;
    HRESULT hr = enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, collection.Put());
    if (FAILED(hr))
    {
        return;
    }

    std::set<std::wstring> seen;
    UINT endpointCount = 0;
    collection->GetCount(&endpointCount);
    for (UINT endpointIndex = 0; endpointIndex < endpointCount; ++endpointIndex)
    {
        ComPtr<IMMDevice> device;
        if (FAILED(collection->Item(endpointIndex, device.Put())))
        {
            continue;
        }

        const std::wstring endpointName = ReadFriendlyName(device.Get());

        ComPtr<IAudioSessionManager2> sessionManager;
        hr = device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(sessionManager.Put()));
        if (FAILED(hr))
        {
            continue;
        }

        ComPtr<IAudioSessionEnumerator> sessionEnumerator;
        hr = sessionManager->GetSessionEnumerator(sessionEnumerator.Put());
        if (FAILED(hr))
        {
            continue;
        }

        int sessionCount = 0;
        sessionEnumerator->GetCount(&sessionCount);
        for (int sessionIndex = 0; sessionIndex < sessionCount; ++sessionIndex)
        {
            ComPtr<IAudioSessionControl> session;
            if (FAILED(sessionEnumerator->GetSession(sessionIndex, session.Put())))
            {
                continue;
            }

            AudioSessionState state = AudioSessionStateInactive;
            if (FAILED(session->GetState(&state)) || state != AudioSessionStateActive)
            {
                continue;
            }

            ComPtr<IAudioSessionControl2> session2;
            if (FAILED(session->QueryInterface(IID_PPV_ARGS(session2.Put()))))
            {
                continue;
            }

            DWORD processId = 0;
            if (FAILED(session2->GetProcessId(&processId)) || processId == 0)
            {
                continue;
            }

            const std::wstring sessionName = ReadSessionDisplayName(session.Get());
            const std::wstring key = std::to_wstring(processId) + L"\t" + endpointName + L"\t" + sessionName;
            if (!seen.insert(key).second)
            {
                continue;
            }

            sources.push_back(AudioSessionSource
            {
                processId,
                GetProcessName(processId),
                endpointName,
                sessionName
            });
        }
    }
}

DWORD ChannelMaskForCount(int channelCount)
{
    switch (channelCount)
    {
    case 1:
        return SPEAKER_FRONT_CENTER;
    case 2:
        return SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT;
    case 4:
        return SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT | SPEAKER_BACK_LEFT | SPEAKER_BACK_RIGHT;
    case 6:
        return SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT | SPEAKER_FRONT_CENTER | SPEAKER_LOW_FREQUENCY |
            SPEAKER_BACK_LEFT | SPEAKER_BACK_RIGHT;
    case 8:
        return SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT | SPEAKER_FRONT_CENTER | SPEAKER_LOW_FREQUENCY |
            SPEAKER_BACK_LEFT | SPEAKER_BACK_RIGHT | SPEAKER_SIDE_LEFT | SPEAKER_SIDE_RIGHT;
    default:
        return 0;
    }
}

bool MakeRenderFormat(WAVEFORMATEXTENSIBLE& format, int channelCount)
{
    const int channels = std::clamp(channelCount, 1, MaxRouterChannels);
    ZeroMemory(&format, sizeof(format));
    format.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
    format.Format.nChannels = static_cast<WORD>(channels);
    format.Format.nSamplesPerSec = RouterSampleRate;
    format.Format.wBitsPerSample = 32;
    format.Format.nBlockAlign = static_cast<WORD>(format.Format.nChannels * sizeof(float));
    format.Format.nAvgBytesPerSec = format.Format.nSamplesPerSec * format.Format.nBlockAlign;
    format.Format.cbSize = sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX);
    format.Samples.wValidBitsPerSample = 32;
    format.dwChannelMask = ChannelMaskForCount(channels);
    format.SubFormat = SubFormatIeeeFloat;
    return true;
}

HRESULT GetRenderDevice(const std::wstring& id, IMMDevice** device)
{
    if (device == nullptr)
    {
        return E_POINTER;
    }

    *device = nullptr;

    ComPtr<IMMDeviceEnumerator> enumerator;
    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(enumerator.Put()));
    if (FAILED(hr))
    {
        return hr;
    }

    if (!id.empty())
    {
        return enumerator->GetDevice(id.c_str(), device);
    }

    return enumerator->GetDefaultAudioEndpoint(eRender, eConsole, device);
}

int GetDeviceChannelCount(IMMDevice* device)
{
    if (device == nullptr)
    {
        return DefaultOutputChannels;
    }

    ComPtr<IAudioClient> audioClient;
    HRESULT hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(audioClient.Put()));
    if (FAILED(hr))
    {
        return DefaultOutputChannels;
    }

    WAVEFORMATEX* mixFormat = nullptr;
    hr = audioClient->GetMixFormat(&mixFormat);
    if (FAILED(hr) || mixFormat == nullptr)
    {
        return DefaultOutputChannels;
    }

    const int channels = std::clamp<int>(mixFormat->nChannels, 1, DefaultOutputChannels);
    CoTaskMemFree(mixFormat);
    return channels;
}


void ConfigureBusBuffering(OutputBus* bus, int callbackFrames)
{
    if (bus == nullptr)
    {
        return;
    }

    const int rate = std::clamp(bus->sampleRate, 8000, 768000);
    const int frames = std::clamp(callbackFrames, 32, rate);
    bus->prebufferFrames = std::max(frames * 2, rate / 100);
    bus->targetQueueFrames = std::max(bus->prebufferFrames + frames, frames * 3);
    bus->maxQueueFrames = std::max(bus->targetQueueFrames * 3, frames * 6);
}

void TrimBufferedQueue(OutputBus* bus, int channel)
{
    if (bus == nullptr || channel < 0 || channel >= MaxRouterChannels)
    {
        return;
    }

    auto& queue = bus->queues[channel];
    const size_t maxFrames = static_cast<size_t>(std::max(bus->maxQueueFrames, bus->targetQueueFrames + 1));
    const size_t targetFrames = static_cast<size_t>(std::max(bus->targetQueueFrames, bus->prebufferFrames));

    if (queue.size() > maxFrames)
    {
        while (queue.size() > targetFrames)
        {
            queue.pop_front();
        }

        bus->channelPrimed[channel] = queue.size() >= static_cast<size_t>(bus->prebufferFrames);
        ++bus->overrunCount;
    }
}

bool PrepareQueueForRender(OutputBus* bus, int channel, size_t requestedFrames)
{
    if (bus == nullptr || channel < 0 || channel >= MaxRouterChannels)
    {
        return false;
    }

    TrimBufferedQueue(bus, channel);

    auto& queue = bus->queues[channel];
    const size_t prebuffer = std::max(static_cast<size_t>(std::max(bus->prebufferFrames, 1)), requestedFrames);

    if (!bus->channelPrimed[channel])
    {
        if (queue.size() < prebuffer)
        {
            return false;
        }

        bus->channelPrimed[channel] = true;
    }

    if (queue.size() < requestedFrames)
    {
        queue.clear();
        bus->channelPrimed[channel] = false;
        ++bus->underrunCount;
        return false;
    }

    return true;
}
void PushToBus(OutputBus* bus, int channelStart, int channelCount, const std::vector<float>& left, const std::vector<float>& right)
{
    if (bus == nullptr || left.empty())
    {
        return;
    }

    std::lock_guard lock(bus->mutex);
    const size_t frames = left.size();

    for (size_t i = 0; i < frames; ++i)
    {
        if (channelStart >= 0 && channelStart < bus->channelCount)
        {
            bus->queues[channelStart].push_back(left[i]);
        }

        if (channelCount > 1 && channelStart + 1 < bus->channelCount)
        {
            const float sample = i < right.size() ? right[i] : left[i];
            bus->queues[channelStart + 1].push_back(sample);
        }
    }

    TrimBufferedQueue(bus, channelStart);
    if (channelCount > 1)
    {
        TrimBufferedQueue(bus, channelStart + 1);
    }
}
void FillRenderBuffer(OutputBus* bus, BYTE* data, UINT32 frameCount)
{
    float* output = reinterpret_cast<float*>(data);
    std::array<float, MaxRouterChannels> peaks {};
    std::array<bool, MaxRouterChannels> renderChannel {};
    const int outputChannels = std::clamp(bus->channelCount, 1, MaxRouterChannels);

    std::lock_guard lock(bus->mutex);
    for (int channel = 0; channel < outputChannels; ++channel)
    {
        renderChannel[channel] = PrepareQueueForRender(bus, channel, frameCount);
    }

    for (UINT32 frame = 0; frame < frameCount; ++frame)
    {
        for (int channel = 0; channel < outputChannels; ++channel)
        {
            float sample = 0.0f;
            auto& queue = bus->queues[channel];
            if (renderChannel[channel] && !queue.empty())
            {
                sample = queue.front();
                queue.pop_front();
            }

            sample = std::clamp(sample, -1.0f, 1.0f);
            output[(frame * outputChannels) + channel] = sample;
            peaks[channel] = std::max(peaks[channel], std::abs(sample));
        }
    }

    for (int channel = 0; channel < outputChannels; ++channel)
    {
        bus->meters[channel] = std::max(peaks[channel], bus->meters[channel] * 0.86f);
    }

    for (int channel = outputChannels; channel < MaxRouterChannels; ++channel)
    {
        bus->meters[channel] = 0.0f;
    }
}

int32_t FloatToInt32(float value)
{
    const double scaled = static_cast<double>(std::clamp(value, -1.0f, 1.0f)) * 2147483647.0;
    return static_cast<int32_t>(std::lround(scaled));
}

int32_t FloatToInt24(float value)
{
    const double scaled = static_cast<double>(std::clamp(value, -1.0f, 1.0f)) * 8388607.0;
    return static_cast<int32_t>(std::lround(scaled));
}

void WriteAsioInt24(void* buffer, long frame, int32_t value, bool bigEndian)
{
    BYTE* bytes = static_cast<BYTE*>(buffer) + (frame * 3);
    if (bigEndian)
    {
        bytes[0] = static_cast<BYTE>((value >> 16) & 0xff);
        bytes[1] = static_cast<BYTE>((value >> 8) & 0xff);
        bytes[2] = static_cast<BYTE>(value & 0xff);
    }
    else
    {
        bytes[0] = static_cast<BYTE>(value & 0xff);
        bytes[1] = static_cast<BYTE>((value >> 8) & 0xff);
        bytes[2] = static_cast<BYTE>((value >> 16) & 0xff);
    }
}

void WriteAsioInt16(void* buffer, long frame, int16_t value, bool bigEndian)
{
    BYTE* bytes = static_cast<BYTE*>(buffer) + (frame * 2);
    if (bigEndian)
    {
        bytes[0] = static_cast<BYTE>((value >> 8) & 0xff);
        bytes[1] = static_cast<BYTE>(value & 0xff);
    }
    else
    {
        reinterpret_cast<int16_t*>(buffer)[frame] = value;
    }
}

void WriteAsioInt32(void* buffer, long frame, int32_t value, bool bigEndian)
{
    if (bigEndian)
    {
        BYTE* bytes = static_cast<BYTE*>(buffer) + (frame * 4);
        bytes[0] = static_cast<BYTE>((value >> 24) & 0xff);
        bytes[1] = static_cast<BYTE>((value >> 16) & 0xff);
        bytes[2] = static_cast<BYTE>((value >> 8) & 0xff);
        bytes[3] = static_cast<BYTE>(value & 0xff);
    }
    else
    {
        reinterpret_cast<int32_t*>(buffer)[frame] = value;
    }
}

void WriteAsioFloat32(void* buffer, long frame, float value, bool bigEndian)
{
    if (bigEndian)
    {
        const float clamped = std::clamp(value, -1.0f, 1.0f);
        BYTE source[4] {};
        memcpy(source, &clamped, sizeof(source));
        BYTE* bytes = static_cast<BYTE*>(buffer) + (frame * 4);
        bytes[0] = source[3];
        bytes[1] = source[2];
        bytes[2] = source[1];
        bytes[3] = source[0];
    }
    else
    {
        reinterpret_cast<float*>(buffer)[frame] = std::clamp(value, -1.0f, 1.0f);
    }
}

void WriteAsioFloat64(void* buffer, long frame, float value, bool bigEndian)
{
    const double clamped = std::clamp(static_cast<double>(value), -1.0, 1.0);
    if (bigEndian)
    {
        BYTE source[8] {};
        memcpy(source, &clamped, sizeof(source));
        BYTE* bytes = static_cast<BYTE*>(buffer) + (frame * 8);
        for (int i = 0; i < 8; ++i)
        {
            bytes[i] = source[7 - i];
        }
    }
    else
    {
        reinterpret_cast<double*>(buffer)[frame] = clamped;
    }
}

void WriteAsioSample(void* buffer, long frame, ASIOSampleType type, float sample)
{
    if (buffer == nullptr)
    {
        return;
    }

    switch (type)
    {
    case ASIOSTFloat32LSB:
        WriteAsioFloat32(buffer, frame, sample, false);
        break;
    case ASIOSTFloat32MSB:
        WriteAsioFloat32(buffer, frame, sample, true);
        break;
    case ASIOSTFloat64LSB:
        WriteAsioFloat64(buffer, frame, sample, false);
        break;
    case ASIOSTFloat64MSB:
        WriteAsioFloat64(buffer, frame, sample, true);
        break;
    case ASIOSTInt16LSB:
        WriteAsioInt16(buffer, frame, static_cast<int16_t>(FloatToInt32(sample) >> 16), false);
        break;
    case ASIOSTInt16MSB:
        WriteAsioInt16(buffer, frame, static_cast<int16_t>(FloatToInt32(sample) >> 16), true);
        break;
    case ASIOSTInt24LSB:
        WriteAsioInt24(buffer, frame, FloatToInt24(sample), false);
        break;
    case ASIOSTInt24MSB:
        WriteAsioInt24(buffer, frame, FloatToInt24(sample), true);
        break;
    case ASIOSTInt32MSB:
    case ASIOSTInt32MSB16:
    case ASIOSTInt32MSB18:
    case ASIOSTInt32MSB20:
    case ASIOSTInt32MSB24:
        WriteAsioInt32(buffer, frame, FloatToInt32(sample), true);
        break;
    case ASIOSTInt32LSB:
    case ASIOSTInt32LSB16:
    case ASIOSTInt32LSB18:
    case ASIOSTInt32LSB20:
    case ASIOSTInt32LSB24:
    default:
        WriteAsioInt32(buffer, frame, FloatToInt32(sample), false);
        break;
    }
}

void FillAsioOutputBuffers(OutputBus* bus, long bufferIndex)
{
    if (bus == nullptr || bufferIndex < 0 || bufferIndex > 1 || bus->asioBufferSize <= 0)
    {
        return;
    }

    std::array<float, MaxRouterChannels> peaks {};
    std::array<bool, MaxRouterChannels> renderChannel {};
    const int outputChannels = std::clamp(bus->asioBufferChannels > 0 ? bus->asioBufferChannels : bus->channelCount, 1, MaxRouterChannels);

    std::lock_guard lock(bus->mutex);
    for (int channel = 0; channel < outputChannels; ++channel)
    {
        renderChannel[channel] = PrepareQueueForRender(bus, channel, static_cast<size_t>(bus->asioBufferSize));
    }

    for (int channel = 0; channel < outputChannels; ++channel)
    {
        void* buffer = channel < static_cast<int>(bus->asioBuffers.size()) ? bus->asioBuffers[channel].buffers[bufferIndex] : nullptr;
        if (buffer == nullptr)
        {
            continue;
        }

        const ASIOSampleType sampleType = channel < static_cast<int>(bus->asioChannels.size()) ? bus->asioChannels[channel].type : ASIOSTFloat32LSB;
        auto& queue = bus->queues[channel];

        for (long frame = 0; frame < bus->asioBufferSize; ++frame)
        {
            float sample = 0.0f;
            if (renderChannel[channel] && !queue.empty())
            {
                sample = queue.front();
                queue.pop_front();
            }

            sample = std::clamp(sample, -1.0f, 1.0f);
            WriteAsioSample(buffer, frame, sampleType, sample);
            peaks[channel] = std::max(peaks[channel], std::abs(sample));
        }
    }

    for (int channel = 0; channel < outputChannels; ++channel)
    {
        bus->meters[channel] = std::max(peaks[channel], bus->meters[channel] * 0.86f);
    }

    for (int channel = outputChannels; channel < MaxRouterChannels; ++channel)
    {
        bus->meters[channel] = 0.0f;
    }
}
void PublishMeters()
{
    std::array<float, MaxRouterChannels> combined {};

    std::lock_guard lock(g_stateMutex);
    for (const auto& bus : g_buses)
    {
        std::lock_guard busLock(bus->mutex);
        const int outputChannels = std::clamp(bus->channelCount, 1, MaxRouterChannels);
        for (int channel = 0; channel < outputChannels; ++channel)
        {
            combined[channel] = std::max(combined[channel], bus->meters[channel]);
        }
    }

    for (int channel = 0; channel < MaxRouterChannels; ++channel)
    {
        g_meters[channel].store(combined[channel], std::memory_order_relaxed);
    }
}

void WasapiOutputThread(OutputBus* bus)
{
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    HANDLE audioEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (audioEvent == nullptr)
    {
        bus->initHr = HRESULT_FROM_WIN32(GetLastError());
        SetEvent(bus->readyEvent);
        CoUninitialize();
        return;
    }

    ComPtr<IMMDevice> device;
    HRESULT hr = GetRenderDevice(bus->deviceId, device.Put());
    if (SUCCEEDED(hr))
    {
        ComPtr<IAudioClient> audioClient;
        hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(audioClient.Put()));
        if (SUCCEEDED(hr))
        {
            WAVEFORMATEXTENSIBLE format;
            MakeRenderFormat(format, bus->channelCount);

            WAVEFORMATEX* closest = nullptr;
            HRESULT formatHr = audioClient->IsFormatSupported(AUDCLNT_SHAREMODE_SHARED, reinterpret_cast<WAVEFORMATEX*>(&format), &closest);
            if (closest != nullptr)
            {
                CoTaskMemFree(closest);
            }

            if (FAILED(formatHr))
            {
                hr = formatHr;
            }
            else
            {
                constexpr DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
                hr = audioClient->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, OutputBufferDuration, 0, reinterpret_cast<WAVEFORMATEX*>(&format), nullptr);
                if (SUCCEEDED(hr))
                {
                    hr = audioClient->SetEventHandle(audioEvent);
                }

                ComPtr<IAudioRenderClient> renderClient;
                UINT32 bufferFrames = 0;
                if (SUCCEEDED(hr))
                {
                    hr = audioClient->GetBufferSize(&bufferFrames);
                    if (SUCCEEDED(hr))
                    {
                        bus->sampleRate = static_cast<int>(format.Format.nSamplesPerSec);
                        ConfigureBusBuffering(bus, static_cast<int>(bufferFrames));
                    }
                }

                if (SUCCEEDED(hr))
                {
                    hr = audioClient->GetService(IID_PPV_ARGS(renderClient.Put()));
                }

                if (SUCCEEDED(hr))
                {
                    BYTE* buffer = nullptr;
                    if (SUCCEEDED(renderClient->GetBuffer(bufferFrames, &buffer)))
                    {
                        ZeroMemory(buffer, bufferFrames * format.Format.nBlockAlign);
                        renderClient->ReleaseBuffer(bufferFrames, AUDCLNT_BUFFERFLAGS_SILENT);
                    }

                    hr = audioClient->Start();
                }

                bus->initHr = hr;
                SetEvent(bus->readyEvent);

                if (SUCCEEDED(hr))
                {
                    HANDLE waitHandles[] = { bus->stopEvent, audioEvent };
                    bool keepRunning = true;
                    while (keepRunning)
                    {
                        DWORD wait = WaitForMultipleObjects(2, waitHandles, FALSE, 2000);
                        if (wait == WAIT_OBJECT_0)
                        {
                            keepRunning = false;
                            break;
                        }

                        UINT32 padding = 0;
                        if (FAILED(audioClient->GetCurrentPadding(&padding)))
                        {
                            continue;
                        }

                        const UINT32 available = bufferFrames > padding ? bufferFrames - padding : 0;
                        if (available == 0)
                        {
                            continue;
                        }

                        BYTE* buffer = nullptr;
                        if (SUCCEEDED(renderClient->GetBuffer(available, &buffer)))
                        {
                            FillRenderBuffer(bus, buffer, available);
                            renderClient->ReleaseBuffer(available, 0);
                            PublishMeters();
                        }
                    }

                    audioClient->Stop();
                }
            }
        }
    }

    if (FAILED(hr))
    {
        bus->initHr = hr;
        bus->error = L"Output init failed for endpoint " + bus->deviceId + L": " + HresultText(hr);
        SetEvent(bus->readyEvent);
    }

    CloseHandle(audioEvent);
    CoUninitialize();
}


void AsioBufferSwitch(long doubleBufferIndex, ASIOBool)
{
    OutputBus* bus = g_asioCallbackBus.load(std::memory_order_acquire);
    if (bus == nullptr)
    {
        return;
    }

    FillAsioOutputBuffers(bus, doubleBufferIndex);
    if (bus->asioDriver != nullptr)
    {
        bus->asioDriver->outputReady();
    }

    PublishMeters();
}

void AsioSampleRateDidChange(ASIOSampleRate sampleRate)
{
    if (sampleRate < 8000.0 || sampleRate > 768000.0)
    {
        return;
    }

    OutputBus* bus = g_asioCallbackBus.load(std::memory_order_acquire);
    if (bus == nullptr)
    {
        return;
    }

    std::lock_guard lock(bus->mutex);
    bus->sampleRate = static_cast<int>(std::llround(sampleRate));
    ConfigureBusBuffering(bus, bus->asioBufferSize > 0 ? static_cast<int>(bus->asioBufferSize) : 512);
    bus->channelPrimed.fill(false);
    for (auto& queue : bus->queues)
    {
        queue.clear();
    }
}

long AsioMessage(long selector, long value, void*, double*)
{
    switch (selector)
    {
    case kAsioSelectorSupported:
        return value == kAsioEngineVersion || value == kAsioSupportsTimeInfo ? 1 : 0;
    case kAsioEngineVersion:
        return 2;
    case kAsioResetRequest:
    case kAsioBufferSizeChange:
    case kAsioResyncRequest:
    case kAsioLatenciesChanged:
        return 1;
    default:
        return 0;
    }
}

ASIOTime* AsioBufferSwitchTimeInfo(ASIOTime* params, long doubleBufferIndex, ASIOBool directProcess)
{
    AsioBufferSwitch(doubleBufferIndex, directProcess);
    return params;
}

ASIOCallbacks g_asioCallbacks { AsioBufferSwitch, AsioSampleRateDidChange, AsioMessage, AsioBufferSwitchTimeInfo };

void CleanupAsioDriver(OutputBus* bus, IASIO* driver, bool started, bool buffersCreated)
{
    OutputBus* expected = bus;
    g_asioCallbackBus.compare_exchange_strong(expected, nullptr, std::memory_order_acq_rel);

    if (driver != nullptr)
    {
        if (started)
        {
            driver->stop();
        }

        if (buffersCreated)
        {
            driver->disposeBuffers();
        }

        driver->Release();
    }

    if (bus != nullptr)
    {
        bus->asioDriver = nullptr;
        bus->asioBuffers.clear();
        bus->asioChannels.clear();
        bus->asioBufferSize = 0;
        bus->asioBufferChannels = 0;
    }
}

void AsioOutputThread(OutputBus* bus)
{
    HRESULT coHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool shouldCoUninitialize = coHr == S_OK || coHr == S_FALSE;
    if (FAILED(coHr) && coHr != RPC_E_CHANGED_MODE)
    {
        bus->initHr = coHr;
        bus->error = L"ASIO COM initialization failed: " + HresultText(coHr);
        SetEvent(bus->readyEvent);
        return;
    }

    IASIO* driver = nullptr;
    bool buffersCreated = false;
    bool started = false;

    auto fail = [&](const std::wstring& message, HRESULT hr = E_FAIL)
    {
        bus->initHr = hr;
        bus->error = message;
        SetEvent(bus->readyEvent);
        CleanupAsioDriver(bus, driver, started, buffersCreated);
        if (shouldCoUninitialize)
        {
            CoUninitialize();
        }
    };

    HRESULT hr = CreateAsioDriver(bus->deviceId, &driver);
    if (FAILED(hr) || driver == nullptr)
    {
        fail(L"ASIO driver activation failed for " + bus->deviceId + L": " + HresultText(hr), FAILED(hr) ? hr : E_FAIL);
        return;
    }

    bus->asioDriver = driver;

    if (driver->init(GetAsioSysHandle()) != ASIOTrue)
    {
        fail(L"ASIO driver init failed for " + bus->deviceId + L".");
        return;
    }

    long inputChannels = 0;
    long outputChannels = 0;
    ASIOError asioError = driver->getChannels(&inputChannels, &outputChannels);
    if (asioError != ASE_OK || outputChannels <= 0)
    {
        fail(L"ASIO getChannels failed for " + bus->deviceId + L": " + AsioDriverError(driver, asioError));
        return;
    }

    bus->channelCount = std::clamp<int>(std::min<long>(outputChannels, bus->channelCount), 1, MaxRouterChannels);

    ASIOSampleRate currentRate = 0.0;
    asioError = driver->getSampleRate(&currentRate);
    const bool hasCurrentRate = asioError == ASE_OK && currentRate >= 8000.0 && currentRate <= 768000.0;
    bus->sampleRate = hasCurrentRate ? static_cast<int>(std::llround(currentRate)) : RouterSampleRate;

    long minBuffer = 0;
    long maxBuffer = 0;
    long preferredBuffer = 0;
    long granularity = 0;
    asioError = driver->getBufferSize(&minBuffer, &maxBuffer, &preferredBuffer, &granularity);
    if (asioError != ASE_OK)
    {
        fail(L"ASIO getBufferSize failed for " + bus->deviceId + L": " + AsioDriverError(driver, asioError));
        return;
    }

    const long bufferSize = preferredBuffer > 0 ? preferredBuffer : (minBuffer > 0 ? minBuffer : 512);
    bus->asioBufferSize = bufferSize;
    ConfigureBusBuffering(bus, static_cast<int>(bufferSize));

    const int routedChannelLimit = std::clamp(bus->activeChannelCount > 0 ? bus->activeChannelCount : bus->channelCount, 1, bus->channelCount);
    std::array<int, 2> bufferCountAttempts { routedChannelLimit, bus->channelCount };
    ASIOError lastCreateError = ASE_OK;

    for (const int attemptChannels : bufferCountAttempts)
    {
        if (attemptChannels <= 0 || (!bus->asioBuffers.empty() && attemptChannels == bus->asioBufferChannels))
        {
            continue;
        }

        bus->asioBuffers.assign(static_cast<size_t>(attemptChannels), ASIOBufferInfo {});
        bus->asioChannels.assign(static_cast<size_t>(attemptChannels), ASIOChannelInfo {});
        bus->asioBufferChannels = attemptChannels;

        for (int channel = 0; channel < attemptChannels; ++channel)
        {
            bus->asioBuffers[channel].isInput = ASIOFalse;
            bus->asioBuffers[channel].channelNum = channel;
        }

        asioError = driver->createBuffers(bus->asioBuffers.data(), attemptChannels, bufferSize, &g_asioCallbacks);
        if (asioError == ASE_OK)
        {
            buffersCreated = true;
            break;
        }

        lastCreateError = asioError;
        bus->asioBuffers.clear();
        bus->asioChannels.clear();
        bus->asioBufferChannels = 0;
    }

    if (!buffersCreated)
    {
        fail(L"ASIO createBuffers failed for " + bus->deviceId + L" using " + std::to_wstring(routedChannelLimit) +
            L" routed channel buffer(s): " + AsioDriverError(driver, lastCreateError));
        return;
    }

    for (int channel = 0; channel < bus->asioBufferChannels; ++channel)
    {
        bus->asioChannels[channel].channel = channel;
        bus->asioChannels[channel].isInput = ASIOFalse;
        bus->asioChannels[channel].type = ASIOSTFloat32LSB;
        if (driver->getChannelInfo(&bus->asioChannels[channel]) != ASE_OK)
        {
            bus->asioChannels[channel].type = ASIOSTFloat32LSB;
        }
    }

    g_asioCallbackBus.store(bus, std::memory_order_release);
    asioError = driver->start();
    if (asioError != ASE_OK)
    {
        fail(L"ASIO start failed for " + bus->deviceId + L": " + AsioDriverError(driver, asioError));
        return;
    }

    started = true;
    bus->initHr = S_OK;
    SetEvent(bus->readyEvent);

    WaitForSingleObject(bus->stopEvent, INFINITE);

    CleanupAsioDriver(bus, driver, started, buffersCreated);
    if (shouldCoUninitialize)
    {
        CoUninitialize();
    }
}

void OutputRenderThread(OutputBus* bus)
{
    if (bus != nullptr && bus->backend == OutputBackend::Asio)
    {
        AsioOutputThread(bus);
        return;
    }

    WasapiOutputThread(bus);
}

class ActivateCompletionHandler final :
    public Microsoft::WRL::RuntimeClass<
        Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
        Microsoft::WRL::FtmBase,
        IActivateAudioInterfaceCompletionHandler>
{
public:
    HRESULT RuntimeClassInitialize()
    {
        event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        return event_ != nullptr ? S_OK : HRESULT_FROM_WIN32(GetLastError());
    }

    ~ActivateCompletionHandler()
    {
        if (event_ != nullptr)
        {
            CloseHandle(event_);
        }
    }

    IFACEMETHOD(ActivateCompleted)(IActivateAudioInterfaceAsyncOperation* operation) override
    {
        if (operation != nullptr)
        {
            IUnknown* unknown = nullptr;
            result_ = operation->GetActivateResult(&activateResult_, &unknown);
            if (SUCCEEDED(result_))
            {
                activated_.Attach(unknown);
            }
        }

        SetEvent(event_);
        return S_OK;
    }

    HANDLE Event() const { return event_; }
    HRESULT Result() const { return FAILED(result_) ? result_ : activateResult_; }
    HRESULT OperationResult() const { return result_; }
    HRESULT ActivateResult() const { return activateResult_; }

    HRESULT DetachAudioClient(IAudioClient** client)
    {
        if (client == nullptr)
        {
            return E_POINTER;
        }

        *client = nullptr;
        HRESULT hr = Result();
        if (FAILED(hr))
        {
            return hr;
        }

        if (activated_ == nullptr)
        {
            return E_POINTER;
        }

        return activated_->QueryInterface(IID_PPV_ARGS(client));
    }

private:
    HANDLE event_ = nullptr;
    HRESULT result_ = E_UNEXPECTED;
    HRESULT activateResult_ = E_UNEXPECTED;
    Microsoft::WRL::ComPtr<IUnknown> activated_;
};

HRESULT ActivateProcessLoopbackClient(DWORD processId, IAudioClient** audioClient, std::wstring& detail)
{
    if (audioClient == nullptr)
    {
        detail = L"audioClient output pointer was null";
        return E_POINTER;
    }

    *audioClient = nullptr;

    auto* activationParams = static_cast<AUDIOCLIENT_ACTIVATION_PARAMS*>(CoTaskMemAlloc(sizeof(AUDIOCLIENT_ACTIVATION_PARAMS)));
    if (activationParams == nullptr)
    {
        detail = L"CoTaskMemAlloc for AUDIOCLIENT_ACTIVATION_PARAMS failed";
        return E_OUTOFMEMORY;
    }

    ZeroMemory(activationParams, sizeof(AUDIOCLIENT_ACTIVATION_PARAMS));
    activationParams->ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
    activationParams->ProcessLoopbackParams.TargetProcessId = processId;
    activationParams->ProcessLoopbackParams.ProcessLoopbackMode = PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;

    PROPVARIANT variant;
    PropVariantInit(&variant);
    variant.vt = VT_BLOB;
    variant.blob.cbSize = sizeof(AUDIOCLIENT_ACTIVATION_PARAMS);
    variant.blob.pBlobData = reinterpret_cast<BYTE*>(activationParams);

    Microsoft::WRL::ComPtr<ActivateCompletionHandler> handler;
    HRESULT hr = Microsoft::WRL::MakeAndInitialize<ActivateCompletionHandler>(&handler);
    if (FAILED(hr))
    {
        PropVariantClear(&variant);
        detail = L"MakeAndInitialize<ActivateCompletionHandler> failed: " + HresultText(hr);
        return hr;
    }

    ComPtr<IActivateAudioInterfaceAsyncOperation> operation;
    hr = ActivateAudioInterfaceAsync(
        VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK,
        __uuidof(IAudioClient),
        &variant,
        handler.Get(),
        operation.Put());

    if (FAILED(hr))
    {
        detail = L"ActivateAudioInterfaceAsync returned immediately: " + HresultText(hr);
    }
    else
    {
        DWORD wait = WaitForSingleObject(handler->Event(), 5000);
        if (wait != WAIT_OBJECT_0)
        {
            hr = HRESULT_FROM_WIN32(WAIT_TIMEOUT);
            detail = L"Timed out waiting for ActivateCompleted callback";
        }
        else
        {
            const HRESULT operationHr = handler->OperationResult();
            const HRESULT activationHr = handler->ActivateResult();
            hr = handler->DetachAudioClient(audioClient);
            if (FAILED(operationHr))
            {
                detail = L"IActivateAudioInterfaceAsyncOperation::GetActivateResult failed: " + HresultText(operationHr);
            }
            else if (FAILED(activationHr))
            {
                detail = L"Process-loopback activation result failed: " + HresultText(activationHr);
            }
            else if (FAILED(hr))
            {
                detail = L"Activated object did not provide IAudioClient: " + HresultText(hr);
            }
            else
            {
                detail = L"Process-loopback activation succeeded";
            }
        }
    }

    PropVariantClear(&variant);
    return hr;
}

float ReadPcmSample(const BYTE* data, const WAVEFORMATEX* format, UINT32 frame, int channel)
{
    const int bytesPerSample = format->wBitsPerSample / 8;
    const BYTE* sample = data + (frame * format->nBlockAlign) + (channel * bytesPerSample);

    const bool isExtensible = format->wFormatTag == WAVE_FORMAT_EXTENSIBLE && format->cbSize >= (sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX));
    const WAVEFORMATEXTENSIBLE* ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(format);
    const bool isFloat = format->wFormatTag == WAVE_FORMAT_IEEE_FLOAT || (isExtensible && IsEqualGUID(ext->SubFormat, SubFormatIeeeFloat));

    if (isFloat && format->wBitsPerSample == 32)
    {
        float value = 0.0f;
        memcpy(&value, sample, sizeof(float));
        return std::isfinite(value) ? value : 0.0f;
    }

    if (format->wBitsPerSample == 16)
    {
        int16_t value = 0;
        memcpy(&value, sample, sizeof(value));
        return static_cast<float>(value) / 32768.0f;
    }

    if (format->wBitsPerSample == 24)
    {
        int32_t value = (static_cast<int32_t>(sample[0]) << 8) |
            (static_cast<int32_t>(sample[1]) << 16) |
            (static_cast<int32_t>(sample[2]) << 24);
        value >>= 8;
        return static_cast<float>(value) / 8388608.0f;
    }

    if (format->wBitsPerSample == 32)
    {
        int32_t value = 0;
        memcpy(&value, sample, sizeof(value));
        return static_cast<float>(value) / 2147483648.0f;
    }

    return 0.0f;
}

void ResampleAndPush(CaptureRoute* route, const std::vector<float>& left, const std::vector<float>& right, int inputRate)
{
    if (route == nullptr || route->bus == nullptr || left.empty() || inputRate <= 0)
    {
        return;
    }

    const int targetRate = std::clamp(route->bus->sampleRate, 8000, 768000);
    if (inputRate == targetRate)
    {
        route->resampleSourcePosition = 0.0;
        route->resampleInputRate = inputRate;
        route->resampleTargetRate = targetRate;
        PushToBus(route->bus, route->channelStart, route->channelCount, left, right);
        return;
    }

    if (route->resampleInputRate != inputRate || route->resampleTargetRate != targetRate ||
        route->resampleSourcePosition < 0.0 || route->resampleSourcePosition >= static_cast<double>(left.size()))
    {
        route->resampleSourcePosition = 0.0;
        route->resampleInputRate = inputRate;
        route->resampleTargetRate = targetRate;
    }

    const double step = static_cast<double>(inputRate) / static_cast<double>(targetRate);
    double sourcePosition = route->resampleSourcePosition;

    std::vector<float> resampledLeft;
    std::vector<float> resampledRight;
    resampledLeft.reserve(static_cast<size_t>((static_cast<double>(left.size()) + 1.0) / step) + 2);
    resampledRight.reserve(resampledLeft.capacity());

    while (sourcePosition < static_cast<double>(left.size()))
    {
        const size_t srcIndex = std::min(static_cast<size_t>(sourcePosition), left.size() - 1);
        const size_t nextIndex = std::min(srcIndex + 1, left.size() - 1);
        const float t = static_cast<float>(sourcePosition - static_cast<double>(srcIndex));

        resampledLeft.push_back(left[srcIndex] + ((left[nextIndex] - left[srcIndex]) * t));
        const float rightA = srcIndex < right.size() ? right[srcIndex] : left[srcIndex];
        const float rightB = nextIndex < right.size() ? right[nextIndex] : left[nextIndex];
        resampledRight.push_back(rightA + ((rightB - rightA) * t));

        sourcePosition += step;
    }

    route->resampleSourcePosition = sourcePosition - static_cast<double>(left.size());
    if (!resampledLeft.empty())
    {
        PushToBus(route->bus, route->channelStart, route->channelCount, resampledLeft, resampledRight);
    }
}
void ConvertAndPushPacket(CaptureRoute* route, const BYTE* data, UINT32 frames, DWORD flags, const WAVEFORMATEX* format)
{
    if (route == nullptr || format == nullptr || frames == 0)
    {
        return;
    }

    std::vector<float> left(frames);
    std::vector<float> right(frames);

    const int channels = std::max<int>(1, format->nChannels);
    const bool silent = (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0 || data == nullptr;

    for (UINT32 frame = 0; frame < frames; ++frame)
    {
        float l = 0.0f;
        float r = 0.0f;

        if (!silent)
        {
            l = ReadPcmSample(data, format, frame, 0);
            r = channels > 1 ? ReadPcmSample(data, format, frame, 1) : l;
        }

        if (route->channelCount == 1)
        {
            const float mono = (l + r) * 0.5f;
            left[frame] = mono;
            right[frame] = mono;
        }
        else
        {
            left[frame] = l;
            right[frame] = r;
        }
    }

    ResampleAndPush(route, left, right, static_cast<int>(format->nSamplesPerSec));
}

HRESULT InitializeCaptureClient(IAudioClient* audioClient, WAVEFORMATEX* format)
{
    constexpr DWORD flags = AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM;
    return audioClient->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 0, 0, format, nullptr);
}

WAVEFORMATEX MakeCaptureFormat(int sampleRate)
{
    WAVEFORMATEX format {};
    format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    format.nChannels = 2;
    format.nSamplesPerSec = static_cast<DWORD>(std::clamp(sampleRate, 8000, 768000));
    format.wBitsPerSample = 32;
    format.nBlockAlign = static_cast<WORD>(format.nChannels * format.wBitsPerSample / 8);
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
    format.cbSize = 0;
    return format;
}

void CaptureThread(CaptureRoute* route)
{
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    ComPtr<IAudioClient> audioClient;
    if (route->audioClient == nullptr)
    {
        route->error = L"Capture has no activated audio client for PID " + std::to_wstring(route->processId);
        SetStatus(route->error);
        CoUninitialize();
        return;
    }

    route->audioClient->AddRef();
    audioClient.Attach(route->audioClient);

    WAVEFORMATEX captureFormat = MakeCaptureFormat(route->bus != nullptr ? route->bus->sampleRate : RouterSampleRate);
    WAVEFORMATEX* mixFormat = &captureFormat;
    HRESULT hr = S_OK;

    HANDLE captureEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (captureEvent == nullptr)
    {
        route->error = L"Capture event creation failed for PID " + std::to_wstring(route->processId);
        SetStatus(route->error);
        CoUninitialize();
        return;
    }

    hr = InitializeCaptureClient(audioClient.Get(), mixFormat);
    if (SUCCEEDED(hr))
    {
        hr = audioClient->SetEventHandle(captureEvent);
    }

    ComPtr<IAudioCaptureClient> captureClient;
    if (SUCCEEDED(hr))
    {
        hr = audioClient->GetService(IID_PPV_ARGS(captureClient.Put()));
    }

    if (SUCCEEDED(hr))
    {
        hr = audioClient->Start();
    }

    if (FAILED(hr))
    {
        route->error = L"Capture init failed for PID " + std::to_wstring(route->processId) +
            L" using explicit 44.1 kHz stereo PCM process-loopback format: " + HresultText(hr);
        SetStatus(route->error);
        CloseHandle(captureEvent);
        CoUninitialize();
        return;
    }

    HANDLE waitHandles[] = { route->stopEvent, captureEvent };
    bool keepRunning = true;
    while (keepRunning)
    {
        DWORD wait = WaitForMultipleObjects(2, waitHandles, FALSE, 2000);
        if (wait == WAIT_OBJECT_0)
        {
            keepRunning = false;
            break;
        }

        UINT32 packetFrames = 0;
        HRESULT packetHr = captureClient->GetNextPacketSize(&packetFrames);
        while (SUCCEEDED(packetHr) && packetFrames > 0)
        {
            BYTE* data = nullptr;
            UINT32 frames = 0;
            DWORD flags = 0;
            UINT64 devicePosition = 0;
            UINT64 qpcPosition = 0;
            packetHr = captureClient->GetBuffer(&data, &frames, &flags, &devicePosition, &qpcPosition);
            if (FAILED(packetHr))
            {
                break;
            }

            ConvertAndPushPacket(route, data, frames, flags, mixFormat);
            captureClient->ReleaseBuffer(frames);
            packetHr = captureClient->GetNextPacketSize(&packetFrames);
        }
    }

    audioClient->Stop();
    CloseHandle(captureEvent);
    CoUninitialize();
}

void InternalStop()
{
    std::vector<std::unique_ptr<CaptureRoute>> routes;
    std::vector<std::unique_ptr<OutputBus>> buses;

    {
        std::lock_guard lock(g_stateMutex);
        routes.swap(g_routes);
        buses.swap(g_buses);
        g_running = false;
        g_status = L"Stopped.";
    }

    for (auto& route : routes)
    {
        if (route->stopEvent != nullptr)
        {
            SetEvent(route->stopEvent);
        }
    }

    for (auto& bus : buses)
    {
        if (bus->stopEvent != nullptr)
        {
            SetEvent(bus->stopEvent);
        }
    }

    for (auto& route : routes)
    {
        if (route->thread.joinable())
        {
            route->thread.join();
        }
    }

    for (auto& bus : buses)
    {
        if (bus->thread.joinable())
        {
            bus->thread.join();
        }
    }

    for (auto& meter : g_meters)
    {
        meter.store(0.0f, std::memory_order_relaxed);
    }
}
}

extern "C" __declspec(dllexport) int __cdecl ElkaPl_ListProcesses(wchar_t* buffer, int bufferChars)
{
    HRESULT coHr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool shouldCoUninitialize = coHr == S_OK || coHr == S_FALSE;

    std::vector<AudioSessionSource> sources;
    if (SUCCEEDED(coHr) || coHr == RPC_E_CHANGED_MODE)
    {
        ComPtr<IMMDeviceEnumerator> enumerator;
        HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(enumerator.Put()));
        if (SUCCEEDED(hr))
        {
            AppendActiveAudioSessions(enumerator.Get(), sources);
        }
    }

    std::sort(sources.begin(), sources.end(), [](const AudioSessionSource& a, const AudioSessionSource& b)
    {
        const int nameCompare = _wcsicmp(a.processName.c_str(), b.processName.c_str());
        if (nameCompare != 0)
        {
            return nameCompare < 0;
        }

        const int endpointCompare = _wcsicmp(a.endpointName.c_str(), b.endpointName.c_str());
        if (endpointCompare != 0)
        {
            return endpointCompare < 0;
        }

        return a.processId < b.processId;
    });

    std::wstringstream text;
    for (const auto& source : sources)
    {
        text << source.processId << L'\t'
            << SanitizeListField(source.processName) << L'\t'
            << SanitizeListField(source.endpointName) << L'\t'
            << SanitizeListField(source.sessionName) << L'\n';
    }

    const std::wstring result = text.str();
    CopyWideText(result, buffer, bufferChars);

    if (shouldCoUninitialize)
    {
        CoUninitialize();
    }

    return static_cast<int>(result.size() + 1);
}

extern "C" __declspec(dllexport) int __cdecl ElkaPl_ListRenderDevices(wchar_t* buffer, int bufferChars)
{
    HRESULT coHr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool shouldCoUninitialize = coHr == S_OK || coHr == S_FALSE;

    std::wstringstream text;
    if (SUCCEEDED(coHr) || coHr == RPC_E_CHANGED_MODE)
    {
        ComPtr<IMMDeviceEnumerator> enumerator;
        HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(enumerator.Put()));
        if (SUCCEEDED(hr))
        {
            ComPtr<IMMDeviceCollection> collection;
            hr = enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, collection.Put());
            if (SUCCEEDED(hr))
            {
                UINT count = 0;
                collection->GetCount(&count);
                for (UINT i = 0; i < count; ++i)
                {
                    ComPtr<IMMDevice> device;
                    if (FAILED(collection->Item(i, device.Put())))
                    {
                        continue;
                    }

                    LPWSTR id = nullptr;
                    if (SUCCEEDED(device->GetId(&id)) && id != nullptr)
                    {
                        text << L"WASAPI" << L'\t' << WasapiOutputPrefix << id << L'\t' << GetDeviceChannelCount(device.Get()) << L'\t' << ReadFriendlyName(device.Get()) << L'\n';
                        CoTaskMemFree(id);
                    }
                }
            }
        }
    }


    if (SUCCEEDED(coHr) || coHr == RPC_E_CHANGED_MODE)
    {
        for (const auto& driver : EnumerateAsioDrivers())
        {
            text << L"ASIO" << L'\t' << AsioOutputPrefix << driver.clsidText << L'\t'
                << driver.outputChannels << L'\t' << SanitizeListField(driver.name) << L'\n';
        }
    }    const std::wstring result = text.str();
    CopyWideText(result, buffer, bufferChars);
    if (shouldCoUninitialize)
    {
        CoUninitialize();
    }

    return static_cast<int>(result.size() + 1);
}
extern "C" __declspec(dllexport) int __cdecl ElkaPl_Start(const ElkaPlRouteSpec* routes, int routeCount, wchar_t* message, int messageChars)
{
    InternalStop();

    if (routes == nullptr || routeCount <= 0)
    {
        CopyWideText(L"No routes were provided.", message, messageChars);
        return 0;
    }

    std::vector<std::unique_ptr<OutputBus>> buses;
    std::vector<std::unique_ptr<CaptureRoute>> captures;
    std::map<std::wstring, OutputBus*> busByDevice;
    std::wstring selectedOutputKey;

    for (int i = 0; i < routeCount; ++i)
    {
        const ElkaPlRouteSpec& spec = routes[i];
        if (!spec.Enabled || spec.ProcessId == 0)
        {
            continue;
        }

        const std::wstring requestedDeviceId = spec.DeviceId;
        const OutputBackend backend = ParseOutputBackend(requestedDeviceId);
        const std::wstring deviceId = StripOutputPrefix(requestedDeviceId, backend);
        const int backendMaxChannels = backend == OutputBackend::Asio ? MaxRouterChannels : DefaultOutputChannels;
        const int channelCount = std::clamp(spec.ChannelCount, 1, 2);
        const int outputChannelCount = std::clamp(spec.OutputChannelCount > 0 ? spec.OutputChannelCount : DefaultOutputChannels, 1, backendMaxChannels);
        if (deviceId.empty() || spec.ChannelStart < 0 || spec.ChannelStart >= outputChannelCount || spec.ChannelStart + channelCount > outputChannelCount)
        {
            continue;
        }

        const std::wstring deviceKey = OutputBackendName(backend) + L":" + deviceId;
        if (selectedOutputKey.empty())
        {
            selectedOutputKey = deviceKey;
        }
        else if (selectedOutputKey != deviceKey)
        {
            CopyWideText(L"Only one selected output/backend is supported per router app instance.", message, messageChars);
            return 0;
        }

        OutputBus* bus = nullptr;
        auto existing = busByDevice.find(deviceKey);
        if (existing != busByDevice.end())
        {
            bus = existing->second;
        }
        else
        {
            auto newBus = std::make_unique<OutputBus>(deviceId, outputChannelCount, backend);
            bus = newBus.get();
            busByDevice.emplace(deviceKey, bus);
            buses.push_back(std::move(newBus));
        }

        bus->activeChannelCount = std::max(bus->activeChannelCount, spec.ChannelStart + channelCount);
        captures.push_back(std::make_unique<CaptureRoute>(spec.ProcessId, spec.ChannelStart, channelCount, bus));
    }

    if (captures.empty() || buses.empty())
    {
        CopyWideText(L"No valid enabled routes were found.", message, messageChars);
        return 0;
    }

    HRESULT coHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool shouldCoUninitialize = coHr == S_OK || coHr == S_FALSE;
    if (coHr == RPC_E_CHANGED_MODE)
    {
        CopyWideText(L"Process-loopback activation must start from the app UI STA thread, but the current thread is already MTA.", message, messageChars);
        return 0;
    }

    if (FAILED(coHr))
    {
        CopyWideText(L"COM initialization failed before process-loopback activation: " + HresultText(coHr), message, messageChars);
        return 0;
    }

    for (auto& capture : captures)
    {
        std::wstring activationDetail;
        HRESULT hr = ActivateProcessLoopbackClient(capture->processId, &capture->audioClient, activationDetail);
        if (FAILED(hr))
        {
            if (shouldCoUninitialize)
            {
                CoUninitialize();
            }

            const std::wstring error = L"Capture activation failed for PID " + std::to_wstring(capture->processId) +
                L" (" + GetProcessName(capture->processId) + L") on UI STA thread: " + HresultText(hr) +
                L". Stage: " + activationDetail;
            CopyWideText(error, message, messageChars);
            return 0;
        }
    }

    if (shouldCoUninitialize)
    {
        CoUninitialize();
    }

    for (auto& bus : buses)
    {
        bus->thread = std::thread(OutputRenderThread, bus.get());
    }

    for (auto& bus : buses)
    {
        WaitForSingleObject(bus->readyEvent, 7000);
        if (FAILED(bus->initHr))
        {
            const std::wstring error = !bus->error.empty() ? bus->error : L"Output init failed: " + HresultText(bus->initHr);
            for (auto& pendingBus : buses)
            {
                SetEvent(pendingBus->stopEvent);
            }

            for (auto& pendingBus : buses)
            {
                if (pendingBus->thread.joinable())
                {
                    pendingBus->thread.join();
                }
            }

            CopyWideText(error, message, messageChars);
            return 0;
        }
    }

    for (auto& capture : captures)
    {
        capture->thread = std::thread(CaptureThread, capture.get());
    }

    const int captureCount = static_cast<int>(captures.size());
    const int busCount = static_cast<int>(buses.size());

    {
        std::lock_guard lock(g_stateMutex);
        g_buses.swap(buses);
        g_routes.swap(captures);
        g_running = true;

        std::wstringstream status;
        status << L"Started " << captureCount << L" process route";
        if (captureCount != 1)
        {
            status << L"s";
        }

        status << L" across " << busCount << L" output endpoint";
        if (busCount != 1)
        {
            status << L"s";
        }

        status << L". This is process-loopback tap mode, not true Windows endpoint redirection.";
        g_status = status.str();
        CopyWideText(g_status, message, messageChars);
    }

    return 1;
}

extern "C" __declspec(dllexport) void __cdecl ElkaPl_Stop()
{
    InternalStop();
}

extern "C" __declspec(dllexport) int __cdecl ElkaPl_GetMeters(float* meters, int meterCount)
{
    if (meters == nullptr || meterCount <= 0)
    {
        return 0;
    }

    const int count = std::min(meterCount, MaxRouterChannels);
    for (int i = 0; i < count; ++i)
    {
        meters[i] = g_meters[i].load(std::memory_order_relaxed);
    }

    return count;
}

extern "C" __declspec(dllexport) int __cdecl ElkaPl_GetStatus(wchar_t* buffer, int bufferChars)
{
    std::wstring status;
    {
        std::lock_guard lock(g_stateMutex);
        status = g_status;
        if (g_running)
        {
            bool routeError = false;
            for (const auto& route : g_routes)
            {
                if (!route->error.empty())
                {
                    status = route->error;
                    routeError = true;
                    break;
                }
            }

            if (!routeError && !g_buses.empty())
            {
                std::wstringstream detail;
                detail << status;
                for (const auto& bus : g_buses)
                {
                    std::lock_guard busLock(bus->mutex);
                    detail << L" | " << OutputBackendName(bus->backend)
                        << L" " << bus->sampleRate << L" Hz"
                        << L", buffer " << (bus->backend == OutputBackend::Asio ? bus->asioBufferSize : bus->prebufferFrames) << L" frames"
                        << L", pre " << bus->prebufferFrames
                        << L", underruns " << bus->underrunCount
                        << L", overruns " << bus->overrunCount;
                }

                status = detail.str();
            }
        }
    }

    CopyWideText(status, buffer, bufferChars);
    return static_cast<int>(status.size() + 1);
}











