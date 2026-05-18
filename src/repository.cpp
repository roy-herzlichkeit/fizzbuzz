#include "fizzbuzz/repository.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using socket_type = SOCKET;
constexpr socket_type invalid_socket = INVALID_SOCKET;
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
using socket_type = int;
constexpr socket_type invalid_socket = -1;
#endif

namespace fizzbuzz {

namespace {

struct PgConfig {
    std::string host {"localhost"};
    unsigned short port {5432};
    std::string user {"postgres"};
    std::string password;
    std::string database {"fizzbuzz"};
};

struct PgRow {
    std::vector<std::optional<std::string>> columns;
};

struct PgResult {
    std::vector<PgRow> rows;
};

std::string trim(const std::string& value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return {};
    }

    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

bool startsWith(const std::string& value, const std::string& prefix) {
    return value.rfind(prefix, 0) == 0;
}

std::string readFieldValue(const std::string& fieldBlock, char fieldType) {
    std::size_t start = 0;
    while (start < fieldBlock.size()) {
        const auto end = fieldBlock.find('\0', start);
        if (end == std::string::npos) {
            break;
        }

        if (fieldBlock[start] == fieldType) {
            return fieldBlock.substr(start + 1, end - start - 1);
        }

        start = end + 1;
    }

    return {};
}

PgConfig parseDatabaseUrl(std::string databaseUrl) {
    PgConfig config;

    if (startsWith(databaseUrl, "postgresql://")) {
        databaseUrl.erase(0, std::string("postgresql://").size());
    } else if (startsWith(databaseUrl, "postgres://")) {
        databaseUrl.erase(0, std::string("postgres://").size());
    }

    const auto slashPosition = databaseUrl.find('/');
    if (slashPosition == std::string::npos) {
        throw std::runtime_error("DATABASE_URL must include a database name");
    }

    const std::string authority = databaseUrl.substr(0, slashPosition);
    const std::string path = databaseUrl.substr(slashPosition + 1);

    if (path.empty()) {
        throw std::runtime_error("DATABASE_URL must include a database name");
    }

    config.database = path;

    std::string hostPort = authority;
    const auto atPosition = authority.find('@');
    if (atPosition != std::string::npos) {
        const std::string userInfo = authority.substr(0, atPosition);
        hostPort = authority.substr(atPosition + 1);

        const auto colonPosition = userInfo.find(':');
        if (colonPosition == std::string::npos) {
            config.user = userInfo;
        } else {
            config.user = userInfo.substr(0, colonPosition);
            config.password = userInfo.substr(colonPosition + 1);
        }
    }

    const auto colonPosition = hostPort.rfind(':');
    if (colonPosition == std::string::npos) {
        config.host = hostPort;
    } else {
        config.host = hostPort.substr(0, colonPosition);
        const std::string portValue = hostPort.substr(colonPosition + 1);
        config.port = static_cast<unsigned short>(std::stoi(portValue));
    }

    if (config.host.empty()) {
        config.host = "localhost";
    }

    return config;
}

std::string pgCString(const std::string& value) {
    return value + '\0';
}

void appendInt16(std::string& buffer, std::uint16_t value) {
    const std::uint16_t network = htons(value);
    buffer.append(reinterpret_cast<const char*>(&network), sizeof(network));
}

void appendInt32(std::string& buffer, std::uint32_t value) {
    const std::uint32_t network = htonl(value);
    buffer.append(reinterpret_cast<const char*>(&network), sizeof(network));
}

std::uint16_t readInt16(const std::vector<char>& buffer, std::size_t offset) {
    std::uint16_t value = 0;
    std::memcpy(&value, buffer.data() + offset, sizeof(value));
    return ntohs(value);
}

std::uint32_t readInt32(const std::vector<char>& buffer, std::size_t offset) {
    std::uint32_t value = 0;
    std::memcpy(&value, buffer.data() + offset, sizeof(value));
    return ntohl(value);
}

class SocketSession {
public:
    SocketSession() {
#ifdef _WIN32
        if (WSAStartup(MAKEWORD(2, 2), &wsaData_) != 0) {
            throw std::runtime_error("WSAStartup failed");
        }
#endif
    }

    ~SocketSession() {
#ifdef _WIN32
        WSACleanup();
#endif
    }

private:
#ifdef _WIN32
    WSADATA wsaData_{};
#endif
};

class PgConnection {
public:
    explicit PgConnection(const PgConfig& config)
        : config_(config)
        , session_() {
        connect();
        startup();
    }

    ~PgConnection() {
        close();
    }

    void simpleQuery(const std::string& sql) {
        std::string payload = pgCString(sql);
        sendMessage('Q', payload);
        consumeResult();
    }

