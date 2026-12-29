#if defined(KNX_IP_WIFI) || defined(KNX_IP_LAN)
#pragma once
#include "OpenKNX.h"
#include "OpenKNX/Led/FunctionManager.h"
#include "OpenKNX/Network/Ping/Handler.h"
#include "OpenKNX/Network/TelegramJson.h" // defines OPENKNX_TELEGRAMJSON
// buildTelegramJson() converts the decoded value from Latin-15 to UTF-8.
#if defined(OPENKNX_WEBSERVER) || defined(OPENKNX_TELEGRAMJSON)
    #ifndef OPENKNX_CHARSET
        #define OPENKNX_CHARSET
    #endif
#endif
#ifdef OPENKNX_WEBSERVER
#include "OpenKNX/Network/Webserver/Webserver.h"
#endif
#ifdef OPENKNX_WEBCONSOLE
#include "OpenKNX/Network/Webserver/Webconsole.h"
#endif
#ifdef OPENKNX_WEBFS
#include "OpenKNX/Network/Webserver/FileManager.h"
#endif
#ifdef OPENKNX_WEBMONITOR
#include "OpenKNX/Network/Webserver/GroupMonitor.h"
#endif
#ifdef OPENKNX_TELEGRAMJSON
#include "OpenKNX/Network/GATable.h" // DPT lookup for the decoded value
#endif
#ifdef OPENKNX_MQTT
#include "OpenKNX/Network/MQTT/Module.h"
#endif
#ifdef OPENKNX_WEBCLIENT
#include "OpenKNX/Network/Webclient/Handler.h"
#endif
#include "strings.h"
#include <functional>

#if defined(ARDUINO_ARCH_ESP32)
#include <ESPmDNS.h>
#include <Preferences.h>
#include <vector>
#if defined(KNX_IP_LAN)
#include <ETH.h>
#define KNX_NETIF ETH
#elif defined(KNX_IP_WIFI)
#include <WiFi.h>
#endif
#elif defined(ARDUINO_ARCH_RP2040)
#ifndef OPENKNX_USB_EXCHANGE_IGNORE
#define HAS_USB
#endif

#ifndef OPENKNX_NET_SPI_SPEED
#define OPENKNX_NET_SPI_SPEED 28000000
#endif

#if defined(KNX_IP_LAN)
#include <W5500lwIP.h>
#include <lwip/dhcp.h>
#elif defined(KNX_IP_WIFI)
#include "LittleFS.h"
#include <WiFi.h>
#endif
#elif defined(ARDUINO_ARCH_ESP8266)
#ifndef KNX_IP_WIFI
#error "The ESP8266 is supported with WiFi only (KNX_IP_WIFI)"
#endif
#if defined(OPENKNX_WEBFS) || defined(OPENKNX_WEBCLIENT) || defined(OPENKNX_MQTT) || defined(OPENKNX_PING)
#error "OPENKNX_WEBFS, OPENKNX_WEBCLIENT, OPENKNX_MQTT and OPENKNX_PING are not available on ESP8266"
#endif
#include <ESP8266WiFi.h>
#include <vector>
#else
#pragma warn "Unsupported platform"
#endif

#ifdef HAS_USB
#include "UsbExchangeModule.h"
#endif

namespace OpenKNX::Led
{
    extern uint32_t g_ipLedActivity;
}

#if MASK_VERSION == 0x07B0 || MASK_VERSION == 0x091A
namespace TPUart
{
    class DataLinkLayer;
}
#endif

typedef std::function<void(bool)> NetworkChangeCallback;

namespace OpenKNX
{
    namespace Network
    {

        class Module : public OpenKNX::Module
        {
          public:
            const std::string name() override;
            const std::string version() override;
            void init() override;
            void loop(bool configured) override;
            void setup(bool configured) override;
            void resetNetwork();

            void savePower() override;
            bool restorePower() override;
            void showInformations() override;
            bool processCommand(const std::string cmd, bool debugKo);
            void showHelp() override;
            void showNetworkInformations(bool console = false);

            bool processFunctionProperty(uint8_t objectIndex, uint8_t propertyId, uint8_t length, uint8_t *data, uint8_t *resultData, uint8_t &resultLength) override;

#ifdef KNX_IP_WIFI
            void saveWifiSettings(const char *ssid, const char *passphrase, bool scheduleRebootToTakeEffect);
            void readWifiSettings();
#endif

#ifdef HAS_USB
            void fillNetworkFile(UsbExchangeFile *file);
#ifdef KNX_IP_WIFI
            void fillWifiFile(UsbExchangeFile *file);
            bool readWifiFile(UsbExchangeFile *file);
#endif
#endif

            void registerCallback(NetworkChangeCallback callback);

