#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstring>
#include <functional>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "Ws2_32.lib")
using socket_t = SOCKET;
const socket_t INVALID_SOCKET_FD = INVALID_SOCKET;
#else
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using socket_t = int;
const socket_t INVALID_SOCKET_FD = -1;
#endif

struct User {
    int id;
    std::string name;
    std::string username;
    std::string password;
    std::string role;
    std::string avatar;
};

struct Product {
    int id;
    std::string name;
    std::string category;
    int price;
    int cost;
    int stock;
    int threshold;
    std::string desc;
};

struct SaleItem {
    std::string name;
    int qty;
    int price;
};

struct Sale {
    int id;
    std::string invoiceNo;
    std::string date;
    std::string cashier;
    std::string customer;
    std::vector<SaleItem> items;
    int total;
    int paid;
    int changeAmount;
};

struct Expense {
    int id;
    std::string date;
    std::string desc;
    int amount;
};

static std::vector<User> users;
static std::vector<Product> products;
static std::vector<Sale> sales;
static std::vector<Expense> expenses;
static std::atomic<int> nextProductId{11};
static std::atomic<int> nextUserId{10};
static std::atomic<int> nextSaleId{6};

static std::string todayString() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm;
    if (auto ptr = std::localtime(&t)) {
        tm = *ptr;
    } else {
        std::memset(&tm, 0, sizeof(tm));
    }
    char buf[16];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d", &tm);
    return std::string(buf);
}

static std::string jsonEscape(const std::string &value) {
    std::ostringstream oss;
    oss << '"';
    for (char c : value) {
        switch (c) {
            case '"': oss << "\\\""; break;
            case '\\': oss << "\\\\"; break;
            case '\b': oss << "\\b"; break;
            case '\f': oss << "\\f"; break;
            case '\n': oss << "\\n"; break;
            case '\r': oss << "\\r"; break;
            case '\t': oss << "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    oss << "\\u" << std::hex << std::uppercase << (int)c;
                } else {
                    oss << c;
                }
        }
    }
    oss << '"';
    return oss.str();
}

static std::string toJsonArray(const std::vector<std::string> &items) {
    std::ostringstream oss;
    oss << '[';
    for (size_t i = 0; i < items.size(); ++i) {
        oss << items[i];
        if (i + 1 < items.size()) oss << ',';
    }
    oss << ']';
    return oss.str();
}

static std::string productToJson(const Product &p) {
    std::ostringstream oss;
    oss << "{"
        << "\"id\":" << p.id << ","
        << "\"name\":" << jsonEscape(p.name) << ","
        << "\"category\":" << jsonEscape(p.category) << ","
        << "\"price\":" << p.price << ","
        << "\"cost\":" << p.cost << ","
        << "\"stock\":" << p.stock << ","
        << "\"threshold\":" << p.threshold << ","
        << "\"desc\":" << jsonEscape(p.desc)
        << "}";
    return oss.str();
}

static std::string saleItemToJson(const SaleItem &item) {
    std::ostringstream oss;
    oss << "{"
        << "\"name\":" << jsonEscape(item.name) << ","
        << "\"qty\":" << item.qty << ","
        << "\"price\":" << item.price
        << "}";
    return oss.str();
}

static std::string saleToJson(const Sale &s) {
    std::ostringstream oss;
    oss << "{"
        << "\"id\":" << s.id << ","
        << "\"invoiceNo\":" << jsonEscape(s.invoiceNo) << ","
        << "\"date\":" << jsonEscape(s.date) << ","
        << "\"cashier\":" << jsonEscape(s.cashier) << ","
        << "\"customer\":" << jsonEscape(s.customer) << ","
        << "\"total\":" << s.total << ","
        << "\"paid\":" << s.paid << ","
        << "\"change\":" << s.changeAmount << ","
        << "\"items\":" << toJsonArray([&]{ std::vector<std::string> arr; for (auto &item : s.items) arr.push_back(saleItemToJson(item)); return arr; }())
        << "}";
    return oss.str();
}

