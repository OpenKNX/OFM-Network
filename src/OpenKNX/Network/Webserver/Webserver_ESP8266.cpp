#ifdef ARDUINO_ARCH_ESP8266
#ifdef OPENKNX_WEBSERVER

#include "OpenKNX.h"
#include "OpenKNX/Network/Module.h"
#include "OpenKNX/Network/Webserver/HeapAdmission.h"
#include <ESP8266WebServer.h>
#include <WebSockets4WebServer.h>
#include <lwip/opt.h>

// Transport of the ESP8266: HTTP by the web server of the Arduino core, one request at a time,
// WebSockets by the library links2004/WebSockets. Everything runs in loop(), there are no other
// tasks and no locks.

static_assert(WS_MAX_CLIENTS >= WEBSOCKETS_SERVER_CLIENT_MAX, "every WebSocket needs a cursor in the send queue");

namespace OpenKNX
{
    namespace Network
    {
        namespace
        {
            // A browser sends the page that starts the request as Origin. Foreign pages are rejected.
            bool isOwnOrigin(const String& origin, const String& host)
            {
                return origin.startsWith(F("http://")) && origin.substring(7).equalsIgnoreCase(host);
            }

            // The core reads a request in one go and waits up to 5 s for every missing piece. A request
            // that breaks off within its header would block the loop for 20 s, the watchdog restarts
            // the device after 16 s.
            class HttpServer : public ESP8266WebServer
            {
              public:
                using ESP8266WebServer::ESP8266WebServer;

                void loop()
                {
                    if (_currentStatus == HC_NONE)
                    {
                        _currentClient = _server.accept();
                        if (!_currentClient) return;
                        _currentStatus = HC_WAIT_READ;
                        _statusChange = millis();
                    }
                    _currentClient.setTimeout(1000); // the core sets it to 5 s again before it answers
                    handleClient();
                }
            };

            class SocketServer : public WebSockets4WebServer
            {
              public:
                // Without the cleanup of clientIsConnected(), the send queue may be iterating
                bool isOpen(uint8_t num) const
                {
                    return num < WEBSOCKETS_SERVER_CLIENT_MAX && _clients[num].status == WSC_CONNECTED &&
                           _clients[num].tcp && _clients[num].tcp->connected();
                }

                // false: sending would block the loop until the browser takes the data
                bool canSend(uint8_t num, size_t length) const
                {
                    return (size_t)_clients[num].tcp->availableForWrite() >= length + WEBSOCKETS_MAX_HEADER_SIZE;
                }

                // The library sends every message as a packet of its own. Each one takes about 200 bytes of
                // the heap until the browser confirms it, too much for the many short log lines.
                void joinPackets(uint8_t num)
                {
                    _clients[num].tcp->setNoDelay(false);
                }

                // Without the close frame of disconnect(), which would block for the same reason
                void drop(uint8_t num)
                {
                    if (num >= WEBSOCKETS_SERVER_CLIENT_MAX || !_clients[num].tcp) return;
                    _clients[num].tcp->abort();
                    clientIsConnected(&_clients[num]); // cleans up and reports WStype_DISCONNECTED
                }

              protected:
                bool execHttpHeaderValidation(String name, String value) override
                {
                    if (name.equalsIgnoreCase(F("Host"))) _host = value;
                    return !name.equalsIgnoreCase(F("Origin")) || isOwnOrigin(value, _host);
                }

              private:
                String _host; // browsers send Host before Origin
            };

            constexpr uint8_t NO_ROUTE = 0xFF;

            HttpServer httpServer(80);
            SocketServer socketServer;
            uint8_t clientRoute[WEBSOCKETS_SERVER_CLIENT_MAX]; // the library forgets the uri before it reports the disconnect

            // The library has already split and decoded the query, getQueryParam() expects it in the uri
            std::string requestUri()
            {
                std::string uri = httpServer.uri().c_str();
                auto append = [&uri](const String& text) {
                    for (const char c : text)
                    {
                        if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.')
                        {
                            uri += c;
                            continue;
                        }
                        char hex[4];
                        snprintf(hex, sizeof(hex), "%%%02X", (unsigned char)c);
                        uri += hex;
                    }
                };
                for (int i = 0; i < httpServer.args(); i++)
                {
                    uri += i ? '&' : '?';
                    append(httpServer.argName(i));
                    uri += '=';
                    append(httpServer.arg(i));
                }
                return uri;
            }

            // A vanished browser blocks the loop until the timeout of the core (5 s), but only once
            // and not for every part. data may be in flash.
            bool sendPart(const uint8_t* data, size_t length)
            {
                WiFiClient& client = httpServer.client();
                if (!client.connected()) return false;
                if (client.write_P((PGM_P)data, length) == length) return true;
                client.abort();
                return false;
            }

            void sendResponse(WebResponse& response)
            {
                for (const auto& header : response.responseHeaders())
                    httpServer.sendHeader(header.first.c_str(), header.second.c_str());
                httpServer.setContentLength(response.isStreaming() ? response.streamTotal() : response.totalLength());
                httpServer.send(response.statusCode(), response.contentType(), "");

                if (response.isStreaming())
                {
                    uint8_t buffer[256];
                    size_t length;
                    while ((length = response.readStreamChunk(buffer, sizeof(buffer))) > 0)
                        if (!sendPart(buffer, length)) break;
                    response.cleanupStream();
                    return;
                }
                for (int i = 0; i < response.segmentCount(); i++)
                    if (!sendPart(response.segments()[i].data, response.segments()[i].len)) return;
            }

