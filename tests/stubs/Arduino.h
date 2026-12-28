// Just enough of the Arduino API to run the project's code on a PC.
#pragma once
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <string>

extern uint32_t fakeMs;  // the clock, moved by the tests
inline uint32_t millis() { return fakeMs; }
inline void delay(uint32_t ms) { fakeMs += ms; }

#define SERIAL_8N1 0
#define INPUT_PULLUP 0
#define LOW 0
#define HIGH 1
#define constrain(x, lo, hi) ((x) < (lo) ? (lo) : ((x) > (hi) ? (hi) : (x)))
extern int buttonLevel;
inline void pinMode(int, int) {}
inline int digitalRead(int) { return buttonLevel; }

inline size_t strlcpy(char* out, const char* in, size_t size) {
  snprintf(out, size, "%s", in);
  return strlen(in);
}

struct String {
  std::string s;
  String() {}
  String(const char* c) : s(c ? c : "") {}
  String(const std::string& x) : s(x) {}
  explicit String(int n) : s(std::to_string(n)) {}
  size_t length() const { return s.size(); }
  const char* c_str() const { return s.c_str(); }
  char operator[](size_t i) const { return s[i]; }
  void reserve(size_t) {}
  long toInt() const { return atol(s.c_str()); }
  bool startsWith(const char* p) const { return s.rfind(p, 0) == 0; }
  int indexOf(char c) const { size_t p = s.find(c); return p == std::string::npos ? -1 : (int)p; }
  String substring(size_t from, size_t to) const { return s.substr(from, to - from); }
  void remove(int from) { s.erase(from); }
  void toLowerCase() { for (char& c : s) c = (char)tolower((unsigned char)c); }
  void trim() {
    while (!s.empty() && isspace((unsigned char)s.back())) s.pop_back();
    while (!s.empty() && isspace((unsigned char)s.front())) s.erase(0, 1);
  }
  String& operator+=(const String& o) { s += o.s; return *this; }
  String& operator+=(const char* o) { s += o; return *this; }
  String& operator+=(char c) { s += c; return *this; }
  String& operator+=(int n) { s += std::to_string(n); return *this; }
  String& operator+=(long n) { s += std::to_string(n); return *this; }
  String& operator+=(uint32_t n) { s += std::to_string(n); return *this; }
};
inline String operator+(const String& a, const String& b) { return String(a.s + b.s); }
inline String operator+(const String& a, const char* b) { return String(a.s + b); }
inline String operator+(const char* a, const String& b) { return String(a + b.s); }
inline String operator+(const String& a, int b) { return String(a.s + std::to_string(b)); }
inline bool operator==(const String& a, const String& b) { return a.s == b.s; }
inline bool operator==(const String& a, const char* b) { return a.s == b; }
inline bool operator!=(const String& a, const String& b) { return a.s != b.s; }

struct IPAddress {
  int id = 0;
  bool operator==(const IPAddress& o) const { return id == o.id; }
  bool fromString(const String& t) {
    int a, b, c, d; char rest;
    return sscanf(t.c_str(), "%d.%d.%d.%d%c", &a, &b, &c, &d, &rest) == 4;
  }
  String toString() const { return "192.168.1.50"; }
};

// The port to the amp. Complete frames go to `sink`, feed() is what the amp says.
struct HardwareSerial {
  std::deque<char> in;
  std::string out;
  bool emptyLines = false;  // the sink also gets those
  std::function<void(std::string)> sink;
  void begin(int, int = 0, int = 0, int = 0) {}
  void setRxBufferSize(int) {}
  void setTxTimeoutMs(int) {}
  void flush() {}
  int available() { return (int)in.size(); }
  int read() { char c = in.front(); in.pop_front(); return c; }
  void print(char c) {
    if (c != '\r') { out += c; return; }
    if (sink && (!out.empty() || emptyLines)) sink(out);
    out.clear();
  }
  void print(const char* t) { while (*t) print(*t++); }
  void print(const String& t) { print(t.c_str()); }
  void feed(const std::string& t) { in.insert(in.end(), t.begin(), t.end()); }
  void println(const char*) {}
  template <class... A> void printf(const char*, A...) {}
};
extern HardwareSerial Serial, Serial1;

struct Esp { int restarts = 0; void restart() { restarts++; } };
extern Esp ESP;
