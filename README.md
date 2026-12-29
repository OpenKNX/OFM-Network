# OFM-Network

This module provides the network functionality for the OpenKNX stack.

## Platforms

* ARDUINO_ARCH_ESP32
* ARDUINO_ARCH_RP2040
* ARDUINO_ARCH_ESP8266 (experimental, WiFi only, see [ESP8266](#esp8266))

## Defines

| Arch   | Type | Stack      | Define      | Note                                                          |
| ------ | ---- | ---------- | ----------- | ------------------------------------------------------------- |
| ESP32  | WiFi | Integrated | KNX_IP_WIFI |                                                               |
| ESP32  | LAN  | Integrated | KNX_IP_LAN  | You need to set right board and presumably CONFIG_ETH_ENABLED |
| RP2040 | WiFi | Integrated | KNX_IP_WIFI |                                                               |
| RP2040 | LAN  | Integrated | KNX_IP_LAN  |                                                               |
| ESP8266 | WiFi | Integrated | KNX_IP_WIFI | Basic functions only                                         |


| Define                   | Default | Description                          | Note                                         |
|--------------------------|---------|--------------------------------------|----------------------------------------------|
| OPENKNX_LED_IP           |         | LED used for IP state                | Set to info2Led to use IP LED feature        |
| OPENKNX_PING             |         | Enable ping functionality            | Requires inclusion of Header in setup        |
| OPENKNX_PING_TIMEOUT     | 1000    | Default ping timeout in milliseconds | Can be overridden per call                   |
| OPENKNX_PING_PARALLEL    | 5       | Max concurrent pings                 | Additional requests are queued automatically |
| OPENKNX_WEBCLIENT        |         | Enable HTTP(S) client                | See below for API                            |
| OPENKNX_WEBCLIENT_SLOTS  | 2       | Parallel request slots (RP2040) / queue depth (ESP32) | |
| OPENKNX_WEBCLIENT_TIMEOUT| 10000   | Request timeout in milliseconds      |                                              |
| OPENKNX_WEBCLIENT_TASK_STACK | 6144| ESP32 FreeRTOS task stack size (bytes) | SSL handshake requires ~4 KB             |
| OPENKNX_WEBCLIENT_MAX_BODY | 4096  | Max request body size (bytes)        |                                              |

## ESP8266

Experimental and limited to the basic functions, because the RAM is small. It needs OGM-Common with ESP8266 support.

| Available | Not available |
|-----------|---------------|
| WiFi, DHCP or static IP, hostname, mDNS, NTP, IP LED, WiFi assistant of the ETS, console commands `net`, `wifi`, `erase wifi`, `net reset`, `OPENKNX_WEBSERVER` with web pages of other modules and `OPENKNX_WEBCONSOLE` | OTA, `OPENKNX_WEBFS`, `OPENKNX_WEBCLIENT`, `OPENKNX_MQTT`, `OPENKNX_PING`, LAN |

* The ETS application is the same. Settings of functions that are not available have no effect.
* `OPENKNX_WEBSERVER` needs the WebSocket library, the project has to add it, see [`platformio.network.ini`](platformio.network.ini). It answers one request at a time and takes about 2 KB of the heap, more while it builds a page. With less than `OPENKNX_WEBSERVER_MIN_FREE_HEAP` it answers with HTTP 503. A request that breaks off blocks the loop for up to 4 s. There is no login; POST, PUT, DELETE and WebSockets of foreign web pages are rejected.
* Long console output can lose lines, because the log buffer is small (`OPENKNX_WEBCONSOLE_BUFSIZE`).
* The WiFi credentials are part of the parameters of the SDK, a loader can hand them over there.

## IP LED

If OPENKNX_LED_IP is defined, the LED is representing the state of the network. 
Possible values for OPENKNX_LED_IP: info1Led, info2Led, info3Led. Recommended value: info2Led

| State                         | LED           | RGB-LED            | Note                                   |
|-------------------------------|---------------|--------------------|----------------------------------------|
| WLAN configuration missing    | Fast flashing | Red fast flashing  | Only for HW with WLA                   |
| No connection to the network  | Off           | Red                |                                        |
| No IP adress                  | Slow flashing | Yellow             |                                        |
| IP adress assigned            | On            | Green              |                                        |

## Ping

The module provides a non-blocking ping API with an internal queue, parallel slot management, and optional retry logic.

Full documentation: [`README.Ping.md`](README.Ping.md)

## Webclient

`#define OPENKNX_WEBCLIENT` enables a non-blocking HTTP/HTTPS client accessible via `openknxNetwork.webclient`.

Full documentation: [`README.Webclient.md`](README.Webclient.md)

## OTA

The network module provides OTA (Over the Air) firmware update functionality.
OTA must first be enabled on the device.
This can be done by pressing the PROG button or via the console using the `ota` command.

A section must be added to `platformio.custom.ini` as an OTA target,
specifying the upload protocol and the IP address or hostname of the device:

```ini
upload_protocol = espota
upload_port = XXX.XXX.XXX.XXX # IP Address or Hostname
```

Note: The device hostname can be set in ETS under the Network → mDNS section.

## Webserver

The built-in HTTP/WebSocket server is documented in [`README.Webserver.md`](README.Webserver.md).

It also offers an optional **group monitor** (`OPENKNX_WEBMONITOR`) — an ETS-style live view of all KNX telegrams at `/groupmonitor`, available on devices with a TP connection (`MASK_VERSION == 0x07B0`). See [`README.Webserver.md`](README.Webserver.md).

## MQTT

The built-in MQTT 3.1.1 client and broker is documented in [`README.MQTT.md`](README.MQTT.md).
