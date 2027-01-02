// Desk Buddy - face, sleep, temperature, clock, phone control, sounds,
// two buttons, a focus timer and an alarm
// Needs no extra libraries. Board: "ESP32 Dev Module"
//
// OLED VCC -> 3V3    OLED SCL -> GPIO 22
// OLED GND -> GND    OLED SDA -> GPIO 21
// PIR VCC -> 5V      PIR OUT -> GPIO 19      PIR GND -> GND
// DHT11 VCC -> 3V3   DHT11 DATA -> GPIO 18   DHT11 GND -> GND
// Buzzer + -> 220 ohm resistor -> GPIO 25    Buzzer - -> GND  (passive buzzer)
// Blue button -> GPIO 26 and GND             Red button -> GPIO 27 and GND

#include <Wire.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <Ticker.h>
#include <time.h>
#include "font.h"
#include "web_page.h"
#include "wifi_settings.h"

const int SDA_PIN = 21;
const int SCL_PIN = 22;
const int PIR_PIN = 19;
const int DHT_PIN = 18;
const int BUZZER_PIN = 25;
const int PAT_PIN = 26;    // blue button
const int TIMER_PIN = 27;  // red button

// Falls asleep after this long without movement (in seconds)
const unsigned long SLEEP_AFTER_SECONDS = 300;

// Sweats at or above HOT_AT, shivers at or below COLD_AT (in Celsius)
const float HOT_AT = 36;
const float COLD_AT = 17;

// South African time (UTC+2). At night it looks sleepy and dozes off sooner.
const char *TIME_ZONE = "SAST-2";
const int NIGHT_STARTS = 22;
const int NIGHT_ENDS = 6;
const unsigned long NIGHT_SLEEP_AFTER_SECONDS = 60;

// An alarm nobody answers stops by itself after this long
const unsigned long ALARM_GIVES_UP_MINUTES = 10;

// Change these to give your buddy a different look
const int EYE_SIZE = 26;
const int EYE_GAP = 22;
const int EYE_ROUNDNESS = 8;
const int EYE_HEIGHT_ON_SCREEN = 18;  // middle of the eyes, leaves room for the mouth
const int MOUTH_BELOW_EYES = 30;

const int W = 128, H = 64;
uint8_t frame[W * H / 8];
uint8_t oledAddress = 0;

// ---------- Screen ----------

bool deviceAt(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

void sendCommands(const uint8_t *commands, size_t count) {
  Wire.beginTransmission(oledAddress);
  Wire.write((uint8_t)0x00);
  Wire.write(commands, count);
  Wire.endTransmission();
}

bool startScreen() {
  if (deviceAt(0x3C)) oledAddress = 0x3C;
  else if (deviceAt(0x3D)) oledAddress = 0x3D;
  else return false;

  const uint8_t setup[] = {
    0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, 0x8D, 0x14,
    0x20, 0x00, 0xA1, 0xC8, 0xDA, 0x12, 0x81, 0x8F, 0xD9, 0xF1,
    0xDB, 0x40, 0xA4, 0xA6, 0x2E
  };
  sendCommands(setup, sizeof(setup));
  memset(frame, 0, sizeof(frame));
  showFrame();
  const uint8_t on[] = { 0xAF };
  sendCommands(on, sizeof(on));
  return true;
}

void showFrame() {
  const uint8_t area[] = { 0x21, 0, 127, 0x22, 0, 7 };
  sendCommands(area, sizeof(area));
  for (size_t i = 0; i < sizeof(frame); i += 64) {
    Wire.beginTransmission(oledAddress);
    Wire.write((uint8_t)0x40);
    Wire.write(frame + i, 64);
    Wire.endTransmission();
  }
}

void setPixel(int x, int y, bool on) {
  if (x < 0 || x >= W || y < 0 || y >= H) return;
  uint8_t bit = 1 << (y & 7);
  if (on) frame[x + (y / 8) * W] |= bit;
  else frame[x + (y / 8) * W] &= ~bit;
}

void fillRoundRect(int x, int y, int w, int h, int r) {
  r = min(r, min(w, h) / 2);
  for (int py = 0; py < h; py++) {
    for (int px = 0; px < w; px++) {
      int dx = max(max(r - px, px - (w - 1 - r)), 0);
      int dy = max(max(r - py, py - (h - 1 - r)), 0);
      if (dx * dx + dy * dy <= r * r) setPixel(x + px, y + py, true);
    }
  }
}

void clearCircle(int cx, int cy, int r) {
  for (int y = -r; y <= r; y++)
    for (int x = -r; x <= r; x++)
      if (x * x + y * y <= r * r) setPixel(cx + x, cy + y, false);
}

void setBrightness(uint8_t level) {
  const uint8_t command[] = { 0x81, level };
  sendCommands(command, sizeof(command));
}

void drawZ(int x, int y, int size) {
  for (int i = 0; i < size; i++) {
    setPixel(x + i, y, true);
    setPixel(x + i, y + size - 1, true);
    setPixel(x + size - 1 - i, y + i, true);
  }
}

// Numbers are drawn like a digital clock: top, top-right, bottom-right,
// bottom, bottom-left, top-left, middle
const uint8_t SEGMENTS[] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F };
const uint8_t LETTER_C = 0x39;