static std::string expenseToJson(const Expense &e) {
    std::ostringstream oss;
    oss << "{"
        << "\"id\":" << e.id << ","
        << "\"date\":" << jsonEscape(e.date) << ","
        << "\"desc\":" << jsonEscape(e.desc) << ","
        << "\"amount\":" << e.amount
        << "}";
    return oss.str();
}

static std::map<std::string, std::string> parseJsonObject(const std::string &text) {
    std::map<std::string, std::string> result;
    std::string key;
    bool inString = false;
    bool escape = false;
    std::string token;
    enum State { FIND_KEY, READ_KEY, AFTER_KEY, READ_VALUE, READ_STRING_VALUE, SKIP_VALUE } state = FIND_KEY;

    for (size_t i = 0; i < text.size(); ++i) {
        char c = text[i];
        if (state == FIND_KEY) {
            if (c == '"') { state = READ_KEY; key.clear(); }
        } else if (state == READ_KEY) {
            if (escape) { key.push_back(c); escape = false; }
            else if (c == '\\') { escape = true; }
            else if (c == '"') { state = AFTER_KEY; }
            else { key.push_back(c); }
        } else if (state == AFTER_KEY) {
            if (c == ':') { state = READ_VALUE; token.clear(); }
        } else if (state == READ_VALUE) {
            if (std::isspace(static_cast<unsigned char>(c))) continue;
            if (c == '"') { state = READ_STRING_VALUE; inString = true; escape = false; token.clear(); }
            else if (c == '{' || c == '[') { state = SKIP_VALUE; }
            else {
                token.clear(); token.push_back(c);
                state = SKIP_VALUE;
            }
        } else if (state == READ_STRING_VALUE) {
            if (escape) { token.push_back(c); escape = false; }
            else if (c == '\\') escape = true;
            else if (c == '"') { result[key] = token; state = FIND_KEY; }
            else token.push_back(c);
        } else if (state == SKIP_VALUE) {
            if (c == ',' || c == '}' ) {
                if (!token.empty()) {
                    result[key] = token;
                }
                if (c == '}') state = FIND_KEY;
                else state = FIND_KEY;
            } else {
                if (c != '\n' && c != '\r') token.push_back(c);
            }
        }
    }
    return result;
}

static std::string toJsonArray(const std::vector<Product> &items) {
    std::vector<std::string> arr;
    for (auto &item : items) arr.push_back(productToJson(item));
    return toJsonArray(arr);
}

static std::string toJsonArraySales(const std::vector<Sale> &items) {
    std::vector<std::string> arr;
    for (auto &item : items) arr.push_back(saleToJson(item));
    return toJsonArray(arr);
}

static std::string toJsonArrayExpenses(const std::vector<Expense> &items) {
    std::vector<std::string> arr;
    for (auto &item : items) arr.push_back(expenseToJson(item));
    return toJsonArray(arr);
}

static std::string makeHttpResponse(int code, const std::string &body) {
    std::ostringstream oss;
    oss << "HTTP/1.1 " << code << " " << (code == 200 ? "OK" : code == 201 ? "Created" : code == 400 ? "Bad Request" : code == 404 ? "Not Found" : "Error") << "\r\n";
    oss << "Content-Type: application/json; charset=utf-8\r\n";
    oss << "Access-Control-Allow-Origin: *\r\n";
    oss << "Access-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS\r\n";
    oss << "Access-Control-Allow-Headers: Content-Type\r\n";
    oss << "Content-Length: " << body.size() << "\r\n";
    oss << "Connection: close\r\n\r\n";
    oss << body;
    return oss.str();
}

