#include "Azur851A.h"

// 0 means "never" for a time, so a real time of 0 becomes one millisecond earlier.
// Not later: a time in the future would look 49 days old.
static uint32_t notZero(uint32_t ms) { return ms ? ms : 0xFFFFFFFF; }

void Azur851A::begin(HardwareSerial& port, int rxPin, int txPin) {
  port_ = &port;
  port_->setRxBufferSize(1024);  // keep replies that arrive while the network is busy
  port_->begin(9600, SERIAL_8N1, rxPin, txPin);
}

void Azur851A::loop() {
  if (!port_) return;

  while (port_->available()) {
    char c = (char)port_->read();
    rxMs_ = millis();
    if (c == '#') {
      rxLen_ = 0;
      rxBuf_[rxLen_++] = c;
    } else if (c == '\r' || c == '\n') {
      while (rxLen_ > 1 && rxBuf_[rxLen_ - 1] == ' ') rxLen_--;  // the amp may pad with spaces
      if (rxLen_ > 0) {
        rxBuf_[rxLen_] = '\0';
        handleLine(rxBuf_);
        rxLen_ = 0;
      }
    } else if (rxLen_ > 0) {  // ignore noise until the next '#'
      if (rxLen_ < RX_BUF_LEN - 1) rxBuf_[rxLen_++] = c;
      else rxLen_ = 0;        // overlong frame, drop it
    }
  }

  // The first half of a message may be old already, if the ESP32 was busy after it came in.
  if (rxLen_ == 0) emptyMs_ = millis();

  // Pace outgoing frames so the amp's parser is never flooded.
  if (txCount_ > 0 && !reserved_ && millis() - lastTxMs_ >= TX_GAP_MS) {
    transmit(txQueue_[txHead_].c_str(), txQuiet_[txHead_]);
    txHead_ = (txHead_ + 1) % TX_QUEUE_LEN;
    txCount_--;
  }
  reserved_ = false;
  checkLink();
}

void Azur851A::transmit(const char* line, bool quiet) {
  port_->print(line);
  port_->print('\r');
  if (logHandler_ && !quiet) logHandler_(true, line);
  lastTxMs_ = millis();
  if (link_ == LINK_IDLE) {
    link_ = LINK_WAITING;
    linkMs_ = lastTxMs_;
  }
}

// Not while a message from the amp is coming in: it may be a new volume.
bool Azur851A::readyNow() {
  if (!port_) return false;
  const bool receiving = port_->available() || (rxLen_ > 0 && millis() - rxMs_ < TX_GAP_MS);
  if (!receiving && millis() - lastTxMs_ >= TX_GAP_MS) return true;
  reserved_ = true;
  return false;
}

bool Azur851A::setVolumeNow(int level) {
  if (!readyNow()) return false;
  char line[12];
  snprintf(line, sizeof(line), "#1,13,%02d", constrain(level, 0, 96));
  transmit(line, false);
  return true;
}

bool Azur851A::volumeStopNow() {
  if (!readyNow()) return false;
  transmit("#1,16,", false);
  return true;
}

bool Azur851A::nudgeDownNow() {
  if (!readyNow()) return false;
  transmit("#1,15,", false);
  transmit("#1,16,", false);  // at once, so that nothing can get in between
  return true;
}

