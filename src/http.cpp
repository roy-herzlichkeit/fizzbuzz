#include "fizzbuzz/http.hpp"

#include "fizzbuzz/util.hpp"

#include <array>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <thread>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using socket_type = SOCKET;
constexpr socket_type invalid_socket = INVALID_SOCKET;
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using socket_type = int;
constexpr socket_type invalid_socket = -1;
#endif

namespace fizzbuzz {

namespace {

void closeSocket(socket_type socketHandle) {
#ifdef _WIN32
    closesocket(socketHandle);
#else
    close(socketHandle);
#endif
}

std::string statusText(int status) {
    switch (status) {
    case 200: return "OK";
    case 201: return "Created";
    case 400: return "Bad Request";
    case 404: return "Not Found";
    case 500: return "Internal Server Error";
    default: return "OK";
    }
}

std::map<std::string, std::string> parseHeaders(const std::string& headerBlock) {
    std::map<std::string, std::string> headers;
    std::istringstream stream(headerBlock);

    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        const auto separator = line.find(':');
        if (separator == std::string::npos) {
            continue;
        }

        headers[trim(line.substr(0, separator))] = trim(line.substr(separator + 1));
    }

    return headers;
}

std::string parseJsonStringValue(const std::string& text, const std::string& key) {
    const std::string needle = '"' + key + '"';
    const auto keyPosition = text.find(needle);
    if (keyPosition == std::string::npos) {
        return {};
    }

    auto cursor = text.find(':', keyPosition + needle.size());
    if (cursor == std::string::npos) {
        return {};
    }

    cursor = text.find('"', cursor);
    if (cursor == std::string::npos) {
        return {};
    }

    ++cursor;
    std::string value;
    bool escaped = false;
    for (; cursor < text.size(); ++cursor) {
        const char ch = text[cursor];
        if (escaped) {
            switch (ch) {
            case '"': value.push_back('"'); break;
            case '\\': value.push_back('\\'); break;
            case '/': value.push_back('/'); break;
            case 'b': value.push_back('\b'); break;
            case 'f': value.push_back('\f'); break;
            case 'n': value.push_back('\n'); break;
            case 'r': value.push_back('\r'); break;
            case 't': value.push_back('\t'); break;
            default: value.push_back(ch); break;
            }
            escaped = false;
            continue;
        }

        if (ch == '\\') {
            escaped = true;
            continue;
        }

        if (ch == '"') {
            return value;
        }

        value.push_back(ch);
    }

    return {};
}

std::vector<std::string> splitFormFields(const std::string& body) {
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (start <= body.size()) {
        const auto separator = body.find('&', start);
        if (separator == std::string::npos) {
            parts.push_back(body.substr(start));
            break;
        }

        parts.push_back(body.substr(start, separator - start));
        start = separator + 1;
    }
    return parts;
}

std::string parseFormFieldValue(const std::string& body, const std::string& key) {
    for (const auto& field : splitFormFields(body)) {
        const auto separator = field.find('=');
        const auto fieldKey = percentDecode(separator == std::string::npos ? field : field.substr(0, separator));
        if (fieldKey == key) {
            const std::string rawValue = separator == std::string::npos ? std::string{} : field.substr(separator + 1);
            return percentDecode(rawValue);
        }
    }
    return {};
}

} // namespace

std::string parseUrlFromBody(const std::string& contentType, const std::string& body) {
    const auto normalizedContentType = toLowerAscii(contentType);
    std::string url;

    if (containsInsensitive(normalizedContentType, "application/json") ||
        containsInsensitive(normalizedContentType, "application/vnd.api+json") ||
        (!body.empty() && body.front() == '{')) {
        url = parseJsonStringValue(body, "url");
    } else {
        url = parseFormFieldValue(body, "url");
    }

    if (url.empty()) {
        throw std::runtime_error("url is required");
    }

    return url;
}

std::string serializeResponse(const HttpResponse& response) {
    std::ostringstream out;
    out << "HTTP/1.1 " << response.status << ' ' << statusText(response.status) << "\r\n";
    out << "Content-Type: " << response.contentType << "\r\n";
    out << "Content-Length: " << response.body.size() << "\r\n";
    out << "Connection: close\r\n\r\n";
    out << response.body;
    return out.str();
}