static std::string handleRequest(const std::string &method, const std::string &path, const std::string &body) {
    if (method == "OPTIONS") {
        std::ostringstream resp;
        resp << "HTTP/1.1 204 No Content\r\n";
        resp << "Access-Control-Allow-Origin: *\r\n";
        resp << "Access-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS\r\n";
        resp << "Access-Control-Allow-Headers: Content-Type\r\n";
        resp << "Connection: close\r\n\r\n";
        return resp.str();
    }
    if (method == "GET") {
        if (path == "/api/products") {
            return makeHttpResponse(200, "{\"products\":" + toJsonArray(products) + "}");
        }
        if (path == "/api/sales") {
            return makeHttpResponse(200, "{\"sales\":" + toJsonArraySales(sales) + "}");
        }
        if (path == "/api/expenses") {
            return makeHttpResponse(200, "{\"expenses\":" + toJsonArrayExpenses(expenses) + "}");
        }
        if (path == "/api/reports") {
            int revenue = 0;
            int cost = 0;
            for (auto &sale : sales) {
                revenue += sale.total;
                for (auto &item : sale.items) {
                    auto it = std::find_if(products.begin(), products.end(), [&](const Product &p) { return p.name == item.name; });
                    if (it != products.end()) cost += it->cost * item.qty;
                }
            }
            int profit = revenue - cost;
            std::ostringstream json;
            json << "{\"revenue\":" << revenue
                 << ",\"cost\":" << cost
                 << ",\"profit\":" << profit
                 << ",\"lowStock\":" << std::count_if(products.begin(), products.end(), [](const Product &p){ return p.stock <= p.threshold; })
                 << "}";
            return makeHttpResponse(200, json.str());
        }
        if (path == "/api/users") {
            std::ostringstream json;
            json << "{\"users\": [";
            for (size_t i = 0; i < users.size(); ++i) {
                auto &u = users[i];
                json << "{\"id\":" << u.id
                     << ",\"name\":" << jsonEscape(u.name)
                     << ",\"username\":" << jsonEscape(u.username)
                     << ",\"role\":" << jsonEscape(u.role)
                     << ",\"avatar\":" << jsonEscape(u.avatar)
                     << "}";
                if (i + 1 < users.size()) json << ',';
            }
            json << "]}";
            return makeHttpResponse(200, json.str());
        }
    }

    if (method == "POST") {
        if (path == "/api/login") {
            auto data = parseJsonObject(body);
            auto username = data["username"];
            auto password = data["password"];
            auto role = data["role"];
            for (auto &u : users) {
                if (u.username == username && u.password == password && u.role == role) {
                    std::ostringstream resp;
                    resp << "{\"id\":" << u.id
                         << ",\"name\":" << jsonEscape(u.name)
                         << ",\"username\":" << jsonEscape(u.username)
                         << ",\"role\":" << jsonEscape(u.role)
                         << ",\"avatar\":" << jsonEscape(u.avatar)
                         << "}";
                    return makeHttpResponse(200, resp.str());
                }
            }
            return makeHttpResponse(400, "{\"error\":\"Invalid credentials\"}");
        }
        if (path == "/api/products") {
            auto data = parseJsonObject(body);
            Product p;
            p.id = nextProductId.fetch_add(1);
            p.name = data["name"];
            p.category = data["category"];
            p.price = std::stoi(data["price"]);
            p.cost = std::stoi(data["cost"]);
            p.stock = std::stoi(data["stock"]);
            p.threshold = std::stoi(data.count("threshold") ? data["threshold"] : "0");
            p.desc = data["desc"];
            if (p.name.empty()) return makeHttpResponse(400, "{\"error\":\"Missing product name\"}");
            products.push_back(p);
            return makeHttpResponse(201, productToJson(p));
        }
        if (path == "/api/sales") {
            auto data = parseJsonObject(body);
            Sale sale;
            sale.id = nextSaleId.fetch_add(1);
            sale.invoiceNo = data.count("invoiceNo") ? data["invoiceNo"] : "INV-" + std::to_string(sale.id);
            sale.date = data.count("date") ? data["date"] : todayString();
            sale.customer = data.count("customer") ? data["customer"] : "Walk-in";
            sale.cashier = data.count("cashier") ? data["cashier"] : "Unknown";
            sale.total = std::stoi(data["total"]);
            sale.paid = std::stoi(data["paid"]);
            sale.changeAmount = sale.paid - sale.total;
            if (sale.total <= 0) return makeHttpResponse(400, "{\"error\":\"Invalid sale amount\"}");
            if (!data.count("items")) return makeHttpResponse(400, "{\"error\":\"Missing items\"}");
            // This parser handles only one item field per object. For frontend use, adapt body format.
            sale.items.push_back({ data["itemName"], std::stoi(data["itemQty"]), std::stoi(data["itemPrice"]) });
            for (auto &item : sale.items) {
                auto it = std::find_if(products.begin(), products.end(), [&](const Product &p) { return p.name == item.name; });
                if (it != products.end()) {
                    it->stock = std::max(0, it->stock - item.qty);
                }
            }
            sales.push_back(sale);
            return makeHttpResponse(201, saleToJson(sale));
        }
    }

    if (method == "PUT") {
        if (path.rfind("/api/products/", 0) == 0) {
            int id = std::stoi(path.substr(14));
            auto data = parseJsonObject(body);
            auto it = std::find_if(products.begin(), products.end(), [&](const Product &p) { return p.id == id; });
            if (it == products.end()) return makeHttpResponse(404, "{\"error\":\"Product not found\"}");
            if (data.count("name")) it->name = data["name"];
            if (data.count("category")) it->category = data["category"];
            if (data.count("price")) it->price = std::stoi(data["price"]);
            if (data.count("cost")) it->cost = std::stoi(data["cost"]);
            if (data.count("stock")) it->stock = std::stoi(data["stock"]);
            if (data.count("threshold")) it->threshold = std::stoi(data["threshold"]);
            if (data.count("desc")) it->desc = data["desc"];
            return makeHttpResponse(200, productToJson(*it));
        }
    }

    if (method == "DELETE") {
        if (path.rfind("/api/products/", 0) == 0) {
            int id = std::stoi(path.substr(14));
            auto before = products.size();
            products.erase(std::remove_if(products.begin(), products.end(), [&](const Product &p) { return p.id == id; }), products.end());
            if (products.size() == before) return makeHttpResponse(404, "{\"error\":\"Product not found\"}");
            return makeHttpResponse(200, "{\"deleted\":true}");
        }
    }

    return makeHttpResponse(404, "{\"error\":\"Endpoint not found\"}");
}