            void handleHttp(Webserver& webserver)
            {
                WebRequest request;
                switch (httpServer.method())
                {
                    case HTTP_GET: request.method = WEB_GET; break;
                    case HTTP_POST: request.method = WEB_POST; break;
                    case HTTP_PUT: request.method = WEB_PUT; break;
                    case HTTP_DELETE: request.method = WEB_DELETE; break;
                    default: httpServer.send(405); return;
                }

                if (request.method != WEB_GET && httpServer.hasHeader(F("Origin")) &&
                    !isOwnOrigin(httpServer.header(F("Origin")), httpServer.hostHeader()))
                {
                    httpServer.send(403);
                    return;
                }

                const String& body = httpServer.arg(F("plain"));
                if (body.length() > OPENKNX_WEBSERVER_MAX_BODY)
                {
                    httpServer.send(413);
                    return;
                }

                // Before a page is built: a failed std::string allocation restarts the device.
                // The body is already part of the used heap.
                const size_t freeBytes = ESP.getFreeHeap();
                const size_t largestBlock = ESP.getMaxFreeBlockSize();
                if (!webHeapFits(freeBytes, largestBlock, 0, OPENKNX_WEBSERVER_MIN_FREE_HEAP, OPENKNX_WEBSERVER_MIN_HEAP_BLOCK))
                {
                    static uint32_t lastWarning = 0;
                    if (!lastWarning || millis() - lastWarning >= 5000)
                    {
                        lastWarning = millis();
                        logWarning("Webserver", "low memory (free=%u, largest=%u); HTTP 503", (unsigned)freeBytes, (unsigned)largestBlock);
                    }
                    httpServer.sendHeader(F("Retry-After"), F("5"));
                    httpServer.send(503, "text/plain", F("Temporarily unavailable: insufficient memory"));
                    return;
                }

                request.uri = requestUri();
                request.setRemoteAddr(httpServer.client().remoteIP());
                request.setRemotePort(httpServer.client().remotePort());
                if (body.length()) request.setBody((const uint8_t*)body.c_str(), body.length());

                WebResponse response;
                webserver.handleRequest(request, response);
                webserver.logRequest(request, response);
                sendResponse(response);
            }
        } // namespace

        void Webserver::setupEsp8266()
        {
            memset(clientRoute, NO_ROUTE, sizeof(clientRoute));

            httpServer.onNotFound([this]() { handleHttp(*this); }); // the routes are in _routes
            httpServer.collectHeaders("Origin");

            // Takes over every uri ("/"), so ask only for the registered ones
            auto upgrade = socketServer.hookForWebserver("/", [this](uint8_t num, WStype_t type, uint8_t* data, size_t length) {
                switch (type)
                {
                    case WStype_CONNECTED: // data is the uri
                        clientRoute[num] = (uint8_t)routeIndex((const char*)data);
                        socketServer.joinPackets(num);
                        notifySocketConnect(routeUri(clientRoute[num]), num, true);
                        break;
                    case WStype_DISCONNECTED: // also after a rejected handshake
                        notifySocketConnect(routeUri(clientRoute[num]), num, false);
                        clientRoute[num] = NO_ROUTE;
                        break;
                    case WStype_TEXT:
                    case WStype_BIN:
                        notifySocketMessage(routeUri(clientRoute[num]), num, data, (int)length, type == WStype_BIN);
                        break;
                    default:
                        break;
                }
            });
            httpServer.addHook([this, upgrade](const String& method, const String& url, WiFiClient* client, ESP8266WebServer::ContentTypeFunction contentType) {
                return hasSocket(url.c_str()) ? upgrade(method, url, client, contentType) : ESP8266WebServer::CLIENT_REQUEST_CAN_CONTINUE;
            });
            socketServer.enableHeartbeat(5000, 3000, 2); // frees the slot of a vanished browser after about 15 s

            httpServer.begin();
            _running = true;
            openknx.logger.logWithValues("Started on port 80");
        }

        void Webserver::loopPlatform()
        {
            httpServer.loop();
            socketServer.loop();
        }

        bool Webserver::isRunning()
        {
            return _running;
        }

        // More never fits into the send buffer at once, see canSend()
        size_t Webserver::maxWebsocketPayload() const
        {
            return TCP_SND_BUF - WEBSOCKETS_MAX_HEADER_SIZE;
        }

        WsSendResult Webserver::wsSendNow(const char*, int fd, const char* data, size_t len)
        {
            if (!socketServer.isOpen(fd)) return WsSendResult::Failed;
            if (!socketServer.canSend(fd, len)) return WsSendResult::WouldBlock;
            return socketServer.sendTXT((uint8_t)fd, data, len) ? WsSendResult::Ok : WsSendResult::Failed;
        }

        uint32_t Webserver::wsPeerIdleMs(int) const
        {
            return UINT32_MAX; // not known
        }

        void Webserver::wsLinkInfo(int, char* buf, size_t len) const
        {
            if (len) buf[0] = 0;
        }

        void Webserver::dropClient(const char*, int fd)
        {
            socketServer.drop(fd); // reports the disconnect
        }
    } // namespace Network
} // namespace OpenKNX

#endif // OPENKNX_WEBSERVER
#endif // ARDUINO_ARCH_ESP8266