void drawSegments(int x, int y, int w, int h, uint8_t s) {
  const int t = 3;
  int half = h / 2;
  if (s & 0x01) fillRoundRect(x, y, w, t, 1);
  if (s & 0x02) fillRoundRect(x + w - t, y, t, half + 1, 1);
  if (s & 0x04) fillRoundRect(x + w - t, y + half, t, h - half, 1);
  if (s & 0x08) fillRoundRect(x, y + h - t, w, t, 1);
  if (s & 0x10) fillRoundRect(x, y + half, t, h - half, 1);
  if (s & 0x20) fillRoundRect(x, y, t, half + 1, 1);
  if (s & 0x40) fillRoundRect(x, y + half - 1, w, t, 1);
}

void drawNumber(int x, int y, int value) {
  value = constrain(value, 0, 99);
  if (value >= 10) drawSegments(x, y, 15, 30, SEGMENTS[value / 10]);
  drawSegments(x + 19, y, 15, 30, SEGMENTS[value % 10]);
}

void drawDrop(int x, int y) {
  fillRoundRect(x - 3, y, 7, 7, 3);
  for (int i = 0; i < 5; i++)
    for (int dx = -(4 - i) / 2; dx <= (4 - i) / 2; dx++) setPixel(x + dx, y - i, true);
}

void drawChar(int x, int y, char c, int scale) {
  if (c < 32 || c > 126) c = '?';
  for (int col = 0; col < 5; col++)
    for (int row = 0; row < 8; row++)
      if (FONT[c - 32][col] & (1 << row))
        for (int i = 0; i < scale * scale; i++)
          setPixel(x + col * scale + i % scale, y + row * scale + i / scale, true);
}

// ---------- Clock ----------

bool getDate(struct tm &t) {
  time_t now = time(nullptr);
  if (now < 1700000000) return false;  // not set from the internet yet
  localtime_r(&now, &t);
  return true;
}

bool getClock(int &hour, int &minute) {
  struct tm t;
  if (!getDate(t)) return false;
  hour = t.tm_hour;
  minute = t.tm_min;
  return true;
}

bool isNight() {
  int hour, minute;
  return getClock(hour, minute) && (hour >= NIGHT_STARTS || hour < NIGHT_ENDS);
}

void drawClock(int hour, int minute) {
  drawSegments(5, 10, 22, 44, SEGMENTS[hour / 10]);
  drawSegments(32, 10, 22, 44, SEGMENTS[hour % 10]);
  fillRoundRect(61, 22, 6, 6, 2);
  fillRoundRect(61, 36, 6, 6, 2);
  drawSegments(74, 10, 22, 44, SEGMENTS[minute / 10]);
  drawSegments(101, 10, 22, 44, SEGMENTS[minute % 10]);
}

// ---------- Sounds ----------

// Each tune is a list of notes: {pitch in Hz, length in milliseconds}.
// A pitch of 0 is a short silence. Change these to give your buddy a new voice.
struct Note { uint16_t pitch, length; };
const Note HELLO_SOUND[] = { {1319, 70}, {0, 30}, {1760, 70}, {0, 30}, {2349, 130} };
const Note HAPPY_SOUND[] = { {1047, 90}, {1319, 90}, {1568, 90}, {2093, 160}, {0, 40}, {1568, 90}, {2093, 240} };
const Note GRUMPY_SOUND[] = { {220, 130}, {0, 40}, {196, 130}, {0, 40}, {165, 320} };
const Note MESSAGE_SOUND[] = { {1760, 60}, {0, 50}, {2217, 90} };
const Note PAT_SOUND[] = { {1568, 60}, {1976, 60}, {2349, 110} };
const Note START_SOUND[] = { {1047, 80}, {1568, 130} };
const Note PAUSE_SOUND[] = { {1568, 80}, {1047, 130} };
const Note FOCUS_DONE_SOUND[] = { {1047, 110}, {1319, 110}, {1568, 110}, {2093, 200}, {0, 60}, {1760, 110}, {2093, 110}, {2637, 350} };
const Note BREAK_DONE_SOUND[] = { {2093, 120}, {0, 60}, {1568, 120}, {0, 60}, {2093, 120}, {0, 60}, {2637, 220} };
const Note ALARM_SOUND[] = { {2093, 110}, {0, 60}, {2093, 110}, {0, 60}, {2637, 220} };

Preferences settings;  // remembered when the power is off
bool muted = false;

// Notes play in the background, so the eyes keep moving
template <size_t COUNT> void playAlways(const Note (&tune)[COUNT]) {
  noTone(BUZZER_PIN);  // stop the previous tune
  for (const Note &note : tune) tone(BUZZER_PIN, note.pitch, note.length);
}

// For things you asked for, such as the timer: plays at night too
template <size_t COUNT> void playUnlessMuted(const Note (&tune)[COUNT]) {
  if (!muted) playAlways(tune);
}