static std::string getRequestLine(const std::string &request, std::string &method, std::string &path, std::string &body) {
    std::istringstream req(request);
    std::string line;
    std::getline(req, line);
    if (line.back() == '\r') line.pop_back();
    std::istringstream rline(line);
    rline >> method >> path;
    std::string header;
    size_t contentLength = 0;
    while (std::getline(req, line) && line != "\r" && !line.empty()) {
        if (line.back() == '\r') line.pop_back();
        if (line.rfind("Content-Length:", 0) == 0) {
            contentLength = std::stoul(line.substr(15));
        }
    }
    if (contentLength > 0) {
        body.resize(contentLength);
        req.read(&body[0], contentLength);
    }
    return line;
}

static void initData() {
    users = {
        {1, "Admin User", "admin", "admin123", "admin", "AU"},
        {2, "Sales Staff", "sales", "sales123", "sales", "SS"}
    };
    products = {
        {1, "Espresso", "Hot Coffee", 250, 80, 45, 10, "Strong rich espresso shot"},
        {2, "Cappuccino", "Hot Coffee", 320, 100, 38, 10, "Espresso with steamed milk foam"},
        {3, "Latte", "Hot Coffee", 350, 110, 42, 10, "Smooth espresso with creamy milk"},
        {4, "Cold Brew", "Cold Coffee", 380, 120, 20, 8, "Slow-steeped cold coffee"},
        {5, "Iced Mocha", "Cold Coffee", 420, 140, 7, 8, "Chocolate iced coffee"},
        {6, "Caramel Frap", "Cold Coffee", 450, 150, 5, 8, "Blended caramel coffee"},
        {7, "Green Tea", "Tea", 200, 50, 60, 15, "Organic Japanese green tea"},
        {8, "Croissant", "Pastry", 280, 90, 12, 5, "Buttery flaky croissant"},
        {9, "Brownie", "Pastry", 220, 70, 18, 5, "Fudgy chocolate brownie"},
        {10, "Cheese Sandwich", "Snack", 350, 130, 3, 5, "Grilled cheese sandwich"}
    };
    sales = {
        {1, "INV-001", "2025-05-28", "Sales Staff", "Walk-in", {{"Espresso", 2, 250}, {"Croissant", 1, 280}}, 780, 800, 20},
        {2, "INV-002", "2025-05-29", "Sales Staff", "Ahmed Khan", {{"Cappuccino", 2, 320}, {"Brownie", 2, 220}}, 1080, 1100, 20},
        {3, "INV-003", "2025-05-30", "Sales Staff", "Sara Ali", {{"Latte", 1, 350}, {"Cold Brew", 1, 380}}, 730, 730, 0},
        {4, "INV-004", "2025-06-01", "Sales Staff", "Walk-in", {{"Caramel Frap", 3, 450}}, 1350, 1400, 50},
        {5, "INV-005", "2025-06-02", "Sales Staff", "Hamza Raza", {{"Iced Mocha", 2, 420}, {"Cheese Sandwich", 1, 350}}, 1190, 1200, 10}
    };
    expenses = {
        {1, "2025-06-01", "Milk supply", 4500},
        {2, "2025-05-30", "Coffee beans", 12000},
        {3, "2025-05-28", "Disposable cups", 2800}
    };
}

