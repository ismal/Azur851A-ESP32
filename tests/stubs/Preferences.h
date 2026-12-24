// Simulated flash. Writing takes a few milliseconds, like the real thing.
#pragma once
#include <map>
#include "Arduino.h"

struct Flash {
  std::map<std::string, std::string> data;  // "namespace/key"
  bool broken = false;                      // writes fail
  int writes = 0;
};
extern Flash flash;

class Preferences {
  std::string ns_;
  size_t put(const char* key, const std::string& v) {
    fakeMs += 4;
    if (flash.broken) return 0;
    flash.writes++;
    flash.data[ns_ + key] = v;
    return v.size();
  }
  const std::string* get(const char* key) {
    auto it = flash.data.find(ns_ + key);
    return it == flash.data.end() ? nullptr : &it->second;
  }
public:
  bool begin(const char* ns, bool) { ns_ = std::string(ns) + "/"; return true; }
  String getString(const char* k, const String& d) { auto* v = get(k); return v ? String(*v) : d; }
  size_t putString(const char* k, const String& v) { return put(k, v.s); }
  bool getBool(const char* k, bool d) { auto* v = get(k); return v ? *v == "1" : d; }
  size_t putBool(const char* k, bool v) { return put(k, v ? "1" : "0"); }
  size_t getBytesLength(const char* k) { auto* v = get(k); return v ? v->size() : 0; }
  size_t getBytes(const char* k, void* out, size_t size) {
    auto* v = get(k);
    if (!v || v->size() > size) return 0;
    memcpy(out, v->data(), v->size());
    return v->size();
  }
  size_t putBytes(const char* k, const void* in, size_t n) { return put(k, std::string((const char*)in, n)); }
  bool isKey(const char* k) { return get(k); }
  bool remove(const char* k) { return !flash.broken && flash.data.erase(ns_ + k); }
  bool clear() {
    if (flash.broken) return false;
    for (auto it = flash.data.begin(); it != flash.data.end();)
      it = it->first.rfind(ns_, 0) == 0 ? flash.data.erase(it) : std::next(it);
    return true;
  }
};
