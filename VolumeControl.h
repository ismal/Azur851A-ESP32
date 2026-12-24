#pragma once
#include <Arduino.h>
#include "Azur851A.h"

// Every volume change goes through here.
//
// The amp's own Volume Up command keeps raising the volume until it receives
// Volume Stop, so a crash, a lost frame or a stalled network could leave it
// running. It is therefore never sent. Holding + or - sends single "go to
// volume" steps instead: if anything fails, the volume simply stays put.
class VolumeControl {
public:
  VolumeControl(Azur851A& amp, int limit) : amp_(amp), limit_(limit) {}

  // Both return false when refused because too many commands are waiting.
  bool set(int level);            // clamped to 0..limit
  bool step(int direction);       // one step, +1 or -1

  // The level a step would start from. False = unknown, or changing right now.
  bool currentLevel(int& level) const;

  void holdStart(int direction);  // keeps stepping while holdKeepAlive() is called
  void holdKeepAlive();
  void holdEnd();

  // Sends a raw frame such as "#1,13,20", but not around the volume limit.
  // Returns nullptr when accepted, otherwise a message for the user.
  const char* sendRaw(String line);

  void loop();

private:
  bool apply(int level);
  void handleReport(int level);
  void learn();
  void learnLoop(uint32_t now);
  void holdLoop(uint32_t now);

  static const uint32_t KEEPALIVE_MS = 700;   // hold ends when keep-alives stop
  static const uint32_t STEP_MS = 150;        // pace while holding
  static const uint32_t REPLY_MS = 1500;      // the amp must report a change within this time
  static const int MAX_HOLD_UP_STEPS = 30;    // one hold can't raise the volume further than this
  static const int MAX_AHEAD = 3;             // steps sent but not yet reported by the amp

  Azur851A& amp_;
  const int limit_;

  int target_ = 0;                // last level sent
  bool pending_ = false;          // ... and not confirmed yet
  uint32_t waitMs_ = 0;           // waiting for a reply since
  static const uint8_t MAX_SENT = 8;
  int8_t sent_[MAX_SENT];         // levels sent and not confirmed yet, oldest first
  uint8_t sentCount_ = 0;
  int other_ = -1;                // reported in the meantime, but not sent by us
  uint32_t seenReports_ = 0;

  int holdDirection_ = 0;
  int holdSteps_ = 0;
  uint32_t keepAliveMs_ = 0;
  uint32_t stepMs_ = 0;

  uint8_t learnPhase_ = 0;        // 0 = not learning
  uint32_t learnMs_ = 0;
  int queuedSteps_ = 0;           // taps made while learning

  uint32_t limitMs_ = 0;
};