static std::size_t parseContentLength(const std::string &request) {
    auto pos = request.find("Content-Length:");
    if (pos == std::string::npos) return 0;
    auto end = request.find('\r', pos);
    if (end == std::string::npos) end = request.find('\n', pos);
    if (end == std::string::npos) return 0;
    std::string value = request.substr(pos + 15, end - (pos + 15));
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) value.pop_back();
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front()))) value.erase(value.begin());
    return static_cast<std::size_t>(std::stoul(value));
}

static void clientHandler(socket_t clientSock) {
    std::array<char, 8192> buffer;
    std::string request;
    std::size_t expectedBody = 0;
    bool headersComplete = false;
    while (true) {
        int received = recv(clientSock, buffer.data(), static_cast<int>(buffer.size()), 0);
        if (received <= 0) break;
        request.append(buffer.data(), received);
        if (!headersComplete) {
            auto headerEnd = request.find("\r\n\r\n");
            if (headerEnd != std::string::npos) {
                headersComplete = true;
                expectedBody = parseContentLength(request);
                if (request.size() >= headerEnd + 4 + expectedBody) break;
            }
        } else {
            if (request.size() >= expectedBody) break;
        }
    }
    if (request.empty()) {
#ifdef _WIN32
        closesocket(clientSock);
#else
        close(clientSock);
#endif
        return;
    }

    std::string method, path, body;
    getRequestLine(request, method, path, body);
    std::string response = handleRequest(method, path, body);
    send(clientSock, response.c_str(), static_cast<int>(response.size()), 0);
#ifdef _WIN32
    closesocket(clientSock);
#else
    close(clientSock);
#endif
}

int main() {
#ifdef _WIN32
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        std::cerr << "Failed to initialize Winsock\n";
        return 1;
    }
#endif
    initData();

    socket_t listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener == INVALID_SOCKET_FD) {
        std::cerr << "Failed to create socket\n";
        return 1;
    }

    int opt = 1;
#ifdef _WIN32
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));
#else
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
#endif

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(8080);

    if (bind(listener, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        std::cerr << "Bind failed. Is port 8080 already in use?\n";
        return 1;
    }

    if (listen(listener, 8) < 0) {
        std::cerr << "Listen failed\n";
        return 1;
    }

    std::cout << "Coffee backend listening on http://localhost:8080\n";
    while (true) {
        sockaddr_in clientAddr{};
        socklen_t clientLen = sizeof(clientAddr);
        socket_t clientSock = accept(listener, reinterpret_cast<sockaddr*>(&clientAddr), &clientLen);
        if (clientSock == INVALID_SOCKET_FD) continue;
        clientHandler(clientSock);
    }

#ifdef _WIN32
    closesocket(listener);
    WSACleanup();
#else
    close(listener);
#endif
    return 0;
}