template <size_t COUNT> void play(const Note (&tune)[COUNT]) {
  if (!isNight()) playUnlessMuted(tune);
}

void setMuted(bool on) {
  muted = on;
  settings.putBool("muted", on);
  if (on) noTone(BUZZER_PIN);
  else play(MESSAGE_SOUND);
}

// ---------- Messages ----------

String message = "";
unsigned long messageStart = 0;

void showMessage(const String &text) {
  message = "";
  for (size_t i = 0; i < text.length() && message.length() < 80; i++) {
    uint8_t c = text[i];
    if (c >= 32 && c <= 126) message += (char)c;
    else if (c >= 0xC0) message += '?';  // emoji and accents aren't in the font
  }
  message.trim();
  messageStart = millis();
}

// Returns false when there is nothing left to show
bool drawMessage(unsigned long now) {
  if (message.length() == 0) return false;
  const int step = 18;  // letters are three times normal size
  int width = message.length() * step - 3;
  long elapsed = now - messageStart;
  int x = (W - width) / 2;
  if (width <= W) {
    if (elapsed > 8000) message = "";
  } else {
    // Scroll across twice
    int distance = W + width;
    long moved = elapsed / 12;
    if (moved >= 2L * distance) message = "";
    x = W - moved % distance;
  }
  for (size_t i = 0; i < message.length(); i++) {
    int cx = x + (int)i * step;
    if (cx > -step && cx < W) drawChar(cx, 20, message[i], 3);
  }
  return message.length() > 0;
}

// ---------- Temperature sensor (DHT11) ----------

float temperature = 0;
int humidity = 0;
bool haveReading = false;
int failedReads = 0;
unsigned long nextRead = 2000;

// How long the pin stays at a level in microseconds, or -1 if it gets stuck
int pulseTime(int level) {
  unsigned long start = micros();
  while (digitalRead(DHT_PIN) == level)
    if (micros() - start > 120) return -1;
  return micros() - start;
}

bool readDHT(uint8_t data[5]) {
  memset(data, 0, 5);
  pinMode(DHT_PIN, OUTPUT);
  digitalWrite(DHT_PIN, LOW);
  delay(20);
  noInterrupts();
  pinMode(DHT_PIN, INPUT_PULLUP);
  bool ok = pulseTime(HIGH) >= 0 && pulseTime(LOW) >= 0 && pulseTime(HIGH) >= 0;
  for (int i = 0; ok && i < 40; i++) {
    int low = pulseTime(LOW);
    int high = pulseTime(HIGH);
    if (low < 0 || high < 0) ok = false;
    else data[i / 8] = (data[i / 8] << 1) | (high > 45);
  }
  interrupts();
  return ok && (data[0] || data[4]) && (uint8_t)(data[0] + data[1] + data[2] + data[3]) == data[4];
}

void updateTemperature(unsigned long now) {
  if (now < nextRead) return;
  nextRead = now + 5000;
  uint8_t data[5];
  if (readDHT(data)) {
    humidity = data[0];
    temperature = data[2] + (data[3] & 0x7F) / 10.0;
    if (data[3] & 0x80) temperature = -temperature;
    haveReading = true;
    failedReads = 0;
    Serial.printf("Temperature %.1f C, humidity %d%%\n", temperature, humidity);
  } else if (++failedReads == 3) {
    haveReading = false;
    Serial.println("No DHT11 reading - check its 3 wires.");
  }
}

void drawInfo() {
  drawNumber(2, 17, (int)round(temperature));
  fillRoundRect(39, 17, 6, 6, 2);  // degree sign
  setPixel(41, 19, false); setPixel(42, 19, false);
  setPixel(41, 20, false); setPixel(42, 20, false);
  drawSegments(47, 17, 12, 30, LETTER_C);
  drawNumber(71, 17, humidity);
  fillRoundRect(109, 17, 6, 6, 2);  // percent sign
  fillRoundRect(120, 41, 6, 6, 2);
  for (int i = 0; i < 30; i++)
    for (int thick = 0; thick < 2; thick++) setPixel(124 - i / 2 + thick, 17 + i, true);
}

// ---------- Eyes ----------

float lookX = 0, lookY = 0;
float targetX = 0, targetY = 0;
unsigned long nextLook = 1500, nextBlink = 2500, blinkStart = 0;
unsigned long nextHappy = 8000, happyUntil = 0;
bool blinking = false;
const unsigned long BLINK_MS = 220;
bool asleep = false, lastMotion = false;
unsigned long lastMotionTime = 0;
unsigned long napUntil = 0;  // ignores movement until then
unsigned long delightedUntil = 0;  // after a pat or a finished focus session
unsigned long nextInfo = 15000, infoUntil = 0;
float eyelids = 1.0;  // 0 = closed, 1 = open

const int AUTOMATIC = 0, HAPPY = 1, SLEEPY = 2, GRUMPY = 3, IN_LOVE = 4, NAP = 5;
int mood = AUTOMATIC;