// Notices when the amp stops answering. A command that changes nothing may not be
// answered, so silence alone proves nothing: ask for the protocol version, twice,
// before deciding that the amp is gone. The same question is asked every few
// seconds when it is quiet, because a level remembered from before the cable was
// unplugged can be far too loud.
void Azur851A::checkLink() {
  const uint32_t now = millis();
  if (link_ == LINK_IDLE) {
    if (txCount_ == 0 && now - linkMs_ > HEARTBEAT_MS && (!state_.lastRxMs || now - state_.lastRxMs > HEARTBEAT_MS)) {
      pings_ = 1;
      quietPongs_ = 0;
      ping();
      link_ = LINK_PINGED;
      linkMs_ = now;
    }
  } else if (now - linkMs_ > REPLY_MS) {
    linkMs_ = now;
    if (link_ == LINK_WAITING) pings_ = 0;
    if (pings_ < 2) {
      pings_++;
      quietPongs_ = 0;
      ping();
      link_ = LINK_PINGED;
    } else {
      link_ = LINK_IDLE;
      state_.noReply = true;
      state_.volume = UNKNOWN;
      state_.volumeFresh = false;
      state_.volumeRamp = 0;
      // It may come back in standby and not muted. The page asks for the opposite of what is
      // known, so with an old state Power and Mute would do nothing, however often they're tapped.
      if (state_.power == 1) state_.power = UNKNOWN;
      state_.mute = UNKNOWN;
    }
  }

  // Stop counting after a day: millis() wraps after 49 days, which would make an
  // old message or error look new again.
  const uint32_t DAY_MS = 24UL * 60 * 60 * 1000;
  if (state_.lastRxMs && now - state_.lastRxMs > DAY_MS) state_.lastRxMs = notZero(now - DAY_MS);
  if (state_.lastError && now - state_.lastErrorMs > DAY_MS) state_.lastErrorMs = now - DAY_MS;
}

void Azur851A::heardFromAmp() {
  state_.lastRxMs = notZero(millis());
  link_ = LINK_IDLE;
  if (state_.noReply) {
    state_.noReply = false;
    volumeStop();  // harmless, and the amp may answer it with its volume
  }
}

// ---------------------------------------------------------------- sending

bool Azur851A::send(uint8_t group, uint8_t number, const char* data, bool coalesce) {
  char line[24];
  snprintf(line, sizeof(line), "#%u,%02u,%s", group, number, data ? data : "");

  // For absolute "set" commands only the latest value matters, so replace the same
  // command if it is still waiting. Only the last one in the queue: replacing an
  // earlier one would move the new value ahead of the commands in between.
  if (coalesce && txCount_ > 0) {
    char prefix[12];
    snprintf(prefix, sizeof(prefix), "#%u,%02u,", group, number);
    String& last = txQueue_[(txHead_ + txCount_ - 1) % TX_QUEUE_LEN];
    if (last.startsWith(prefix)) {
      last = line;
      return true;
    }
  }
  return enqueue(line);
}

// Refuses new frames when full, so that nothing already queued is lost. The last
// slot is kept for Volume Stop, which must always fit.
bool Azur851A::enqueue(const String& line, bool quiet) {
  const bool stop = line.startsWith("#1,16,");
  if (stop && txCount_ > 0 && txQueue_[(txHead_ + txCount_ - 1) % TX_QUEUE_LEN].startsWith("#1,16,")) return true;
  if (txCount_ >= (stop ? TX_QUEUE_LEN : TX_QUEUE_LEN - 1)) return false;
  txQueue_[(txHead_ + txCount_) % TX_QUEUE_LEN] = line;
  txQuiet_[(txHead_ + txCount_) % TX_QUEUE_LEN] = quiet;
  txCount_++;
  return true;
}

static void twoDigits(char* out, int value, int lo, int hi) {
  snprintf(out, 4, "%02d", constrain(value, lo, hi));
}

bool Azur851A::selectInput(int input, bool balanced) {
  if (input < 1 || input > 7) return false;
  return send(1, input, (balanced && input <= 2) ? "1" : "");
}

bool Azur851A::inputUp()               { return send(1, 9); }
bool Azur851A::inputDown()             { return send(1, 10); }
bool Azur851A::setTapeMonitor(bool on) { return send(1, 8, on ? "1" : "0"); }
bool Azur851A::setPower(bool on)       { return send(1, 11, on ? "1" : "0"); }

