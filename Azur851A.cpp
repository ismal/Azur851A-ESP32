#include "Azur851A.h"

void Azur851A::begin(HardwareSerial& port, int rxPin, int txPin) {
  port_ = &port;
  port_->begin(9600, SERIAL_8N1, rxPin, txPin);
}

void Azur851A::loop() {
  if (!port_) return;

  while (port_->available()) {
    char c = (char)port_->read();
    if (c == '#') {
      rxLen_ = 0;
      rxBuf_[rxLen_++] = c;
    } else if (c == '\r' || c == '\n') {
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

  // Pace outgoing frames so the amp's parser is never flooded.
  if (txCount_ > 0 && millis() - lastTxMs_ >= TX_GAP_MS) {
    String& line = txQueue_[txHead_];
    port_->print(line);
    port_->print('\r');
    if (logHandler_) logHandler_(true, line.c_str());
    txHead_ = (txHead_ + 1) % TX_QUEUE_LEN;
    txCount_--;
    lastTxMs_ = millis();
  }
}

// ---------------------------------------------------------------- sending

void Azur851A::send(uint8_t group, uint8_t number, const char* data, bool coalesce) {
  char line[24];
  snprintf(line, sizeof(line), "#%u,%02u,%s", group, number, data ? data : "");

  // For absolute "set" commands only the latest value matters, so replace a
  // still-queued frame of the same command instead of queueing another one.
  if (coalesce) {
    char prefix[12];
    snprintf(prefix, sizeof(prefix), "#%u,%02u,", group, number);
    for (uint8_t i = 0; i < txCount_; i++) {
      String& queued = txQueue_[(txHead_ + i) % TX_QUEUE_LEN];
      if (queued.startsWith(prefix)) {
        queued = line;
        return;
      }
    }
  }
  enqueue(line);
}

void Azur851A::enqueue(const String& line) {
  if (txCount_ == TX_QUEUE_LEN) {  // full: drop the oldest frame
    txHead_ = (txHead_ + 1) % TX_QUEUE_LEN;
    txCount_--;
  }
  txQueue_[(txHead_ + txCount_) % TX_QUEUE_LEN] = line;
  txCount_++;
}

static void twoDigits(char* out, int value, int lo, int hi) {
  snprintf(out, 4, "%02d", constrain(value, lo, hi));
}

void Azur851A::selectInput(int input, bool balanced) {
  if (input < 1 || input > 7) return;
  send(1, input, (balanced && input <= 2) ? "1" : "");
}

void Azur851A::inputUp()               { send(1, 9); }
void Azur851A::inputDown()             { send(1, 10); }
void Azur851A::setTapeMonitor(bool on) { send(1, 8, on ? "1" : "0"); }
void Azur851A::setPower(bool on)       { send(1, 11, on ? "1" : "0"); }

// The V1.0 document is contradictory here ("0 - Mute On; 1 - Mute Off"), but its
// own example and the Group 4 reply table both use 1 = mute on.
void Azur851A::setMute(bool on)        { send(1, 12, on ? "1" : "0"); }

void Azur851A::setVolume(int level) {
  char d[4];
  twoDigits(d, level, 0, 96);
  send(1, 13, d, true);
}

void Azur851A::volumeUp()              { send(1, 14); }
void Azur851A::volumeDown()            { send(1, 15); }
void Azur851A::volumeStop()            { send(1, 16); }

void Azur851A::setBalance(int level) {
  char d[4];
  twoDigits(d, level, 0, 16);
  send(1, 17, d, true);
}

void Azur851A::balanceRight()          { send(1, 18); }
void Azur851A::balanceLeft()           { send(1, 19); }

void Azur851A::setLcdBrightness(int level) {
  char d[2] = { (char)('0' + constrain(level, 0, 2)), '\0' };
  send(1, 20, d, true);
}

void Azur851A::setSpeakers(int selection) {
  char d[2] = { (char)('0' + constrain(selection, 0, 2)), '\0' };
  send(1, 21, d, true);
}

void Azur851A::setBass(int level) {
  char d[4];
  twoDigits(d, level, 0, 30);
  send(1, 24, d, true);
}

void Azur851A::setTreble(int level) {
  char d[4];
  twoDigits(d, level, 0, 30);
  send(1, 25, d, true);
}

void Azur851A::setDirect(bool on)      { send(1, 26, on ? "1" : "0"); }

void Azur851A::requestVersions() {
  send(2, 1);
  send(2, 2);
}

bool Azur851A::setInputName(int input, const String& name) {
  // Command data is limited to 10 characters: "<n>," + up to 8 name chars.
  if (input < 1 || input > 8 || name.length() == 0 || name.length() > 8) return false;
  for (size_t i = 0; i < name.length(); i++) {
    char c = name[i];
    if (c < 0x20 || c > 0x7E || c == ',' || c == '#') return false;
  }
  char data[20];
  snprintf(data, sizeof(data), "%d,%s", input, name.c_str());
  send(2, 3, data);
  state_.inputNames[input - 1] = name;
  return true;
}

void Azur851A::sendRaw(String line) {
  line.trim();
  if (line.isEmpty() || line.length() > 22) return;
  if (line[0] != '#') line = "#" + line;
  enqueue(line);
}

// -------------------------------------------------------------- receiving

void Azur851A::handleLine(const char* line) {
  state_.lastRxMs = millis();
  if (logHandler_) logHandler_(false, line);

  const char* p = line + 1;  // skip '#'
  char* end;
  long group = strtol(p, &end, 10);
  if (end == p || *end != ',') return;
  p = end + 1;
  long number = strtol(p, &end, 10);
  if (end == p) return;
  const char* data = (*end == ',') ? end + 1 : "";

  switch (group) {
    case 3: handleSetupReply(number, data); break;
    case 4: handleUpdate(number, data); break;
    case 5:
      state_.lastError = number;
      state_.lastErrorMs = millis();
      break;
  }
}

void Azur851A::handleSetupReply(int number, const char* data) {
  switch (number) {
    case 1: state_.softwareVersion = data; break;
    case 2: state_.protocolVersion = data; break;
    case 3: {
      int input = atoi(data);
      const char* comma = strchr(data, ',');
      if (input >= 1 && input <= 8 && comma) {
        String name(comma + 1);
        name.trim();  // the amp pads names with spaces
        state_.inputNames[input - 1] = name;
        if (nameHandler_) nameHandler_(input, name);
      }
      break;
    }
  }
}

void Azur851A::handleUpdate(int number, const char* data) {
  const bool hasData = data[0] != '\0';
  const int v = atoi(data);

  if (number >= 1 && number <= 7) {
    state_.input = number;
    state_.inputBalanced = (number <= 2 && data[0] == '1') ? 1 : 0;
    return;
  }

  switch (number) {
    case 8:  state_.tapeMonitor = v; break;
    case 11: state_.power = v; break;
    case 12: state_.mute = v; break;
    case 13: if (hasData) state_.volume = v; break;
    case 14: state_.volumeRamp = 1; break;
    case 15: state_.volumeRamp = -1; break;
    case 16:
      state_.volumeRamp = 0;
      if (hasData) state_.volume = v;
      break;
    case 17: state_.balance = v; break;
    case 20: state_.lcd = v; break;
    case 21: state_.speakers = v; break;
    case 22: state_.headphones = v; break;
    case 23: state_.abusInput = v; break;
    case 24: state_.bass = v; break;
    case 25: state_.treble = v; break;
    case 26: state_.direct = v; break;
  }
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