void HttpServer::serve(unsigned short port, Handler handler) {
#ifdef _WIN32
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
        throw std::runtime_error("WSAStartup failed");
    }
#endif

    socket_type serverSocket = ::socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket == invalid_socket) {
        throw std::runtime_error("Unable to create server socket");
    }

    int reuse = 1;
    setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(port);

    if (bind(serverSocket, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
        closeSocket(serverSocket);
        throw std::runtime_error("Unable to bind server socket");
    }

    if (listen(serverSocket, SOMAXCONN) != 0) {
        closeSocket(serverSocket);
        throw std::runtime_error("Unable to listen on server socket");
    }

    std::cout << "Salud from FizzBuzz at Port " << port << std::endl;

    while (true) {
        sockaddr_in clientAddress{};
#ifdef _WIN32
        int clientLength = sizeof(clientAddress);
#else
        socklen_t clientLength = sizeof(clientAddress);
#endif
        socket_type clientSocket = accept(serverSocket, reinterpret_cast<sockaddr*>(&clientAddress), &clientLength);
        if (clientSocket == invalid_socket) {
            continue;
        }

        std::thread([handler, clientSocket]() {
            try {
                std::string requestData;
                std::array<char, 4096> buffer{};

                while (true) {
                    const int received = recv(clientSocket, buffer.data(), static_cast<int>(buffer.size()), 0);
                    if (received <= 0) {
                        break;
                    }

                    requestData.append(buffer.data(), received);
                    const auto headerEnd = requestData.find("\r\n\r\n");
                    if (headerEnd == std::string::npos) {
                        continue;
                    }

                    std::size_t contentLength = 0;
                    const auto contentLengthHeader = requestData.find("Content-Length:");
                    if (contentLengthHeader != std::string::npos) {
                        const auto lineEnd = requestData.find("\r\n", contentLengthHeader);
                        const auto value = requestData.substr(contentLengthHeader + 15, lineEnd - (contentLengthHeader + 15));
                        contentLength = static_cast<std::size_t>(std::stoul(trim(value)));
                    }

                    const auto bodyStart = headerEnd + 4;
                    if (requestData.size() >= bodyStart + contentLength) {
                        break;
                    }
                }

                const auto headerEnd = requestData.find("\r\n\r\n");
                if (headerEnd == std::string::npos) {
                    closeSocket(clientSocket);
                    return;
                }

                const auto requestLineEnd = requestData.find("\r\n");
                const auto requestLine = requestData.substr(0, requestLineEnd);
                std::istringstream requestLineStream(requestLine);

                HttpRequest request;
                requestLineStream >> request.method >> request.target >> request.version;

                const auto headersText = requestData.substr(requestLineEnd + 2, headerEnd - (requestLineEnd + 2));
                for (const auto& [name, value] : parseHeaders(headersText)) {
                    request.headers.emplace_back(name, value);
                }

                std::size_t contentLength = 0;
                for (const auto& [name, value] : request.headers) {
                    if (toLowerAscii(name) == "content-length") {
                        contentLength = static_cast<std::size_t>(std::stoul(value));
                    }
                }

                const auto bodyStart = headerEnd + 4;
                if (requestData.size() > bodyStart) {
                    request.body = requestData.substr(bodyStart, contentLength);
                }

                const auto response = handler(request);
                const auto responseData = serializeResponse(response);
                send(clientSocket, responseData.c_str(), static_cast<int>(responseData.size()), 0);
            } catch (const std::exception& error) {
                const HttpResponse response{500, "application/json; charset=utf-8", std::string{"{\"error\":\""} + jsonEscape(error.what()) + "\"}"};
                const auto responseData = serializeResponse(response);
                send(clientSocket, responseData.c_str(), static_cast<int>(responseData.size()), 0);
            }

            closeSocket(clientSocket);
        }).detach();
    }
}

} // namespace fizzbuzz