    PgResult execute(const std::string& sql, const std::vector<std::string>& parameters) {
        std::string parsePayload;
        parsePayload.push_back('\0');
        parsePayload += pgCString(sql);
        appendInt16(parsePayload, static_cast<std::uint16_t>(parameters.size()));
        for (std::size_t i = 0; i < parameters.size(); ++i) {
            appendInt32(parsePayload, 25); // text
        }
        sendMessage('P', parsePayload);

        std::string bindPayload;
        bindPayload.push_back('\0');
        bindPayload.push_back('\0');
        appendInt16(bindPayload, 1);
        appendInt16(bindPayload, 0);
        appendInt16(bindPayload, static_cast<std::uint16_t>(parameters.size()));
        for (const auto& parameter : parameters) {
            appendInt32(bindPayload, static_cast<std::uint32_t>(parameter.size()));
            bindPayload.append(parameter);
        }
        appendInt16(bindPayload, 1);
        appendInt16(bindPayload, 0);
        sendMessage('B', bindPayload);

        std::string executePayload;
        executePayload.push_back('\0');
        appendInt32(executePayload, 0);
        sendMessage('E', executePayload);

        sendSync();
        return consumeResult();
    }

private:
    PgConfig config_;
    SocketSession session_;
    socket_type socket_ {invalid_socket};

    void connect() {
        addrinfo hints{};
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;

        const std::string portString = std::to_string(config_.port);
        addrinfo* result = nullptr;
        const int status = getaddrinfo(config_.host.c_str(), portString.c_str(), &hints, &result);
        if (status != 0) {
#ifdef _WIN32
            throw std::runtime_error(std::string("getaddrinfo failed: ") + gai_strerrorA(status));
#else
            throw std::runtime_error(std::string("getaddrinfo failed: ") + gai_strerror(status));
#endif
        }

        for (addrinfo* entry = result; entry != nullptr; entry = entry->ai_next) {
            socket_ = ::socket(entry->ai_family, entry->ai_socktype, entry->ai_protocol);
            if (socket_ == invalid_socket) {
                continue;
            }

            if (::connect(socket_, entry->ai_addr, static_cast<int>(entry->ai_addrlen)) == 0) {
                freeaddrinfo(result);
                return;
            }

            close();
        }

        freeaddrinfo(result);
        throw std::runtime_error("Unable to connect to PostgreSQL server");
    }

    void startup() {
        std::string payload;
        appendInt32(payload, 196608); // protocol 3.0
        payload += pgCString("user");
        payload += pgCString(config_.user);
        payload += pgCString("database");
        payload += pgCString(config_.database);
        payload += pgCString("application_name");
        payload += pgCString("fizzbuzz_cpp");
        payload += pgCString("client_encoding");
        payload += pgCString("UTF8");
        payload.push_back('\0');

        std::uint32_t length = static_cast<std::uint32_t>(payload.size() + sizeof(std::uint32_t));
        length = htonl(length);
        sendAll(reinterpret_cast<const char*>(&length), sizeof(length));
        sendAll(payload.data(), payload.size());

        while (true) {
            const auto message = readMessage();
            switch (message.type) {
            case 'R': {
                const auto code = readInt32(message.payload, 0);
                if (code == 0) {
                    break;
                }

                if (code == 3) {
                    sendPassword();
                    continue;
                }

                throw std::runtime_error("Unsupported PostgreSQL authentication method");
            }
            case 'S':
            case 'K':
                break;
            case 'E':
                throw std::runtime_error(parseError(message.payload));
            case 'Z':
                return;
            default:
                break;
            }
        }
    }

    void sendPassword() {
        std::string payload = pgCString(config_.password);
        sendMessage('p', payload);
    }

    void sendSync() {
        std::string payload;
        sendMessage('S', payload);
    }

    void sendMessage(char type, const std::string& payload) {
        const std::uint32_t length = htonl(static_cast<std::uint32_t>(payload.size() + sizeof(std::uint32_t)));
        sendAll(&type, 1);
        sendAll(reinterpret_cast<const char*>(&length), sizeof(length));
        if (!payload.empty()) {
            sendAll(payload.data(), payload.size());
        }
    }

    void sendAll(const void* data, std::size_t size) {
        const auto* bytes = static_cast<const char*>(data);
        std::size_t total = 0;
        while (total < size) {
            const int sent = ::send(socket_, bytes + total, static_cast<int>(size - total), 0);
            if (sent <= 0) {
                throw std::runtime_error("Failed to send PostgreSQL message");
            }
            total += static_cast<std::size_t>(sent);
        }
    }

    std::vector<char> readExact(std::size_t size) {
        std::vector<char> buffer(size);
        std::size_t total = 0;
        while (total < size) {
            const int received = ::recv(socket_, buffer.data() + total, static_cast<int>(size - total), 0);
            if (received <= 0) {
                throw std::runtime_error("Failed to read PostgreSQL message");
            }
            total += static_cast<std::size_t>(received);
        }
        return buffer;
    }