void wakeUp(unsigned long now) {
  lastMotionTime = now;
  if (!asleep) return;
  asleep = false;
  setBrightness(0x8F);
  // Look straight at you and smile
  targetX = targetY = 0;
  happyUntil = now + 2500;
  nextLook = nextBlink = now + 2800;
  nextHappy = now + 12000;
  Serial.println("Hello!");
}

void fallAsleep() {
  asleep = true;
  setBrightness(0x01);
  targetX = 0;
  targetY = 11;
  Serial.println("Zzz...");
}

void updateSleep(unsigned long now) {
  bool motion = digitalRead(PIR_PIN) == HIGH;
  if (motion != lastMotion) {
    Serial.println(motion ? "Movement" : "Still");
    lastMotion = motion;
  }
  if (motion) lastMotionTime = now;

  unsigned long sleepAfter = isNight() ? NIGHT_SLEEP_AFTER_SECONDS : SLEEP_AFTER_SECONDS;
  if (asleep && motion && now >= napUntil) {
    wakeUp(now);
    play(HELLO_SOUND);
  }
  else if (!asleep && now - lastMotionTime > sleepAfter * 1000) fallAsleep();
  if (asleep) eyelids = max(0.0f, eyelids - 0.03f);
  else eyelids = min(1.0f, eyelids + 0.12f);
}

// ---------- Focus timer ----------

const int TIMER_OFF = 0, FOCUS = 1, BREAK = 2;
int timerPhase = TIMER_OFF;
bool timerPaused = false;
unsigned long countingSince = 0, timerLeft = 0;  // milliseconds left since countingSince
int focusMinutes = 25, breakMinutes = 5;
int sessionsDone = 0, sessionsDay = -1;

unsigned long timeLeft() {
  if (timerPhase == TIMER_OFF) return 0;
  if (timerPaused) return timerLeft;
  unsigned long passed = millis() - countingSince;
  return passed >= timerLeft ? 0 : timerLeft - passed;
}

void startPhase(int phase) {
  timerPhase = phase;
  timerPaused = false;
  countingSince = millis();
  timerLeft = (phase == FOCUS ? focusMinutes : breakMinutes) * 60000UL;
  infoUntil = 0;
}

// Starts the timer, or pauses and continues it
void tapTimer() {
  unsigned long now = millis();
  bool napping = asleep && timerPhase != TIMER_OFF && !timerPaused;
  napUntil = 0;
  message = "";
  wakeUp(now);
  happyUntil = now;
  if (napping) return;  // it was still counting, so only wake up
  if (timerPhase == TIMER_OFF) {
    startPhase(FOCUS);
  } else if (timerPaused) {
    countingSince = now;
    timerPaused = false;
  } else {
    timerLeft = timeLeft();
    timerPaused = true;
  }
  if (timerPaused) playUnlessMuted(PAUSE_SOUND);
  else playUnlessMuted(START_SOUND);
}

void cancelTimer() {
  if (timerPhase == TIMER_OFF) return;
  timerPhase = TIMER_OFF;
  timerPaused = false;
  playUnlessMuted(PAUSE_SOUND);
}

int sessionsToday() {
  struct tm t;
  if (getDate(t) && t.tm_yday != sessionsDay) {
    if (sessionsDay >= 0) sessionsDone = 0;
    sessionsDay = t.tm_yday;
  }
  return sessionsDone;
}

void updateTimer(unsigned long now) {
  if (timerPhase == TIMER_OFF || timerPaused) return;
  if (!asleep) lastMotionTime = now;  // sitting still is fine while you focus
  if (timeLeft() > 0) return;
  napUntil = 0;
  wakeUp(now);
  if (timerPhase == FOCUS) {
    sessionsDone = sessionsToday() + 1;
    startPhase(BREAK);
    delightedUntil = now + 6000;
    playUnlessMuted(FOCUS_DONE_SOUND);
    Serial.println("Focus done, break time");
  } else {
    timerPhase = TIMER_OFF;
    showMessage("Break is over!");
    playUnlessMuted(BREAK_DONE_SOUND);
    Serial.println("Break done");
  }
}

void drawCountdown(int seconds) {
  int minutes = seconds / 60;
  bool wide = minutes >= 100;
  int scale = wide ? 3 : 4;
  int step = 6 * scale;
  int x = (W - (wide ? 6 : 5) * step + scale) / 2;
  int y = wide ? 34 : 30;
  if (wide) {
    drawChar(x, y, '0' + minutes / 100, scale);
    x += step;
  }
  drawChar(x, y, '0' + minutes / 10 % 10, scale);
  drawChar(x + step, y, '0' + minutes % 10, scale);
  drawChar(x + 2 * step, y, ':', scale);
  drawChar(x + 3 * step, y, '0' + seconds % 60 / 10, scale);
  drawChar(x + 4 * step, y, '0' + seconds % 10, scale);
}