// The V1.0 document contradicts itself here. Its command table says "0 - Mute On", and that is
// how a real 851A works: https://github.com/errestan/cambridge-audio-azur-851
bool Azur851A::setMute(bool on) {
  const char d[] = { on ? MUTE_ON : MUTE_OFF, '\0' };
  return send(1, 12, d);
}

bool Azur851A::setVolume(int level) {
  char d[4];
  twoDigits(d, level, 0, 96);
  return send(1, 13, d, true);
}

bool Azur851A::volumeDown()            { return send(1, 15); }
bool Azur851A::volumeStop()            { return send(1, 16); }

void Azur851A::stopNow() {
  if (!port_) return;
  txCount_ = 0;
  port_->print("\r#1,16,\r");  // the first CR ends a frame that was cut off by a reset
  port_->flush();
  lastTxMs_ = millis();
  if (logHandler_) logHandler_(true, "#1,16,");
}

bool Azur851A::setBalance(int level) {
  char d[4];
  twoDigits(d, level, 0, 16);
  return send(1, 17, d, true);
}

bool Azur851A::balanceRight()          { return send(1, 18); }
bool Azur851A::balanceLeft()           { return send(1, 19); }

bool Azur851A::setLcdBrightness(int level) {
  char d[2] = { (char)('0' + constrain(level, 0, 2)), '\0' };
  return send(1, 20, d, true);
}

bool Azur851A::setSpeakers(int selection) {
  char d[2] = { (char)('0' + constrain(selection, 0, 2)), '\0' };
  return send(1, 21, d, true);
}

bool Azur851A::setBass(int level) {
  char d[4];
  twoDigits(d, level, 0, 30);
  return send(1, 24, d, true);
}

bool Azur851A::setTreble(int level) {
  char d[4];
  twoDigits(d, level, 0, 30);
  return send(1, 25, d, true);
}

bool Azur851A::setDirect(bool on)      { return send(1, 26, on ? "1" : "0"); }

bool Azur851A::requestVersions() {
  if (txCount_ + 2 >= TX_QUEUE_LEN) return false;  // both or neither
  quietPongs_ = 0;                                 // show the replies in the log
  return send(2, 1) && send(2, 2);
}

bool Azur851A::ping() {
  if (!enqueue("#2,02,", true)) return false;
  quietPongs_++;
  return true;
}

// Command data is limited to 10 characters: "<n>," + up to 8 name characters.
bool Azur851A::validInputName(const String& name) {
  if (name.length() == 0 || name.length() > 8) return false;
  for (size_t i = 0; i < name.length(); i++) {
    char c = name[i];
    if (c < 0x20 || c > 0x7E || c == ',' || c == '#') return false;
  }
  return true;
}

bool Azur851A::setInputName(int input, const String& name) {
  if (input < 1 || input > 8 || !validInputName(name)) return false;
  char data[20];
  snprintf(data, sizeof(data), "%d,%s", input, name.c_str());
  if (!send(2, 3, data)) return false;
  state_.inputNames[input - 1] = name;
  return true;
}

bool Azur851A::sendRaw(const String& line) {
  return enqueue(line);
}

// -------------------------------------------------------------- receiving

void Azur851A::handleLine(const char* line) {
  if (quietPongs_ > 0 && strncmp(line, "#3,02,", 6) == 0) quietPongs_--;
  else if (logHandler_) logHandler_(false, line);

  const char* p = line + 1;  // skip '#'
  char* end;
  long group = strtol(p, &end, 10);
  if (end == p || *end != ',') return;
  p = end + 1;
  long number = strtol(p, &end, 10);
  if (end == p || (*end != ',' && *end != '\0')) return;
  const char* data = (*end == ',') ? end + 1 : "";

  bool valid = false;  // noise is not a sign of life
  switch (group) {
    case 3: valid = handleSetupReply(number, data); break;
    case 4: valid = handleUpdate(number, data); break;
    case 5:
      valid = number >= 1 && number <= 9;
      if (!valid) break;
      state_.lastError = number;
      state_.lastErrorMs = millis();
      break;
  }
  if (valid) heardFromAmp();
}