    struct Message {
        char type {0};
        std::vector<char> payload;
    };

    Message readMessage() {
        const auto typeBuffer = readExact(1);
        const auto lengthBuffer = readExact(4);
        std::uint32_t length = 0;
        std::memcpy(&length, lengthBuffer.data(), sizeof(length));
        length = ntohl(length);
        if (length < 4) {
            throw std::runtime_error("Malformed PostgreSQL message length");
        }

        const auto payload = readExact(length - 4);
        return Message{typeBuffer[0], std::move(payload)};
    }

    std::string parseError(const std::vector<char>& payload) {
        std::string fields(payload.begin(), payload.end());
        const std::string message = readFieldValue(fields, 'M');
        if (!message.empty()) {
            return message;
        }

        return "PostgreSQL error";
    }

    PgResult consumeResult() {
        PgResult result;
        while (true) {
            const auto message = readMessage();
            switch (message.type) {
            case '1': // ParseComplete
            case '2': // BindComplete
            case 'C': // CommandComplete
                break;
            case 'T': // RowDescription
                break;
            case 'D': {
                const auto fieldCount = readInt16(message.payload, 0);
                std::size_t offset = sizeof(std::uint16_t);

                PgRow row;
                row.columns.reserve(fieldCount);
                for (std::uint16_t i = 0; i < fieldCount; ++i) {
                    const auto valueLength = readInt32(message.payload, offset);
                    offset += sizeof(std::uint32_t);
                    if (valueLength == 0xffffffffu) {
                        row.columns.emplace_back(std::nullopt);
                        continue;
                    }

                    const std::string value(message.payload.data() + offset, message.payload.data() + offset + valueLength);
                    offset += valueLength;
                    row.columns.emplace_back(value);
                }
                result.rows.push_back(std::move(row));
                break;
            }
            case 'E':
                throw std::runtime_error(parseError(message.payload));
            case 'Z':
                return result;
            default:
                break;
            }
        }
    }

    void close() {
        if (socket_ == invalid_socket) {
            return;
        }

#ifdef _WIN32
        closesocket(socket_);
#else
        ::close(socket_);
#endif
        socket_ = invalid_socket;
    }
};

std::vector<ResourceLink> rowsToLinks(const PgResult& result) {
    std::vector<ResourceLink> links;
    for (const auto& row : result.rows) {
        if (row.columns.size() < 2 || !row.columns[0].has_value() || !row.columns[1].has_value()) {
            continue;
        }

        links.push_back(ResourceLink{*row.columns[0], *row.columns[1]});
    }

    return links;
}

std::string schemaSql() {
    return R"SQL(
CREATE TABLE IF NOT EXISTS resource_links (
    id BIGSERIAL PRIMARY KEY,
    idx TEXT NOT NULL UNIQUE,
    url TEXT NOT NULL UNIQUE,
    created_at TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
)SQL";
}

} // namespace

ResourceLinkRepository::ResourceLinkRepository(std::string databaseUrl)
    : databaseUrl_(std::move(databaseUrl)) {
    PgConnection connection(parseDatabaseUrl(databaseUrl_));
    connection.simpleQuery(schemaSql());
}

void ResourceLinkRepository::clear() {
    PgConnection connection(parseDatabaseUrl(databaseUrl_));
    connection.simpleQuery("TRUNCATE TABLE resource_links RESTART IDENTITY;");
}

std::optional<ResourceLink> ResourceLinkRepository::findByUrl(const std::string& url) {
    PgConnection connection(parseDatabaseUrl(databaseUrl_));
    const auto result = connection.execute(
        "SELECT idx, url FROM resource_links WHERE url = $1 LIMIT 1",
        {url});

    const auto links = rowsToLinks(result);
    if (links.empty()) {
        return std::nullopt;
    }

    return links.front();
}

std::optional<ResourceLink> ResourceLinkRepository::findById(const std::string& id) {
    PgConnection connection(parseDatabaseUrl(databaseUrl_));
    const auto result = connection.execute(
        "SELECT idx, url FROM resource_links WHERE idx = $1 LIMIT 1",
        {id});

    const auto links = rowsToLinks(result);
    if (links.empty()) {
        return std::nullopt;
    }

    return links.front();
}

std::vector<ResourceLink> ResourceLinkRepository::findAllById(const std::string& id) {
    PgConnection connection(parseDatabaseUrl(databaseUrl_));
    const auto result = connection.execute(
        "SELECT idx, url FROM resource_links WHERE idx = $1 ORDER BY id ASC",
        {id});

    return rowsToLinks(result);
}

void ResourceLinkRepository::insert(const ResourceLink& link) {
    PgConnection connection(parseDatabaseUrl(databaseUrl_));
    connection.execute(
        "INSERT INTO resource_links (idx, url) VALUES ($1, $2)",
        {link.idx, link.url});
}

} // namespace fizzbuzz