// A small face above the countdown: determined when you focus, happy on a break
void drawTimerFace(int cx, bool resting, bool eyesShut) {
  for (int side = -1; side <= 1; side += 2) {
    int ex = cx + side * 24;
    if (eyesShut) {
      fillRoundRect(ex - 10, 13, 20, 3, 1);
      continue;
    }
    fillRoundRect(ex - 10, 3, 20, 19, 6);
    if (resting) {
      clearCircle(ex, 24, 13);
    } else {
      // Slanted eyelids
      for (int i = 0; i < 20; i++) {
        int cut = 3 + (side < 0 ? i : 19 - i) * 6 / 20;
        for (int y = 0; y < cut; y++) setPixel(ex - 10 + i, 3 + y, false);
      }
    }
  }
  if (resting) {
    for (int x = -7; x <= 7; x++) fillRoundRect(cx + x - 1, 20 - x * x / 12, 3, 3, 1);
  } else {
    fillRoundRect(cx - 6, 20, 13, 3, 1);
  }
}

// ---------- Alarm ----------

const int ALARM_WAITING = 0, ALARM_RINGING = 1, ALARM_SNOOZING = 2;
int alarmState = ALARM_WAITING;
bool alarmOn = false;
int alarmTime = 6 * 60 + 30;  // minutes after midnight
int alarmDays = 127;          // one bit for each day, starting with Sunday
int snoozeMinutes = 5;
int alarmChecked = -1;  // the last minute looked at, so it rings once
unsigned long ringStart = 0, nextRing = 0, snoozeStart = 0;

void startRinging(unsigned long now) {
  alarmState = ALARM_RINGING;
  ringStart = nextRing = now;
  napUntil = 0;
  wakeUp(now);
  Serial.println("Alarm!");
}

void snoozeAlarm() {
  if (alarmState != ALARM_RINGING) return;
  alarmState = ALARM_SNOOZING;
  snoozeStart = millis();
  noTone(BUZZER_PIN);
  showMessage("Snooze");
}

void stopAlarm() {
  if (alarmState == ALARM_WAITING) return;
  alarmState = ALARM_WAITING;
  noTone(BUZZER_PIN);
  Serial.println("Alarm stopped");
}

void updateAlarm(unsigned long now) {
  struct tm t;
  if (getDate(t)) {
    int minute = t.tm_hour * 60 + t.tm_min;
    if (minute != alarmChecked) {
      alarmChecked = minute;
      if (alarmOn && minute == alarmTime && (alarmDays >> t.tm_wday & 1)) startRinging(now);
    }
  }
  if (alarmState == ALARM_SNOOZING && now - snoozeStart >= snoozeMinutes * 60000UL) startRinging(now);
  if (alarmState != ALARM_RINGING) return;
  lastMotionTime = now;
  if (now - ringStart >= ALARM_GIVES_UP_MINUTES * 60000UL) {
    stopAlarm();
  } else if ((long)(now - nextRing) >= 0) {
    nextRing = now + 1500;
    playAlways(ALARM_SOUND);  // an alarm you set rings even when muted
  }
}

// ---------- Buttons ----------

struct Button {
  uint8_t pin;
  uint8_t changed;
  bool down, held;
  uint16_t heldFor;
  volatile bool tapped, longPressed;

  // Runs every 5 milliseconds, so quick taps aren't missed
  void check() {
    bool pressed = digitalRead(pin) == LOW;
    if (pressed != down) {
      if (++changed < 4) return;  // ignore the contacts bouncing
      down = pressed;
      if (down) {
        held = false;
        heldFor = 0;
      } else if (!held) {
        tapped = true;
      }
    } else if (down && !held && (heldFor += 5) >= 1000) {
      held = true;
      longPressed = true;
    }
    changed = 0;
  }
};

Button patButton = { PAT_PIN };
Button timerButton = { TIMER_PIN };
Ticker buttonTicker;

void checkButtons() {
  patButton.check();
  timerButton.check();
}

void updateButtons(unsigned long now) {
  bool patTap = patButton.tapped, patHold = patButton.longPressed;
  bool timerTap = timerButton.tapped, timerHold = timerButton.longPressed;
  if (patTap) patButton.tapped = false;
  if (patHold) patButton.longPressed = false;
  if (timerTap) timerButton.tapped = false;
  if (timerHold) timerButton.longPressed = false;
  if (patTap) Serial.println("Blue tap");
  if (patHold) Serial.println("Blue hold");
  if (timerTap) Serial.println("Red tap");
  if (timerHold) Serial.println("Red hold");

  if (alarmState == ALARM_RINGING) {
    if (timerTap || timerHold) stopAlarm();
    else if (patTap || patHold) snoozeAlarm();
    return;
  }
  if (patTap || patHold) {
    bool wasAsleep = asleep;
    napUntil = 0;
    message = "";
    wakeUp(now);
    lastMotionTime = now;
    if (patHold) {
      infoUntil = now + 8000;
      nextInfo = now + 30000;
    } else if (wasAsleep) {
      play(HELLO_SOUND);
    } else {
      infoUntil = 0;
      delightedUntil = now + 2500;
      targetX = targetY = 0;
      play(PAT_SOUND);
    }
  }
  if (timerTap) tapTimer();
  if (timerHold) {
    cancelTimer();
    stopAlarm();  // also ends a snooze
  }
}