            bool connected();
            bool established();
            IPAddress localIP();
            IPAddress subnetMask();
            IPAddress gatewayIP();
            IPAddress nameServerIP();
            std::string phyMode();
            void macAddress(uint8_t *addr);
            const char *hostName() const { return _hostName; }
#ifdef KNX_IP_WIFI
            const char *ssid() const { return _wifiSSID; }
#endif
#if MASK_VERSION == 0x091A || MASK_VERSION == 0x57B0
            void setMulticastAddress(IPAddress address, bool rebootToTakeEffect);
#endif
#if MASK_VERSION == 0x07B0 || MASK_VERSION == 0x091A
            // Abstracts the BAU accessor difference: a plain TP device (0x07B0)
            // reaches its TP-UART via getDataLinkLayer(); a TP+IP router (0x091A)
            // via getSecondaryDataLinkLayer() -- getDataLinkLayer() there is the IP side.
            TPUart::DataLinkLayer &tpUart();
#endif

#ifdef OPENKNX_PING
            void ping(IPAddress target, std::function<void(IPAddress, bool, uint32_t)> callback = nullptr,
                      uint32_t timeoutMs = OPENKNX_PING_TIMEOUT);
            void ping(IPAddress target, std::function<void(IPAddress, bool)> callback,
                      uint8_t retries = 2, uint32_t timeoutMs = OPENKNX_PING_TIMEOUT);
            void ping(const std::string &host, std::function<void(IPAddress, bool, uint32_t)> callback = nullptr,
                      uint32_t timeoutMs = OPENKNX_PING_TIMEOUT);
            void ping(const std::string &host, std::function<void(IPAddress, bool)> callback,
                      uint8_t retries = 2, uint32_t timeoutMs = OPENKNX_PING_TIMEOUT);
#endif

#ifdef OPENKNX_WEBSERVER
            OpenKNX::Network::Webserver webserver;
#endif
#ifdef OPENKNX_WEBCONSOLE
            OpenKNX::Network::Webconsole webconsole;
#endif
#ifdef OPENKNX_WEBFS
            OpenKNX::Network::FileManager filemanager;
#endif
#if defined(OPENKNX_TELEGRAMJSON) && defined(OPENKNX_WEBMONITOR)
            OpenKNX::Network::GroupMonitor groupmonitor;
#endif
#ifdef OPENKNX_TELEGRAMJSON
            OpenKNX::Network::GATable gatable;
#endif
#ifdef OPENKNX_MQTT
            OpenKNX::Network::MQTT::Module mqtt;
#endif
#ifdef OPENKNX_WEBCLIENT
            OpenKNX::Network::Webclient::Handler webclient;
#endif

#ifdef ARDUINO_ARCH_ESP32
            void esp32NetworkEvent(arduino_event_id_t event);
#endif

          private:
            IPAddress GetIpProperty(uint8_t PropertyId);
            void SetIpProperty(uint8_t PropertyId, IPAddress IPAddress);
            uint8_t GetByteProperty(uint8_t PropertyId);
            void SetByteProperty(uint8_t PropertyId, uint8_t value);

#if defined(OPENKNX_TELEGRAMJSON) && defined(OPENKNX_MQTT)
            // ParamNET_MQTTTPRawData: every received TP telegram as JSON on
            // <prefix>/knx/tp/telegramm. Lives here, not in MQTT::Module -- that one is
            // the MQTT API and has no business knowing about KNX frames.
            void publishTelegram(TPUart::Frame &frame); // TP-UART callback
            std::string _telegramTopic;                 // absolute, built once in setup()
            OpenKNX::Format::JSON::Writer _telegramJson; // reset() keeps its capacity
#endif

            bool _powerSave = false;
            bool _ipShown = false;
            bool _useStaticIP = false;
            bool _useMDNS = false;
            bool _otaAllowed = false;
            bool _otaHandle = false;
            uint8_t _ipLedState = 0;
            OpenKNX::Led::FunctionGroup *_ipLedFunc = nullptr;

#ifdef ARDUINO_ARCH_ESP32
            const uint16_t _otaPort = 3232;
            const char *_otaPortString = "3232";
            bool _otaPossible = false; // second app slot available
            bool otaPossible();
            const char *otaAnnouncement();
#else
            const uint16_t _otaPort = 2040;
            const char *_otaPortString = "2040";
#endif
            uint8_t _otaProgress = 0;
            IPAddress _staticLocalIP;
            IPAddress _staticSubnetMask;
            IPAddress _staticGatewayIP;
            IPAddress _staticNameServerIP;
            IPAddress _boundIp; // IP, auf die der KNX-Multicast-Socket gebunden ist; leer = nicht gebunden

#ifdef ARDUINO_ARCH_ESP32
            bool espConnected = false;
#endif
#ifdef ARDUINO_ARCH_ESP8266
            volatile bool _espConnected = false; // set by the events of the SDK
            bool _mdnsRunning = false;
            WiFiEventHandler _onConnected;
            WiFiEventHandler _onDisconnected;
            void checkAddress();
#endif

            char _hostName[25] = {};

            char *_mDNSHttpServiceName = nullptr;
            char *_mDNSDeviceServiceName = nullptr;
            char *_mDNSDeviceServiceNameTXT = nullptr;
            bool _currentLinkState = false;
            uint32_t _lastLinkCheck = false;
            uint32_t _restartTimer = 0;

            void initPhy();
            void initIp();
            void loadSettings();
            void checkLinkStatus();
            void checkIpStatus();
            void loadCallbacks(bool state);
            void handleMDNS();
            void handleOTA();
            void controlKnxIp(bool state);

#ifdef OPENKNX_PING
            OpenKNX::Network::Ping::Handler _pingHandler;
#endif

#ifdef KNX_IP_WIFI
            char _wifiSSID[33] = {};
            char _wifiPassphrase[64] = {};
#endif

            std::vector<NetworkChangeCallback> _callback;
        };

    } // namespace Network
} // namespace OpenKNX

using NetworkModule = OpenKNX::Network::Module;
extern NetworkModule openknxNetwork;
#endif
