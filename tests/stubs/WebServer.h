#pragma once
#include <map>
#include "Arduino.h"

#define HTTP_GET 1
#define HTTP_POST 2
typedef std::map<std::string, std::string> Fields;

enum HTTPRawStatus { RAW_START, RAW_WRITE, RAW_END, RAW_ABORTED };
struct HTTPRaw { HTTPRawStatus status; size_t totalSize, currentSize; uint8_t buf[1436]; };

struct WebServer {
  std::map<std::string, std::function<void()>> routes, dataRoutes;
  Fields args, headers;
  std::string collected;  // like the real one, only knows the headers it was told to collect
  struct Client { IPAddress ip; bool gone = false; IPAddress remoteIP() const { return ip; } bool connected() const { return !gone; } } sender;
  Client& client() { return sender; }
  std::string host;
  int code = 0;
  std::string text;
  WebServer(int) {}
  void on(const char* path, int method, std::function<void()> f) { routes[(method == HTTP_GET ? "GET " : "POST ") + std::string(path)] = f; }
  void on(const char* path, int method, std::function<void()> f, std::function<void()> data) { on(path, method, f); dataRoutes["POST " + std::string(path)] = data; }
  // The body of an upload. For a form the real one has no raw data either.
  HTTPRaw* body = nullptr;
  int bodySize = 0;
  HTTPRaw& raw() { if (!body) { puts("raw() without raw data"); exit(1); } return *body; }
  int clientContentLength() const { return bodySize; }
  static String urlDecode(const String& t) {
    std::string out;
    for (size_t i = 0; i < t.length(); i++) {
      if (t[i] == '%' && i + 2 < t.length()) { out += (char)strtol(t.s.substr(i + 1, 2).c_str(), nullptr, 16); i += 2; }
      else out += t[i] == '+' ? ' ' : t[i];
    }
    return out;
  }
  void onNotFound(std::function<void()>) {}
  void collectHeaders(const char** names, size_t n) { for (size_t i = 0; i < n; i++) collected += std::string(names[i]) + ";"; }
  void begin() {}
  void handleClient() {}
  String hostHeader() { return host; }
  bool hasHeader(const char* n) { return collected.find(std::string(n) + ";") != std::string::npos && headers.count(n) && !headers[n].empty(); }
  String header(const char* n) { return hasHeader(n) ? headers[n] : ""; }
  bool hasArg(const char* n) { return args.count(n) > 0; }
  String arg(const char* n) { return args.count(n) ? args[n] : ""; }
  Fields replyHeaders;
  void sendHeader(const char* n, const char* v) { replyHeaders[n] = v; }
  void send(int c, const char*, const String& t) { code = c; text = t.s; }
  void send(int c, const char*) { code = c; text = ""; }
  void send_P(int c, const char*, const char* t) { code = c; text = t; }
};
