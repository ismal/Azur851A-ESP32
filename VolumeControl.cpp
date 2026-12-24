#include "VolumeControl.h"

// The level to step from: what was just requested, or what the amp last reported.
// If the amp reports something else while a request is on its way (someone turned
// the knob), use the lower of the two, so that a step can't make it louder.
bool VolumeControl::currentLevel(int& level) const {
  const Azur851A::State& s = amp_.state();
  if (pending_) level = other_ >= 0 && other_ < target_ ? other_ : target_;
  else if (s.volumeFresh && s.volumeRamp == 0) level = s.volume;
  else return false;
  return true;
}

bool VolumeControl::apply(int level) {
  level = constrain(level, 0, limit_);
  if (!amp_.setVolume(level)) return false;  // queue full
  const uint32_t now = millis();
  if (!pending_) {
    pending_ = true;
    waitMs_ = now;
    sentCount_ = 0;
  }
  target_ = level;
  other_ = -1;
  if (sentCount_ == MAX_SENT) {
    memmove(sent_, sent_ + 1, MAX_SENT - 1);
    sentCount_--;
  }
  sent_[sentCount_++] = level;
  return true;
}

// Sorts out the levels the amp reports while a request is on its way: replies to
// what was sent, which come in the same order, or a change made elsewhere.
void VolumeControl::handleReport(int level) {
  if (!pending_) return;
  for (uint8_t i = 0; i < sentCount_; i++) {
    if (sent_[i] != level) continue;
    sentCount_ -= i + 1;
    memmove(sent_, sent_ + i + 1, sentCount_);
    other_ = -1;
    waitMs_ = millis();
    if (sentCount_ == 0) pending_ = false;  // the last request is confirmed
    return;
  }
  other_ = level;
}

bool VolumeControl::set(int level) {
  holdDirection_ = 0;
  learnPhase_ = 0;
  queuedSteps_ = 0;
  return apply(level);
}

bool VolumeControl::step(int direction) {
  direction = constrain(direction, -1, 1);
  if (direction == 0) return true;
  int level;
  if (learnPhase_) queuedSteps_ = constrain(queuedSteps_ + direction, -3, 3);
  else if (currentLevel(level)) return apply(level + direction);
  else {
    learn();
    queuedSteps_ = direction;
  }
  return true;
}

void VolumeControl::holdStart(int direction) {
  holdDirection_ = direction > 0 ? 1 : -1;
  holdSteps_ = 0;
  keepAliveMs_ = millis();
  stepMs_ = millis() - STEP_MS;
  int level;
  if (!learnPhase_ && !currentLevel(level)) learn();
}

void VolumeControl::holdKeepAlive() {
  if (holdDirection_) keepAliveMs_ = millis();
}

void VolumeControl::holdEnd() {
  holdDirection_ = 0;
}

// The amp can't be asked for its volume, it only reports changes. Try Volume Stop
// first, which reports a level. If that isn't answered, nudge the volume down:
// down, so that a lost Volume Stop can never make it louder.
void VolumeControl::learn() {
  learnPhase_ = 1;
  learnMs_ = millis();
  queuedSteps_ = 0;
  amp_.volumeStop();
}

void VolumeControl::learnLoop(uint32_t now) {
  if (!learnPhase_) return;
  int level;
  if (currentLevel(level)) {
    learnPhase_ = 0;
    if (queuedSteps_) apply(level + queuedSteps_);
    queuedSteps_ = 0;
  } else if (learnPhase_ == 1 && now - learnMs_ > 300) {
    learnPhase_ = 2;
    amp_.volumeDown();
    amp_.volumeStop();
  } else if (learnPhase_ == 2 && now - learnMs_ > 900) {
    learnPhase_ = 3;
    amp_.volumeStop();
  } else if (learnPhase_ == 3 && now - learnMs_ > REPLY_MS) {  // no answer, give up
    learnPhase_ = 0;
    queuedSteps_ = 0;
    holdDirection_ = 0;
    amp_.volumeStop();
  }
}

void VolumeControl::holdLoop(uint32_t now) {
  if (!holdDirection_) return;
  if (now - keepAliveMs_ > KEEPALIVE_MS || (holdDirection_ > 0 && holdSteps_ >= MAX_HOLD_UP_STEPS)) {
    holdDirection_ = 0;
    return;
  }
  int level;
  if (learnPhase_ || now - stepMs_ < STEP_MS || !currentLevel(level)) return;
  if (pending_ && abs(target_ - amp_.state().volume) >= MAX_AHEAD) return;  // let the amp catch up
  const int next = constrain(level + holdDirection_, 0, limit_);
  if (next == level) return;
  if (!apply(next)) return;
  stepMs_ = now;
  holdSteps_++;
}

void VolumeControl::loop() {
  Azur851A::State& s = amp_.state();
  const uint32_t now = millis();

  if (s.volumeReports - seenReports_ > 16) seenReports_ = s.volumeReports - 16;
  while (seenReports_ != s.volumeReports) {
    seenReports_++;
    handleReport(s.recentLevels[seenReports_ % 16]);
  }

  if (pending_ && now - waitMs_ > REPLY_MS) {
    pending_ = false;
    // Not confirmed. The amp may not answer a request for the level it is at, and a
    // report below the request is safe to continue from. Otherwise the level we
    // remember may be louder than the real one, so don't build on it.
    if (s.volume != target_ && !(other_ >= 0 && other_ <= target_)) {
      s.volume = Azur851A::UNKNOWN;
      s.volumeFresh = false;
      holdDirection_ = 0;
    }
  }

  learnLoop(now);
  holdLoop(now);

  // Turned above the limit from the front panel or IR remote: pull it back down, or
  // to the lower level that was requested in the meantime.
  if (s.volumeFresh && s.volume > limit_ && now - limitMs_ > 1000) {
    limitMs_ = now;
    holdDirection_ = 0;
    amp_.volumeStop();  // it may still be rising
    apply(pending_ ? target_ : limit_);
  }
}

const char* VolumeControl::sendRaw(String line) {
  line.trim();
  if (line.length() == 0) return "Empty command.";
  if (line[0] != '#') line = "#" + line;
  if (line.length() > 22) return "Command too long.";
  for (size_t i = 0; i < line.length(); i++) {
    // Also stops a second command being hidden behind a line break.
    if (line[i] < 0x20 || line[i] > 0x7E || (i > 0 && line[i] == '#')) return "Only one command of plain characters.";
  }
  const char* c = line.c_str();
  if (line.length() < 6 || !isdigit((unsigned char)c[1]) || c[2] != ',' ||
      !isdigit((unsigned char)c[3]) || !isdigit((unsigned char)c[4]) || c[5] != ',')
    return "Format: #1,13,20 (group, two-digit number, data).";

  if (c[1] == '1') {
    const int number = (c[3] - '0') * 10 + (c[4] - '0');
    if (number == 14) return "Volume Up (#1,14) is blocked: it keeps rising until stopped. Use #1,13,NN.";
    if (number == 13) {
      const char* d = c + 6;
      const size_t n = strlen(d);
      if (n < 1 || n > 2 || !isdigit((unsigned char)d[0]) || (n == 2 && !isdigit((unsigned char)d[1])))
        return "Volume must be 00 to 96.";
      if (atoi(d) > 96) return "Volume must be 00 to 96.";
      return set(atoi(d)) ? nullptr : "Too many commands waiting, try again.";
    }
  }
  return amp_.sendRaw(line) ? nullptr : "Too many commands waiting, try again.";
}