// ---------- Drawing the face ----------

void drawHeart(int cx, int cy, int height) {
  float rx = EYE_SIZE / 2.3, ry = height / 2.3;
  for (int y = -height / 2 - 2; y <= height / 2 + 2; y++)
    for (int x = -EYE_SIZE / 2 - 2; x <= EYE_SIZE / 2 + 2; x++) {
      float a = x / rx, b = -y / ry + 0.1;
      float c = a * a + b * b - 1;
      if (c * c * c - a * a * b * b * b <= 0) setPixel(cx + x, cy + y, true);
    }
}

// Lowers the top eyelid: flat when sleepy, slanted towards the nose when grumpy
void lowerEyelid(int cx, int cy, int height, bool leftEye, bool slanted) {
  for (int i = 0; i < EYE_SIZE; i++) {
    int cut = height / 2;
    if (slanted) cut = (leftEye ? i : EYE_SIZE - 1 - i) * height / 2 / EYE_SIZE;
    for (int y = 0; y < cut; y++) setPixel(cx - EYE_SIZE / 2 + i, cy - height / 2 + y, false);
  }
}

void drawEye(int cx, int cy, int height, bool happy) {
  fillRoundRect(cx - EYE_SIZE / 2, cy - height / 2, EYE_SIZE, height, EYE_ROUNDNESS);
  // A bite out of the bottom turns the eye into a happy curve
  if (happy) clearCircle(cx, cy + EYE_SIZE / 2 + 4, EYE_SIZE / 2 + 5);
}

// Thick curved line: a positive depth smiles, a negative one frowns
void drawCurve(int cx, int cy, int halfWidth, int depth) {
  for (int x = -halfWidth; x <= halfWidth; x++) {
    int y = depth / 2 - depth * x * x / (halfWidth * halfWidth);
    fillRoundRect(cx + x - 2, cy + y - 2, 5, 5, 2);
  }
}

// Open, laughing mouth: flat on top and round below
void drawGrin(int cx, int cy) {
  const int r = 13;
  for (int y = 0; y <= r; y++)
    for (int x = -r; x <= r; x++)
      if (x * x + y * y <= r * r) setPixel(cx + x, cy - 5 + y, true);
}

void updateEyes() {
  unsigned long now = millis();
  updateSleep(now);

  if (!asleep && now >= nextLook) {
    bool lookAhead = random(3) == 0;
    targetX = lookAhead ? 0 : random(-16, 17);
    targetY = lookAhead ? 0 : random(-5, 6);
    nextLook = now + random(900, 3500);
  }
  lookX += (targetX - lookX) * 0.3;
  lookY += (targetY - lookY) * 0.3;

  if (!asleep && now >= nextHappy) {
    happyUntil = now + 1800;
    nextHappy = now + random(9000, 18000);
  }
  bool happy = !asleep && (now < delightedUntil || mood == HAPPY || (mood == AUTOMATIC && now < happyUntil));
  bool sleepy = !asleep && !happy && (mood == SLEEPY || (mood == AUTOMATIC && isNight()));

  if (!asleep && !blinking && now >= nextBlink) {
    blinking = true;
    blinkStart = now;
  }
  float open = 1.0;
  if (blinking) {
    float t = (now - blinkStart) / (float)BLINK_MS;
    if (t >= 1.0) {
      blinking = false;
      // Sometimes blink twice in a row
      nextBlink = now + (random(5) == 0 ? 120 : random(2000, 6000));
    } else {
      open = fabs(1.0 - 2.0 * t);
    }
  }

  bool hot = haveReading && !asleep && temperature >= HOT_AT;
  bool cold = haveReading && !asleep && temperature <= COLD_AT;

  memset(frame, 0, sizeof(frame));
  if (alarmState == ALARM_RINGING) {
    int hour, minute;
    if (getClock(hour, minute)) drawClock(hour, minute);
    if (now / 500 % 2)
      for (uint8_t &pixels : frame) pixels = ~pixels;  // flash
    showFrame();
    return;
  }
  if (!asleep && drawMessage(now)) {
    showFrame();
    return;
  }

  // Every 30 seconds, show the time and then the temperature, 4 seconds each
  if (now >= nextInfo && timerPhase == TIMER_OFF) {
    infoUntil = now + 8000;
    nextInfo = now + 30000;
  }
  if (!asleep && now < infoUntil) {
    int hour, minute;
    bool clockTurn = infoUntil - now > 4000;
    if (clockTurn && getClock(hour, minute)) {
      drawClock(hour, minute);
      showFrame();
      return;
    }
    if (!clockTurn && haveReading) {
      drawInfo();
      showFrame();
      return;
    }
  }

  if (timerPhase != TIMER_OFF && !asleep && now >= delightedUntil) {
    drawTimerFace(W / 2 + (int)(lookX / 2), timerPhase == BREAK, timerPaused || open < 0.4);
    // The time flashes while the timer is paused
    if (!timerPaused || now / 600 % 2) drawCountdown((timeLeft() + 999) / 1000);
    showFrame();
    return;
  }

  int height = max(4, (int)(EYE_SIZE * open * eyelids));
  int cx = W / 2 + (int)lookX;
  int cy = EYE_HEIGHT_ON_SCREEN + (int)lookY;
  if (hot) cx = min(cx, W / 2 + 6);           // leave room for the sweat
  if (cold) cx += (now / 50) % 2 ? 2 : -2;  // shiver
  int offset = (EYE_SIZE + EYE_GAP) / 2;

  if (mood == IN_LOVE && !asleep) {
    drawHeart(cx - offset, cy, height);
    drawHeart(cx + offset, cy, height);
  } else {
    drawEye(cx - offset, cy, height, happy);
    drawEye(cx + offset, cy, height, happy);
    bool grumpy = mood == GRUMPY && !asleep && !happy;
    if (sleepy || grumpy) {
      lowerEyelid(cx - offset, cy, height, true, grumpy);
      lowerEyelid(cx + offset, cy, height, false, grumpy);
    }
  }

  int mouthY = cy + MOUTH_BELOW_EYES;
  if (asleep) fillRoundRect(cx - 3, mouthY - 3, 7, 7, 3);  // little snoring mouth
  else if (happy) drawGrin(cx, mouthY);
  else if (mood == GRUMPY) drawCurve(cx, mouthY, 12, -7);
  else if (sleepy) drawCurve(cx, mouthY, 8, 3);
  else drawCurve(cx, mouthY, 14, 8);

  if (hot) drawDrop(121, 8 + (now / 40) % 60);
  if (asleep && eyelids == 0.0f) {
    int count = (now / 700) % 4;
    if (count > 0) drawZ(84, 19, 6);
    if (count > 1) drawZ(95, 9, 8);
    if (count > 2) drawZ(108, 0, 10);
  }
  showFrame();
}

