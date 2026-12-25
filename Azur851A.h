#pragma once
#include <Arduino.h>

// Driver for the Cambridge Audio Azur 851A RS232 Serial Control Protocol V1.0.
// Frames are ASCII: '#' <group> ',' <number:2 digits> ',' <data> CR
// Link settings: 9600 baud, 8N1, no handshake.
//
// The protocol has no status queries: the amp pushes Group 4 updates whenever
// something changes (front panel, IR remote or a serial command), so every
// State field starts as UNKNOWN (-1) until the amp reports it.
class Azur851A {
public:
  static const int UNKNOWN = -1;

  struct State {
    int8_t power = UNKNOWN;        // 0 standby, 1 on
    int8_t mute = UNKNOWN;         // 0 off, 1 on
    int8_t volume = UNKNOWN;       // 0..96
    int8_t volumeRamp = 0;         // 1 increasing, -1 decreasing, 0 stopped
    bool volumeFresh = false;      // volume is current: false until reported, and while ramping
    uint32_t volumeReports = 0;    // counts the levels reported by the amp ...
    int8_t recentLevels[16];       // ... and holds the last ones, level n at [n % 16]
    int8_t balance = UNKNOWN;      // 0..16, 8 = centre
    int8_t bass = UNKNOWN;         // 0..30, 15 = flat
    int8_t treble = UNKNOWN;       // 0..30, 15 = flat
    int8_t input = UNKNOWN;        // 1..7
    int8_t inputBalanced = UNKNOWN;// 1 if input 1/2 is on its balanced (XLR) socket
    int8_t tapeMonitor = UNKNOWN;  // 0 off, 1 on
    int8_t lcd = UNKNOWN;          // 0 off, 1 dim, 2 bright
    int8_t speakers = UNKNOWN;     // 0 A, 1 A+B, 2 B
    int8_t headphones = UNKNOWN;   // 0 out, 1 in
    int8_t abusInput = UNKNOWN;    // 1..7, 8 = tape monitor
    int8_t direct = UNKNOWN;       // 0 off, 1 on
    String softwareVersion;
    String protocolVersion;
    String inputNames[8];          // 1..7 + tape monitor
    int8_t lastError = 0;          // Group 5 code, 0 = none
    uint32_t lastErrorMs = 0;
    uint32_t lastRxMs = 0;         // 0 = nothing received yet
    bool noReply = false;          // the amp stopped answering
    uint32_t volumeMs = 0;         // the level is at most this old: the message may have waited to be read
    uint32_t stopReports = 0;      // counts the levels reported with "volume stopped"
    uint32_t idleStops = 0;        // the same, only when the volume was not moving
    uint32_t pongs = 0;            // counts the replies to ping()
  };

  typedef void (*LogHandler)(bool tx, const char* line);
  typedef void (*InputNameHandler)(int input, const String& name);
  typedef void (*InputHandler)(int input, bool balanced);

  void begin(HardwareSerial& port, int rxPin, int txPin);
  void loop();

  State& state() { return state_; }
  void onLog(LogHandler h) { logHandler_ = h; }
  void onInputName(InputNameHandler h) { nameHandler_ = h; }
  void onInput(InputHandler h) { inputHandler_ = h; }  // called for every reported input

  // All commands return false when the queue is full and the command was refused.

  // Group 1: control commands
  bool selectInput(int input, bool balanced = false); // 1..7, balanced only for 1 & 2
  bool inputUp();
  bool inputDown();
  bool setTapeMonitor(bool on);
  bool setPower(bool on);
  // As a command, 0 mutes and 1 unmutes. The amp reports it the other way round.
  static constexpr char MUTE_ON = '0', MUTE_OFF = '1';
  bool setMute(bool on);
  bool muting() const {              // a command to mute is still waiting to be sent
    const char mute[] = { '#', '1', ',', '1', '2', ',', MUTE_ON, '\0' };
    for (uint8_t i = 0; i < txCount_; i++) if (txQueue_[(txHead_ + i) % TX_QUEUE_LEN] == mute) return true;
    return false;
  }
  bool setVolume(int level);         // 0..96
  // There is no volumeUp(): the amp would keep raising the volume until it gets
  // Volume Stop. See VolumeControl, which also enforces the volume limit.
  bool volumeDown();                 // ramps until volumeStop()
  bool volumeStop();
  void stopNow();                    // Volume Stop straight to the port, before a restart
  bool setBalance(int level);        // 0..16, 8 = centre
  bool balanceLeft();
  bool balanceRight();
  bool setLcdBrightness(int level);  // 0 off, 1 dim, 2 bright
  bool setSpeakers(int selection);   // 0 A, 1 A+B, 2 B
  bool setBass(int level);           // 0..30, 15 = flat
  bool setTreble(int level);         // 0..30, 15 = flat
  bool setDirect(bool on);

  // Group 2: setup commands
  bool requestVersions();
  bool pinging() const {             // a ping() is still waiting to be sent
    for (uint8_t i = 0; i < txCount_; i++) if (txQuiet_[(txHead_ + i) % TX_QUEUE_LEN]) return true;
    return false;
  }
  bool ping();                       // always answered if the amp is there; stays out of the log
  static bool validInputName(const String& name);   // 1-8 plain characters
  bool setInputName(int input, const String& name); // 1..8, name must be valid

  // Volume commands that depend on the current level must not wait in the queue, because
  // the level can change meanwhile. These send right now, or return false if that is not
  // possible at this instant (try again in the next loop, with the level of that moment).
  bool setVolumeNow(int level);
  bool volumeStopNow();
  bool nudgeDownNow();               // Volume Down and Volume Stop, inseparable

  // Queues a complete frame such as "#1,20,2" unchecked.
  bool sendRaw(const String& line);

  static const char* errorText(int code);

private:
  static const uint8_t TX_QUEUE_LEN = 16;
  static const uint32_t TX_GAP_MS = 40;
  static const uint32_t REPLY_MS = 1500;
  static const uint32_t HEARTBEAT_MS = 5000;
  static const size_t RX_BUF_LEN = 32;

  bool send(uint8_t group, uint8_t number, const char* data = "", bool coalesce = false);
  bool enqueue(const String& line, bool quiet = false);
  bool readyNow();
  void transmit(const char* line, bool quiet);
  void handleLine(const char* line);
  // These return false for anything the amp wouldn't say.
  bool handleSetupReply(int number, const char* data);
  bool handleUpdate(int number, const char* data);
  bool handleVolume(const char* data);
  void checkLink();
  void heardFromAmp();

  HardwareSerial* port_ = nullptr;
  State state_;
  LogHandler logHandler_ = nullptr;
  InputNameHandler nameHandler_ = nullptr;
  InputHandler inputHandler_ = nullptr;

  char rxBuf_[RX_BUF_LEN];
  size_t rxLen_ = 0;
  uint32_t rxMs_ = 0;                // last character received
  uint32_t emptyMs_ = 0;             // last time that there was nothing left to read, not even half a message

  String txQueue_[TX_QUEUE_LEN];
  bool txQuiet_[TX_QUEUE_LEN];       // keep it out of the log
  uint8_t txHead_ = 0;
  uint8_t txCount_ = 0;
  uint32_t lastTxMs_ = 0;
  bool reserved_ = false;            // the next turn is for setVolumeNow() or volumeStopNow()

  enum Link { LINK_IDLE, LINK_WAITING, LINK_PINGED } link_ = LINK_IDLE;
  uint32_t linkMs_ = 0;              // when the unanswered frame was sent
  uint8_t pings_ = 0;                // unanswered in a row
  uint8_t quietPongs_ = 0;           // replies to ping() still to come
};
