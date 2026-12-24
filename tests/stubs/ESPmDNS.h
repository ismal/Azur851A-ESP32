#pragma once
struct Mdns { void begin(const char*) {} void addService(const char*, const char*, int) {} };
static Mdns MDNS;