// ---------- Wi-Fi and phone control ----------

WebServer server(80);
bool wifiReady = false;

void handleStatus() {
  int hour, minute;
  char clock[8] = "", weather[48];
  if (getClock(hour, minute)) snprintf(clock, sizeof(clock), "%02d:%02d", hour, minute);
  if (haveReading) snprintf(weather, sizeof(weather), "\"temp\":%.1f,\"humidity\":%d", temperature, humidity);
  else snprintf(weather, sizeof(weather), "\"temp\":null,\"humidity\":null");
  char reply[420];
  snprintf(reply, sizeof(reply), "{\"time\":\"%s\",\"asleep\":%s,\"mood\":%d,\"muted\":%s,%s,"
           "\"timer\":{\"phase\":%d,\"paused\":%s,\"left\":%lu,\"focus\":%d,\"rest\":%d,\"done\":%d},"
           "\"alarm\":{\"state\":%d,\"on\":%s,\"time\":\"%02d:%02d\",\"days\":%d,\"snooze\":%d}}",
           clock, asleep ? "true" : "false", mood, muted ? "true" : "false", weather,
           timerPhase, timerPaused ? "true" : "false", (timeLeft() + 999) / 1000, focusMinutes, breakMinutes, sessionsToday(),
           alarmState, alarmOn ? "true" : "false", alarmTime / 60, alarmTime % 60, alarmDays, snoozeMinutes);
  server.send(200, "application/json", reply);
}

void handleMood() {
  String value = server.arg("m");
  if (value.length() != 1 || value[0] < '0' || value[0] > '5') {
    server.send(400, "text/plain", "Unknown mood");
    return;
  }
  unsigned long now = millis();
  int choice = value[0] - '0';
  message = "";
  infoUntil = 0;
  if (choice == NAP) {
    napUntil = now + 10000;  // time for you to stop moving
    if (!asleep) fallAsleep();
  } else {
    mood = choice;
    napUntil = 0;
    wakeUp(now);
    if (mood == HAPPY) play(HAPPY_SOUND);
    if (mood == GRUMPY) play(GRUMPY_SOUND);
  }
  server.send(200, "text/plain", "OK");
}

void handleMessage() {
  String text = server.arg("text");
  if (text.length() == 0 || text.length() > 400) {
    server.send(400, "text/plain", "Message is empty or too long");
    return;
  }
  napUntil = 0;
  wakeUp(millis());
  showMessage(text);
  play(MESSAGE_SOUND);
  server.send(200, "text/plain", "OK");
}

void handleMute() {
  String value = server.arg("on");
  if (value != "0" && value != "1") {
    server.send(400, "text/plain", "Use on=1 or on=0");
    return;
  }
  setMuted(value == "1");
  server.send(200, "text/plain", "OK");
}

// Reads a whole number from the phone page, and checks that it's allowed
bool getNumber(const char *name, int lowest, int highest, int &number) {
  String value = server.arg(name);
  if (value.length() == 0 || value.length() > 4) return false;
  for (char c : value)
    if (c < '0' || c > '9') return false;
  number = value.toInt();
  return number >= lowest && number <= highest;
}

void handleTimer() {
  String action = server.arg("do");
  if (action == "tap") tapTimer();
  else if (action == "cancel") cancelTimer();
  else {
    server.send(400, "text/plain", "Use do=tap or do=cancel");
    return;
  }
  server.send(200, "text/plain", "OK");
}

