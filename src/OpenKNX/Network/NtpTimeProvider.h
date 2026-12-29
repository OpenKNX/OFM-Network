#if defined(KNX_IP_WIFI) || defined(KNX_IP_LAN)
#pragma once
#include "OpenKNX.h"
#include "knxprod.h"

#ifdef ParamNET_NTP
namespace OpenKNX
{
    namespace Network
    {

        class NtpTimeProvider : public OpenKNX::Time::TimeProvider
        {
            static NtpTimeProvider* currentInstance;

          protected:
            bool _initialized = false;
#ifdef ARDUINO_ARCH_RP2040
            int32_t _lastSync = 0;
            bool _syncInProgress = false;
#endif
#ifdef ARDUINO_ARCH_ESP8266
            char _server[51] = {}; // lwIP only keeps the pointer
            bool _started = false;
            bool _synchronized = false;
            static volatile bool _received; // set by the callback of the core
#endif

            const std::string logPrefix() override;
            void setup() override;
            void loop() override;
            void logInformation() override;
            ~NtpTimeProvider() override;
        };

    } // namespace Network
} // namespace OpenKNX

using NtpTimeProvider = OpenKNX::Network::NtpTimeProvider;
#endif
#endif
