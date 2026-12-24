#pragma once
#include "Azur851A.h"

// All volume changes go through here, so that the volume can't run away or jump up
// when a phone, the WiFi, this ESP32 or the serial cable fails:
//
//  - The amp's Volume Up command is never used, because it keeps going until it is
//    stopped. Every change is a "go to level" command, and nothing goes above the limit.
//  - Relative changes (taps, holds, dragging the slider) start from a level that the
//    amp has just reported, never from a level that was only asked for. So they are
//    sent one at a time, and the next one waits for the amp's report.
//  - If the last report is more than a moment old, the amp is asked again first. It has
//    no command for that, but answers Volume Stop with its level.
class VolumeControl {
public:
  VolumeControl(Azur851A& amp, int limit) : amp_(amp), limit_(limit) {}

  // These return false when refused because too many commands are waiting.
  bool set(int level);                // go to a level, whatever the volume is now
  bool setFrom(int was, int level);   // the same, but only if the volume is `was`
  bool step(int direction);           // one step, +1 or -1

  // Keeps stepping while holdKeepAlive() is called. The id tells holds of different
  // phones apart: only the phone that started the last one can keep it going.
  void holdStart(int direction, int id = 0);
  void holdKeepAlive(int id = 0);
  void holdEnd(int id = 0);   // 0 = whoever started it

  // The volume, including changes that are on their way. False = not known for certain.
  bool currentLevel(int& level) const;

  // Sends a raw frame such as "#1,13,20", but not around the volume limit.
  // Returns nullptr when accepted, otherwise a message for the user.
  const char* sendRaw(String line);

  void loop();

private:
  bool known(int& level) const;
  bool send(int level);
  bool dispatch();
  bool wanted() const { return wantSet_ || wantSteps_ || holdDirection_; }
  void drop();
  void forget();
  bool learn();
  void learnLoop();
  void holdLoop();
  void limitLoop();
  void handleReport(int level);

  static const uint32_t KEEPALIVE_MS = 700;   // hold ends when keep-alives stop
  static const uint32_t STEP_MS = 150;        // pace while holding
  static const uint32_t REPLY_MS = 1500;      // the amp must report a change within this time
  static const uint32_t STOP_REPLY_MS = 300;  // and answer Volume Stop within this time
  static const uint32_t VERIFY_MS = 2000;     // ask again if the last report is older
  static const uint32_t WANT_MS = 3000;       // a change that had to wait longer is dropped
  static const int MAX_HOLD_UP_STEPS = 30;    // one hold can't raise the volume further than this

  Azur851A& amp_;
  const int limit_;

  // The change that was sent and is not confirmed yet
  bool inFlight_ = false;
  int sent_ = 0;
  int from_ = 0;                  // the level before it, -1 = unknown
  bool elsewhere_ = false;        // meanwhile the volume was also changed by someone else
  uint32_t sentMs_ = 0;

  // Changes waiting to be sent: a level, if the volume is still was_, or a number of steps
  bool wantSet_ = false;
  int want_ = 0;
  int was_ = 0;
  int wantSteps_ = 0;
  uint32_t wantMs_ = 0;

  int holdDirection_ = 0;         // 0 = no hold
  int holdId_ = 0;
  int holdSteps_ = 0;
  uint32_t keepAliveMs_ = 0;
  uint32_t stepMs_ = 0;

  // Finding out the level
  enum Learn { LEARN_NO, LEARN_STOP, LEARN_NUDGE, LEARN_NUDGE_STOP } learn_ = LEARN_NO;
  uint32_t learnMs_ = 0;
  uint32_t learnReports_ = 0, learnPongs_ = 0;
  uint32_t pongMs_ = 0;           // when the second question was answered, 0 = not yet
  bool relearn_ = false;          // find out the level as soon as there is room in the queue
  uint8_t stopMisses_ = 0;        // times Volume Stop wasn't answered, in a row

  uint32_t seenReports_ = 0;
  uint32_t levelMs_ = 0;          // last report
  uint32_t limitMs_ = 0;
  bool wasLost_ = false;
};
