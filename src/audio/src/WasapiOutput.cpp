// WASAPI shared-mode output. Every COM/WASAPI call happens on the sink's own
// thread (COM multithreaded apartment); other threads talk to it through flags.

#include "studio/audio/AudioOutput.h"

#include <windows.h>

#include <audioclient.h>
#include <avrt.h>
#include <mmdeviceapi.h>
#include <mmreg.h>
#include <wrl/client.h>

#include <initguid.h>  // defines PKEY_Device_FriendlyName in this file (selectany)
#include <functiondiscoverykeys_devpkey.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <future>
#include <mutex>
#include <optional>
#include <thread>

namespace studio::audio {

namespace {

using Microsoft::WRL::ComPtr;
using core::Error;
using core::ErrorCode;

// KSDATAFORMAT_SUBTYPE_IEEE_FLOAT, spelled out to avoid needing initguid/ksuser.lib.
constexpr GUID kSubtypeFloat = {0x00000003, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};

Error hrError(HRESULT hr, const char* what) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "0x%08lX", static_cast<unsigned long>(hr));
    const ErrorCode code = hr == static_cast<HRESULT>(0x80070490) /*E_NOTFOUND*/ ? ErrorCode::NotFound : ErrorCode::IoError;
    return Error{code, std::string(what) + " failed (HRESULT " + buf + ")"};
}

std::string friendlyName(IMMDevice* device) {
    ComPtr<IPropertyStore> props;
    PROPVARIANT value;
    PropVariantInit(&value);
    std::string name = "default output";
    if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &props)) &&
        SUCCEEDED(props->GetValue(PKEY_Device_FriendlyName, &value)) && value.vt == VT_LPWSTR && value.pwszVal) {
        const int n = WideCharToMultiByte(CP_UTF8, 0, value.pwszVal, -1, nullptr, 0, nullptr, nullptr);
        if (n > 1) {
            name.assign(static_cast<std::size_t>(n - 1), '\0');
            WideCharToMultiByte(CP_UTF8, 0, value.pwszVal, -1, name.data(), n, nullptr, nullptr);
        }
    }
    PropVariantClear(&value);
    return name;
}

std::int64_t qpc100ns() {
    static const std::int64_t freq = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return f.QuadPart;
    }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return c.QuadPart / freq * 10'000'000 + (c.QuadPart % freq) * 10'000'000 / freq;
}

class WasapiOutput final : public AudioSink {
public:
    WasapiOutput() = default;
    ~WasapiOutput() override {
        stop();
        {
            std::lock_guard lock(mutex_);
            quit_ = true;
        }
        wake_.notify_all();
        if (event_) SetEvent(event_);
        if (thread_.joinable()) thread_.join();
    }

    core::Result<void> open() {
        std::promise<core::Result<void>> ready;
        auto result = ready.get_future();
        thread_ = std::thread([this, &ready] { run(ready); });
        return result.get();
    }

    int sampleRate() const noexcept override { return rate_; }
    int channels() const noexcept override { return channels_; }
    std::string description() const override {
        return "WASAPI shared: " + deviceName_ + " (" + std::to_string(rate_) + " Hz, " + std::to_string(channels_) +
               " ch, buffer " + std::to_string(bufferFrames_ * 1000 / std::max(1, rate_)) + " ms)";
    }
    bool deviceLost() const noexcept override { return lost_.load(); }

    core::Result<void> start(Pull pull) override {
        stop();
        std::unique_lock lock(mutex_);
        pull_ = std::move(pull);
        startError_.reset();
        command_ = Command::Start;
        wake_.notify_all();
        if (event_) SetEvent(event_);
        if (!done_.wait_for(lock, std::chrono::seconds(3), [this] { return command_ == Command::None; })) {
            return Error{ErrorCode::IoError, "audio device did not start in time"};
        }
        if (startError_) return *startError_;
        return {};
    }

    void stop() override {
        std::unique_lock lock(mutex_);
        if (!running_) return;
        command_ = Command::Stop;
        wake_.notify_all();
        if (event_) SetEvent(event_);
        done_.wait_for(lock, std::chrono::seconds(3), [this] { return command_ == Command::None; });
    }