void handleTimerSettings() {
  int focus, rest;
  if (!getNumber("focus", 1, 180, focus) || !getNumber("rest", 1, 60, rest)) {
    server.send(400, "text/plain", "Focus must be 1-180 minutes and the break 1-60");
    return;
  }
  focusMinutes = focus;
  breakMinutes = rest;
  settings.putInt("focus", focus);
  settings.putInt("rest", rest);
  server.send(200, "text/plain", "OK");
}

void handleAlarm() {
  int on, minutes, days, snooze;
  if (!getNumber("on", 0, 1, on) || !getNumber("minutes", 0, 1439, minutes) ||
      !getNumber("days", 0, 127, days) || !getNumber("snooze", 1, 60, snooze)) {
    server.send(400, "text/plain", "Check the alarm settings");
    return;
  }
  stopAlarm();
  alarmOn = on;
  alarmTime = minutes;
  alarmDays = days;
  snoozeMinutes = snooze;
  settings.putBool("alarmOn", alarmOn);
  settings.putInt("alarmTime", alarmTime);
  settings.putInt("alarmDays", alarmDays);
  settings.putInt("snooze", snoozeMinutes);
  server.send(200, "text/plain", "OK");
}

void handleRing() {
  String action = server.arg("do");
  if (action == "snooze") snoozeAlarm();
  else if (action == "stop") stopAlarm();
  else {
    server.send(400, "text/plain", "Use do=snooze or do=stop");
    return;
  }
  server.send(200, "text/plain", "OK");
}

void startWifi() {
  if (String(WIFI_NAME) == "YOUR_WIFI_NAME") {
    Serial.println("Wi-Fi is off: fill in wifi_settings.h to turn it on.");
    return;
  }
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("deskbuddy");
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_NAME, WIFI_PASSWORD);
  configTzTime(TIME_ZONE, "pool.ntp.org", "time.google.com");
  server.on("/", HTTP_GET, []() { server.send(200, "text/html", WEB_PAGE); });
  server.on("/status", HTTP_GET, handleStatus);
  server.on("/mood", HTTP_POST, handleMood);
  server.on("/message", HTTP_POST, handleMessage);
  server.on("/mute", HTTP_POST, handleMute);
  server.on("/timer", HTTP_POST, handleTimer);
  server.on("/timer-settings", HTTP_POST, handleTimerSettings);
  server.on("/alarm", HTTP_POST, handleAlarm);
  server.on("/ring", HTTP_POST, handleRing);
}

// Runs in the background, so the eyes keep moving without Wi-Fi
void updateWifi(unsigned long now) {
  static unsigned long nextReport = 15000;
  if (WiFi.getMode() == WIFI_OFF) return;
  if (!wifiReady && WiFi.status() == WL_CONNECTED) {
    wifiReady = true;
    server.begin();
    MDNS.begin("deskbuddy");
    MDNS.addService("http", "tcp", 80);
    String address = WiFi.localIP().toString();
    Serial.println("Wi-Fi connected. Open http://" + address);
    showMessage(address);
  }
  if (!wifiReady && now >= nextReport) {
    nextReport = now + 15000;
    Serial.printf("Still trying Wi-Fi (status %d). Check the name, password and 2.4GHz.\n", WiFi.status());
  }
  if (wifiReady) server.handleClient();
}

// ---------- Main ----------

void connectScreen() {
  while (!startScreen()) {
    Serial.println("Screen not found. Unplug USB, then check the 4 OLED wires.");
    delay(1000);
  }
  setBrightness(asleep ? 0x01 : 0x8F);
}

void setup() {
  Serial.begin(115200);
  pinMode(PIR_PIN, INPUT_PULLDOWN);
  randomSeed(esp_random());
  settings.begin("deskbuddy");
  muted = settings.getBool("muted", false);
  focusMinutes = settings.getInt("focus", focusMinutes);
  breakMinutes = settings.getInt("rest", breakMinutes);
  alarmOn = settings.getBool("alarmOn", alarmOn);
  alarmTime = settings.getInt("alarmTime", alarmTime);
  alarmDays = settings.getInt("alarmDays", alarmDays);
  snoozeMinutes = settings.getInt("snooze", snoozeMinutes);
  pinMode(PAT_PIN, INPUT_PULLUP);
  pinMode(TIMER_PIN, INPUT_PULLUP);
  buttonTicker.attach_ms(5, checkButtons);
  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(400000);
  delay(200);
  Wire.setTimeOut(20);  // don't freeze if a wire comes loose
  connectScreen();
  Serial.println("Desk Buddy is awake!");
  startWifi();
}

void loop() {
  if (!deviceAt(oledAddress)) {
    Serial.println("Screen dropped out - check for a loose OLED wire.");
    connectScreen();
    Serial.println("Screen is back.");
  }
  updateWifi(millis());
  updateTemperature(millis());
  updateButtons(millis());
  updateTimer(millis());
  updateAlarm(millis());
  updateEyes();
  delay(10);
}