bool Azur851A::handleSetupReply(int number, const char* data) {
  switch (number) {
    case 1:
      if (!isdigit((unsigned char)data[0])) return false;
      state_.softwareVersion = data;
      return true;
    case 2:
      if (!isdigit((unsigned char)data[0])) return false;
      state_.protocolVersion = data;
      state_.pongs++;
      return true;
    case 3: {
      int input = atoi(data);
      const char* comma = strchr(data, ',');
      if (input >= 1 && input <= 8 && comma) {
        String name(comma + 1);
        name.trim();  // the amp pads names with spaces
        state_.inputNames[input - 1] = name;
        if (nameHandler_) nameHandler_(input, name);
        return true;
      }
      return false;
    }
  }
  return false;
}

// Ignores empty, garbled and out-of-range levels: later steps build on this value.
bool Azur851A::handleVolume(const char* data) {
  char* end;
  const long level = strtol(data, &end, 10);
  if (end == data || *end != '\0' || level < 0 || level > 96) return false;
  state_.volume = level;
  state_.volumeFresh = true;
  state_.volumeMs = emptyMs_;
  state_.volumeReports++;
  state_.recentLevels[state_.volumeReports % 16] = level;
  return true;
}

// Stores a reported value, ignoring anything empty, garbled or out of range.
static bool store(int8_t& field, const char* data, int lo, int hi) {
  char* end;
  const long v = strtol(data, &end, 10);
  if (end == data || *end != '\0' || v < lo || v > hi) return false;
  field = (int8_t)v;
  return true;
}

bool Azur851A::handleUpdate(int number, const char* data) {
  if (number >= 1 && number <= 7) {
    if (data[0] != '\0' && strcmp(data, "0") != 0 && strcmp(data, "1") != 0) return false;
    state_.input = number;
    state_.inputBalanced = (number <= 2 && data[0] == '1') ? 1 : 0;
    if (inputHandler_) inputHandler_(number, state_.inputBalanced == 1);
    return true;
  }

  switch (number) {
    case 8:  return store(state_.tapeMonitor, data, 0, 1);
    case 11:
      if (!store(state_.power, data, 0, 1)) return false;
      if (state_.power == 0) state_.volumeRamp = 0;
      return true;
    case 12: return store(state_.mute, data, 0, 1);
    case 13: return handleVolume(data);
    case 14: state_.volumeRamp = 1; state_.volumeFresh = false; return true;
    case 15: state_.volumeRamp = -1; state_.volumeFresh = false; return true;
    case 16:
      if (!handleVolume(data)) {
        state_.volumeFresh = false;  // it changed, but to what?
        return false;
      }
      if (state_.volumeRamp == 0) state_.idleStops++;
      state_.volumeRamp = 0;
      state_.stopReports++;
      return true;
    case 17: return store(state_.balance, data, 0, 16);
    case 20: return store(state_.lcd, data, 0, 2);
    case 21: return store(state_.speakers, data, 0, 2);
    case 22: return store(state_.headphones, data, 0, 1);
    case 23: return store(state_.abusInput, data, 1, 8);
    case 24: return store(state_.bass, data, 0, 30);
    case 25: return store(state_.treble, data, 0, 30);
    case 26: return store(state_.direct, data, 0, 1);
  }
  return false;
}

const char* Azur851A::errorText(int code) {
  switch (code) {
    case 0: return "";
    case 1: return "Overload";
    case 2: return "DC offset";
    case 3: return "Over temperature";
    case 4: return "Clipping";
    case 5: return "Mains fail";
    case 6: return "Speaker fail";
    case 7: return "Command group unknown";
    case 8: return "Command number unknown";
    case 9: return "Command data error";
    default: return "Unknown error";
  }
}
