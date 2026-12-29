#if defined(KNX_IP_WIFI) || defined(KNX_IP_LAN)
#include "NtpTimeProvider.h"
#include "Module.h"

#ifdef ParamNET_NTP
#ifdef ARDUINO_ARCH_ESP32
#if defined(ESP_IDF_VERSION) && ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 0)
#define SNTP_GETREACHABILITY esp_sntp_getreachability
#else
#define SNTP_GETREACHABILITY sntp_getreachability
#endif
#include "esp_sntp.h"

OpenKNX::Network::NtpTimeProvider* OpenKNX::Network::NtpTimeProvider::currentInstance = nullptr;
#endif
#ifdef ARDUINO_ARCH_ESP8266
#include <coredecls.h>
#include <lwip/apps/sntp.h>

volatile bool OpenKNX::Network::NtpTimeProvider::_received = false;
#endif

namespace OpenKNX
{
    namespace Network
    {

        void NtpTimeProvider::logInformation()
        {
            if (!_initialized || strlen((const char*)ParamNET_NTPServer) == 0)
            {
                logInfoP("Timeprovider: NTP (%s)", "unconfigured");
                return;
            };

            logInfoP("Timeprovider: NTP (%s)", ParamNET_NTPServer);
#ifdef ARDUINO_ARCH_ESP32
            logIndentUp();
            switch (sntp_get_sync_status())
            {
                case sntp_sync_status_t::SNTP_SYNC_STATUS_COMPLETED:
                    logInfoP("Time synchronized");
                    break;
                case sntp_sync_status_t::SNTP_SYNC_STATUS_IN_PROGRESS:
                    logInfoP("Time synchronization in progress");
                    break;
                case sntp_sync_status_t::SNTP_SYNC_STATUS_RESET:
                    logInfoP("Time synchronization reset");
                    break;
            }
            bool serverFound = false;
            bool reachable = false;
            for (size_t i = 0; esp_sntp_getservername(i); i++)
            {
                if ((int)SNTP_GETREACHABILITY(i))
                    reachable = true;
                serverFound = true;
            }
            if (serverFound)
                logInfoP("NTP Server %s: %s", ParamNET_NTPServer, reachable ? "reachable" : "not reachable or not used");
            else
                logErrorP("No NTP server configured");

            logIndentDown();
#endif
#ifdef ARDUINO_ARCH_ESP8266
            logIndentUp();
            logInfoP(_synchronized ? "Time synchronized" : "Time synchronization in progress");
            logIndentDown();
#endif
        }

        const std::string NtpTimeProvider::logPrefix()
        {
            return "Time<NTP>";
        }

        void NtpTimeProvider::setup()
        {
            if (strlen((const char*)ParamNET_NTPServer) > 0)
            {
#ifdef ARDUINO_ARCH_ESP32
                // Configure the NTP server 3 times because the DNS should be queried multible times to return differnt IP addresses
                if (esp_sntp_enabled()) esp_sntp_stop();
                esp_sntp_setservername(0, (const char*)ParamNET_NTPServer);
                esp_sntp_setservername(1, (const char*)ParamNET_NTPServer);
                esp_sntp_setservername(2, (const char*)ParamNET_NTPServer);

                currentInstance = this;
                esp_sntp_set_time_sync_notification_cb([](struct timeval* tv) {
                    currentInstance->timeSet();
                    esp_sntp_set_sync_mode(sntp_sync_mode_t::SNTP_SYNC_MODE_SMOOTH);
                });
                esp_sntp_set_sync_mode(sntp_sync_mode_t::SNTP_SYNC_MODE_IMMED);
                esp_sntp_setoperatingmode(esp_sntp_operatingmode_t::ESP_SNTP_OPMODE_POLL);
                esp_sntp_init();
#endif
#ifdef ARDUINO_ARCH_ESP8266
                strncpy(_server, (const char*)ParamNET_NTPServer, sizeof(_server) - 1); // started by loop()
#endif
                _initialized = true;
            }
            else
            {
                logErrorP("No NTP server configured");
            }
        }

        void NtpTimeProvider::loop()
        {
#ifdef ARDUINO_ARCH_RP2040
            if (_syncInProgress) return;
            if (!_initialized) return;

            if (openknxNetwork.established() && (!_lastSync || delayCheck(_lastSync, 3600000))) // check every 1 hour
            {
                _syncInProgress = true;
                logInfoP("Synchronize time with ntp server");
                openknx.common.skipLooptimeWarning();
                openknx.loop();
                NTP.begin((const char*)ParamNET_NTPServer, (const char*)ParamNET_NTPServer); // not working on setup()
                const bool synced = NTP.waitSet(
                    []() {
                        openknx.common.skipLooptimeWarning();
                        openknx.loop();
                    });
                openknx.common.skipLooptimeWarning();
                // Without an answer the clock is still unset (1970) -- don't report it.
                if (synced)
                    timeSet();
                else
                    logErrorP("No answer from %s", (const char*)ParamNET_NTPServer);
                _lastSync = millis();
                _syncInProgress = false;
            }
#endif
#ifdef ARDUINO_ARCH_ESP8266
            if (!_initialized) return;
            if (!_started)
            {
                if (!openknxNetwork.established()) return;
                _started = true;

                // Not configTime() of the core: it would replace the time zone set by the TimeManager
                settimeofday_cb([](bool fromSntp) {
                    if (fromSntp) _received = true;
                });
                sntp_stop();
                sntp_servermode_dhcp(0); // only the server of the ETS
                sntp_setoperatingmode(SNTP_OPMODE_POLL);
                sntp_setservername(0, _server);
                sntp_init();
            }

            if (!_received) return;
            _received = false;
            _synchronized = true;
            timeSet();
#endif
        }

        NtpTimeProvider::~NtpTimeProvider()
        {
            if (!_initialized) return;

#ifdef ARDUINO_ARCH_ESP32
            esp_sntp_stop();
            currentInstance = nullptr;
#endif
#ifdef ARDUINO_ARCH_ESP8266
            if (_started) sntp_stop();
#endif
        }

    } // namespace Network
} // namespace OpenKNX

#endif
#endif