    std::int64_t playedFrames() const override {
        if (!running_.load()) return 0;
        const std::int64_t frames = clockFrames_.load();
        const std::int64_t at = clockQpc_.load();
        if (at == 0) return frames;
        // Extrapolate from the last device report, at most one buffer ahead.
        const std::int64_t extra = std::clamp<std::int64_t>((qpc100ns() - at) * rate_ / 10'000'000, 0, bufferFrames_);
        const std::int64_t estimate = std::min(frames + extra, written_.load());
        // Never go backwards: a device report can land behind an earlier extrapolation.
        std::int64_t seen = reported_.load();
        while (estimate > seen && !reported_.compare_exchange_weak(seen, estimate)) {
        }
        return std::max(estimate, seen);
    }

private:
    enum class Command { None, Start, Stop };

    void run(std::promise<core::Result<void>>& ready) {
        const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        DWORD taskIndex = 0;
        HANDLE mmcss = AvSetMmThreadCharacteristicsW(L"Pro Audio", &taskIndex);  // best effort
        if (auto r = initialize(); !r) {
            ready.set_value(r);
            cleanup(mmcss, co);
            return;
        }
        ready.set_value({});

        for (;;) {
            Command cmd = Command::None;
            {
                std::unique_lock lock(mutex_);
                if (!running_) {
                    wake_.wait(lock, [this] { return quit_ || command_ != Command::None; });
                }
                if (quit_) break;
                cmd = command_;
            }
            if (cmd == Command::Start) {
                handleStart();
            } else if (cmd == Command::Stop) {
                handleStop();
            } else if (running_) {
                WaitForSingleObject(event_, 200);
                std::lock_guard lock(mutex_);
                if (command_ == Command::None && !quit_) fill();
                updateClock();
            }
        }
        if (running_) client_->Stop();
        cleanup(mmcss, co);
    }

