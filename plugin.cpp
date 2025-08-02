#include <spdlog/sinks/basic_file_sink.h>
#include <windows.h>
#include <mmsystem.h>
//#include <iostream>
//#include <filesystem>

#pragma comment(lib, "winmm.lib")

namespace logger = SKSE::log;

void SetupLog() {
    const auto logsFolder = SKSE::log::log_directory();
    if (!logsFolder) {
        SKSE::stl::report_and_fail("SKSE log_directory not provided, logs disabled.");
        return;
    }
    auto pluginName = SKSE::PluginDeclaration::GetSingleton()->GetName();
    const auto logFilePath = *logsFolder / std::format("{}.log", pluginName);
    auto fileLoggerPtr = std::make_shared<spdlog::sinks::basic_file_sink_mt>(logFilePath.string(), true);
    auto loggerPtr = std::make_shared<spdlog::logger>("log", std::move(fileLoggerPtr));
    spdlog::set_default_logger(std::move(loggerPtr));
    spdlog::set_level(spdlog::level::trace);
    spdlog::flush_on(spdlog::level::info);
}

class NotificationProxy {
public:
    static void Proxy(RE::HUDData::Type a_type, const char* a_message) {
        if (newGameInitialized) {
            target(a_type, a_message);
            return;
        }

        if (a_message) {
            latest = calendar->GetCurrentGameTime();
        }

        target(a_type, a_message);
    }

    inline static REL::Relocation<decltype(Proxy)> target;
    inline static RE::Calendar* calendar;
    inline static float latest;
    inline static bool newGameInitialized = false;
    inline static std::filesystem::path wavPath;
};

void MessageListener(SKSE::MessagingInterface::Message* message) {
    switch (message->type) {
        case SKSE::MessagingInterface::kPostLoad:
            NotificationProxy::wavPath = std::filesystem::current_path() / "Data" / "SKSE" / "Plugins" / "NewGameInitialized.wav";
            logger::info("Notifier sound path: {}", NotificationProxy::wavPath.string());
            break;
        case SKSE::MessagingInterface::kNewGame:
            std::thread([]() {
                while (!NotificationProxy::newGameInitialized) {
                    std::this_thread::sleep_for(std::chrono::seconds(5));

                    float gameTimePerSecond = 0.000230774f;
                    auto now = NotificationProxy::calendar->GetCurrentGameTime();
                    auto diff = now - NotificationProxy::latest;
                    logger::info("Latest: {}, Now: {}, Diff: {}", NotificationProxy::latest, now, diff);

                    if (diff > gameTimePerSecond * 20) {
                        logger::info("New game initialized");
                        NotificationProxy::newGameInitialized = true;

                        logger::info("Playing sound: {}", NotificationProxy::wavPath.string());
                        PlaySoundA(NotificationProxy::wavPath.string().c_str(), nullptr, SND_FILENAME | SND_ASYNC);
                    }
                }
            }).detach();
            break;
        case SKSE::MessagingInterface::kDataLoaded:
            NotificationProxy::calendar = RE::Calendar::GetSingleton();
            break;
        default:
            logger::info("Unknown system message of type: {}", message->type);
            break;
    }
}

SKSEPluginLoad(const SKSE::LoadInterface* skse) {
    Init(skse);
    SetupLog();

    SKSE::GetMessagingInterface()->RegisterListener(MessageListener);
    SKSE::AllocTrampoline(16);
    const auto base = RE::Offset::DebugNotification.address();
    const auto target = base + (REL::Module::GetRuntime() != REL::Module::Runtime::AE ? 0x19B : 0x31D);
    auto& trampoline = SKSE::GetTrampoline();
    NotificationProxy::target = trampoline.write_call<5>(target, NotificationProxy::Proxy);
    if (NotificationProxy::target.address()) {
        logger::info("Successfully hooked into NotificationProxy::Proxy");
    } else {
        logger::error("Failed to hook into NotificationProxy::Proxy");
    }

    return true;
}