    core::Result<void> initialize() {
        ComPtr<IMMDeviceEnumerator> enumerator;
        HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator));
        if (FAILED(hr)) return hrError(hr, "create device enumerator");
        ComPtr<IMMDevice> device;
        if (hr = enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device); FAILED(hr)) {
            return hrError(hr, "find default audio output");
        }
        deviceName_ = friendlyName(device.Get());
        if (hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(client_.GetAddressOf()));
            FAILED(hr)) {
            return hrError(hr, "activate audio client");
        }
        WAVEFORMATEX* mix = nullptr;
        if (hr = client_->GetMixFormat(&mix); FAILED(hr)) return hrError(hr, "get mix format");
        rate_ = static_cast<int>(mix->nSamplesPerSec);
        channels_ = mix->nChannels;
        DWORD mask = channels_ == 1 ? SPEAKER_FRONT_CENTER : (SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT);
        if (mix->wFormatTag == WAVE_FORMAT_EXTENSIBLE) mask = reinterpret_cast<WAVEFORMATEXTENSIBLE*>(mix)->dwChannelMask;
        CoTaskMemFree(mix);

        // Always 32-bit float at the mix rate; WASAPI converts if the engine format differs.
        WAVEFORMATEXTENSIBLE fmt{};
        fmt.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
        fmt.Format.nChannels = static_cast<WORD>(channels_);
        fmt.Format.nSamplesPerSec = static_cast<DWORD>(rate_);
        fmt.Format.wBitsPerSample = 32;
        fmt.Format.nBlockAlign = static_cast<WORD>(4 * channels_);
        fmt.Format.nAvgBytesPerSec = fmt.Format.nSamplesPerSec * fmt.Format.nBlockAlign;
        fmt.Format.cbSize = sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX);
        fmt.Samples.wValidBitsPerSample = 32;
        fmt.dwChannelMask = mask;
        fmt.SubFormat = kSubtypeFloat;

        const DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                            AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
        constexpr REFERENCE_TIME kBuffer = 1'000'000;  // 100 ms
        if (hr = client_->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, kBuffer, 0, &fmt.Format, nullptr); FAILED(hr)) {
            return hrError(hr, "initialise audio client");
        }
        event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!event_) return Error{ErrorCode::Internal, "CreateEvent failed"};
        if (hr = client_->SetEventHandle(event_); FAILED(hr)) return hrError(hr, "set audio event");
        UINT32 frames = 0;
        if (hr = client_->GetBufferSize(&frames); FAILED(hr)) return hrError(hr, "get buffer size");
        bufferFrames_ = frames;
        if (hr = client_->GetService(IID_PPV_ARGS(&render_)); FAILED(hr)) return hrError(hr, "get render client");
        if (hr = client_->GetService(IID_PPV_ARGS(&clock_)); FAILED(hr)) return hrError(hr, "get audio clock");
        if (hr = clock_->GetFrequency(&clockFrequency_); FAILED(hr) || clockFrequency_ == 0) {
            return hrError(hr, "get audio clock frequency");
        }
        return {};
    }

    void handleStart() {
        std::lock_guard lock(mutex_);
        written_ = 0;
        clockFrames_ = 0;
        clockQpc_ = 0;
        reported_ = 0;
        lost_ = false;
        fill();  // prefill the whole buffer so playback starts without a gap
        const HRESULT hr = client_->Start();
        if (FAILED(hr)) {
            startError_ = hrError(hr, "start audio");
        } else {
            running_ = true;
        }
        command_ = Command::None;
        done_.notify_all();
    }

    void handleStop() {
        std::lock_guard lock(mutex_);
        client_->Stop();
        client_->Reset();  // drop queued audio; the next start begins at position 0
        running_ = false;
        pull_ = nullptr;
        command_ = Command::None;
        done_.notify_all();
    }

    // Called with mutex_ held.
    void fill() {
        if (lost_) return;
        UINT32 padding = 0;
        HRESULT hr = client_->GetCurrentPadding(&padding);
        if (hr == AUDCLNT_E_DEVICE_INVALIDATED) {
            lost_ = true;
            return;
        }
        if (FAILED(hr) || padding >= bufferFrames_) return;
        const UINT32 frames = static_cast<UINT32>(bufferFrames_) - padding;
        BYTE* data = nullptr;
        hr = render_->GetBuffer(frames, &data);
        if (hr == AUDCLNT_E_DEVICE_INVALIDATED) {
            lost_ = true;
            return;
        }
        if (FAILED(hr)) return;
        auto* out = reinterpret_cast<float*>(data);
        const std::size_t got = pull_ ? std::min<std::size_t>(pull_(out, frames), frames) : 0;
        if (got < frames) {
            std::memset(out + got * channels_, 0, (frames - got) * sizeof(float) * channels_);
        }
        render_->ReleaseBuffer(frames, 0);
        written_ += frames;
    }

    void updateClock() {
        UINT64 pos = 0;
        UINT64 qpc = 0;
        if (SUCCEEDED(clock_->GetPosition(&pos, &qpc))) {
            clockFrames_ = static_cast<std::int64_t>(pos * static_cast<UINT64>(rate_) / clockFrequency_);
            clockQpc_ = static_cast<std::int64_t>(qpc);
        }
    }

    void cleanup(HANDLE mmcss, HRESULT co) {
        clock_.Reset();
        render_.Reset();
        client_.Reset();
        if (event_) {
            CloseHandle(event_);
            event_ = nullptr;
        }
        if (mmcss) AvRevertMmThreadCharacteristics(mmcss);
        if (SUCCEEDED(co)) CoUninitialize();
    }

    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::condition_variable done_;
    Command command_ = Command::None;
    bool quit_ = false;
    std::optional<Error> startError_;
    Pull pull_;

    ComPtr<IAudioClient> client_;
    ComPtr<IAudioRenderClient> render_;
    ComPtr<IAudioClock> clock_;
    UINT64 clockFrequency_ = 0;
    HANDLE event_ = nullptr;
    std::string deviceName_;
    int rate_ = 0;
    int channels_ = 0;
    std::int64_t bufferFrames_ = 0;

    std::atomic<bool> running_{false};
    std::atomic<bool> lost_{false};
    std::atomic<std::int64_t> written_{0};
    std::atomic<std::int64_t> clockFrames_{0};
    std::atomic<std::int64_t> clockQpc_{0};
    mutable std::atomic<std::int64_t> reported_{0};  // highest value playedFrames() returned
};

}  // namespace

core::Result<std::unique_ptr<AudioSink>> openDefaultOutput() {
    auto out = std::make_unique<WasapiOutput>();
    if (auto r = out->open(); !r) return r.error();
    return std::unique_ptr<AudioSink>(std::move(out));
}

}  // namespace studio::audio
