/*
 NeoPixel Test Platform on SparkFun Danger Shield (v1.7)
 -------------------------------------------------------
 Original Danger Shield example: https://github.com/sparkfun/DangerShield

 Driving with Arduino Uno or compatible board (ATmega328P).

 This sketch repurposes the Danger Shield as a general user interface for testing WS2812 / NeoPixel LED strips.

 Inputs/Controls:
  - Slider1: Hue (normal mode) OR Strip Length (while cap pad touched)
  - Slider2: Brightness target
  - Slider3: Animation speed scalar
  - Button1: Next pattern
  - Button2: Previous pattern
  - Button3: Toggle auto-cycle of patterns
  - CapSense pad (pins 9->2): Hold to enter length-adjust mode (display shows length/10)
  - Light sensor: Auto-dim ceiling (dark room lowers max brightness)
  - Temp sensor: Subtle hue warm shift (optional)

 Display (7-seg via shift register):
  - Normal: pattern index (0–9)
  - Length-set mode: (stripLength / 10) truncated. Decimal point lit if length >= 100.

 Patterns (index -> description):
  0 Solid color
  1 Color wipe forward
  2 Theater chase
  3 Rainbow cycle (spatial)
  4 Rainbow fade (global hue)
  5 Larson scanner
  6 Sparkle on base color
  7 Gradient breathe
  8 Comet (moving head + tail)
  9 White ramp (power / uniformity test)

 NeoPixel Data Pin: A5 (unused on v1.7). Change NEOPIXEL_PIN if needed. Breakout "serial_out" likely chained shift register output
 and is not recommended for NeoPixel signaling due to timing/loading; use a free MCU pin instead.

 RAM Note: MAX_PIXELS * 3 bytes. 300 pixels -> 900 bytes; fits in ATmega328P with remaining globals. Adjust if needed.

 License: Keep original Beerware spirit. Share improvements!
*/

// Shift register bit values to display 0-9 on the seven-segment display (common cathode logic then inverted later)
const byte ledCharSet[10] = {
  B00111111,
  B00000110,
  B01011011,
  B01001111,
  B01100110,
  B01101101,
  B01111101,
  B00000111,
  B01111111,
  B01101111
};

// Optional decimal point bit (assumed bit 7). If your hardware differs adjust DP_MASK.
const byte DP_MASK = B10000000; // Set to 0 if no decimal point wired.

// Pin definitions

//These pin definitions are for v1.7 of the board
#define SLIDER1  A2 //Matches button 1
#define SLIDER2  A1 
#define SLIDER3  A0 //Matches button 3
#define LIGHT    A3
#define TEMP     A4

#define BUZZER   3
#define DATA     4
#define LED1     5
#define LED2     6
#define LATCH    7
#define CLOCK    8
#define BUTTON1  10
#define BUTTON2  11
#define BUTTON3  12

// Libraries
#include <CapacitiveSensor.h>
#include <Adafruit_NeoPixel.h>

CapacitiveSensor capPadOn92 = CapacitiveSensor(9, 2);   // send pin 9, receive pin 2

int avgLightLevel;

// ---------------- NeoPixel Config ----------------
#define NEOPIXEL_PIN A5          // Free on Danger Shield v1.7
#define MAX_PIXELS 300           // Maximum supported; adjust to save RAM
#define DEFAULT_PIXELS 30
#define COLOR_ORDER NEO_GRB + NEO_KHZ800

Adafruit_NeoPixel strip(MAX_PIXELS, NEOPIXEL_PIN, COLOR_ORDER);

// ---------------- State Variables ----------------
enum UIMode { MODE_NORMAL, MODE_LENGTH_SET };
UIMode uiMode = MODE_NORMAL;

uint16_t stripLength = DEFAULT_PIXELS; // Active length (<= MAX_PIXELS)
uint8_t patternIndex = 0;              // 0-9
bool autoCycleEnabled = false;
uint32_t lastPatternChange = 0;
uint32_t autoCycleInterval = 15000;    // ms (can scale with speed slider later)

// Slider derived
uint8_t baseHue = 0;          // 0-255
uint8_t targetBrightness = 128; // 5-255 user value
uint8_t effectiveBrightness = 128; // after auto-dim
uint16_t speedValue = 0;      // 0-1023
const int SLIDER_DEADZONE = 8; // ADC counts at each end treated as hard 0/1023

// Timing
uint32_t nextFrameTime = 0;
uint16_t frameInterval = 40; // ms between animation frames (dynamic)
uint32_t nextStatusPrint = 0;
uint32_t nextBlinkTime = 0;
bool blinkOn = true; // For length-set display blink

// CapSense
long lastCapLevel = 0;
const long CAP_THRESHOLD = 200;  // Tune as needed
const uint16_t CAP_DEBOUNCE_MS = 60;
uint32_t capTransitionTime = 0;
bool capPrevActive = false;

// Buttons (debounce + edge detect)
struct ButtonState {
  uint8_t pin;
  bool lastStable;
  bool currentRaw;
  uint32_t lastChange;
  bool pressedEvent; // set true on rising edge (release of active low) or falling? We'll use falling edge (press)
};

ButtonState btn1 { BUTTON1, true, true, 0, false };
ButtonState btn2 { BUTTON2, true, true, 0, false };
ButtonState btn3 { BUTTON3, true, true, 0, false };
const uint16_t BUTTON_DEBOUNCE_MS = 25;

// Pattern specific state
uint32_t animCounter = 0; // generic phase increment
int16_t scannerPos = 0;
int8_t scannerDir = 1;
uint16_t cometHead = 0;
uint16_t cometTailLen = 10;
uint8_t sparkleCooldown = 0;

// ---------------- Utility Functions ----------------
uint8_t clamp8(int v){ if(v<0) return 0; if(v>255) return 255; return (uint8_t)v; }

uint32_t colorFromHue(uint8_t hue, uint8_t sat=255, uint8_t val=255) {
  // Simple HSV -> RGB (fast, 8-bit) adapted for NeoPixel (expects GRB ordering handled by library Color)
  uint8_t region = hue / 43; // 0-5
  uint8_t remainder = (hue - (region * 43)) * 6; // 0-258

  uint8_t p = (val * (255 - sat)) >> 8;
  uint8_t q = (val * (255 - ((sat * remainder) >> 8))) >> 8;
  uint8_t t = (val * (255 - ((sat * (255 - remainder)) >> 8))) >> 8;

  uint8_t r,g,b;
  switch(region) {
    case 0: r=val; g=t; b=p; break;
    case 1: r=q; g=val; b=p; break;
    case 2: r=p; g=val; b=t; break;
    case 3: r=p; g=q; b=val; break;
    case 4: r=t; g=p; b=val; break;
    default: r=val; g=p; b=q; break;
  }
  return strip.Color(r,g,b);
}

void clearStrip(){
  for(uint16_t i=0;i<stripLength;i++) strip.setPixelColor(i,0);
}

void clearBeyondActive(){
  for(uint16_t i=stripLength;i<MAX_PIXELS;i++) strip.setPixelColor(i,0);
}

void showStrip(){
  // Always ensure off beyond active length so shrinking length clears prior pixels
  clearBeyondActive();
  strip.setBrightness(effectiveBrightness);
  strip.show();
}

void updateDisplayDigit(uint8_t digit, bool showDP){
  if(digit>9) digit=9;
  byte pattern = ledCharSet[digit];
  if(showDP) pattern |= DP_MASK;
  digitalWrite(LATCH, LOW);
  shiftOut(DATA, CLOCK, MSBFIRST, ~pattern); // invert for common anode/cathode arrangement used originally
  digitalWrite(LATCH, HIGH);
}

void updateButtons(ButtonState &b){
  bool raw = digitalRead(b.pin); // HIGH = not pressed (pullup), LOW = pressed
  uint32_t now = millis();
  if(raw != b.currentRaw){
    b.currentRaw = raw;
    b.lastChange = now; // start debounce timer
  }
  if((now - b.lastChange) > BUTTON_DEBOUNCE_MS && raw != b.lastStable){
    // stable change
    b.lastStable = raw;
    if(raw == LOW){ // falling edge (pressed)
      b.pressedEvent = true;
    }
  }
}

void handleButtons(){
  updateButtons(btn1);
  updateButtons(btn2);
  updateButtons(btn3);

  if(btn1.pressedEvent){
    btn1.pressedEvent = false;
    patternIndex = (patternIndex + 1) % 10;
    lastPatternChange = millis();
    tone(BUZZER, 2000, 40);
  }
  if(btn2.pressedEvent){
    btn2.pressedEvent = false;
    patternIndex = (patternIndex + 9) % 10; // wrap backward
    lastPatternChange = millis();
    tone(BUZZER, 1600, 40);
  }
  if(btn3.pressedEvent){
    btn3.pressedEvent = false;
    autoCycleEnabled = !autoCycleEnabled;
    tone(BUZZER, autoCycleEnabled?2400:1200, 60);
  }
}

void maybeAutoCycle(){
  if(!autoCycleEnabled || uiMode==MODE_LENGTH_SET) return;
  uint32_t now = millis();
  // Option: scale interval with speedValue (faster speedValue -> faster cycling)
  uint32_t scaledInterval = autoCycleInterval; 
  if(speedValue > 100) {
    uint32_t minInt = 5000; // 5s minimum
    scaledInterval = minInt + (uint32_t)( (autoCycleInterval - minInt) * (1023 - speedValue) / 1023 );
  }
  if(now - lastPatternChange > scaledInterval){
    patternIndex = (patternIndex + 1) % 10;
    lastPatternChange = now;
  }
}

void enterMode(UIMode m){
  if(uiMode != m){
    uiMode = m;
    if(m==MODE_LENGTH_SET){
      blinkOn = true;
      nextBlinkTime = millis() + 400;
    }
  }
}

void updateCapSense(){
  long capLevel = capPadOn92.capacitiveSensor(10); // smaller samples for responsiveness
  lastCapLevel = capLevel;
  bool active = capLevel > CAP_THRESHOLD;
  uint32_t now = millis();
  if(active != capPrevActive){
    if(now - capTransitionTime > CAP_DEBOUNCE_MS){
      capPrevActive = active;
      capTransitionTime = now;
      if(active) enterMode(MODE_LENGTH_SET); else enterMode(MODE_NORMAL);
    }
  }
}

// ---------------- Pattern Implementations ----------------
void patternSolid(){
  uint32_t c = colorFromHue(baseHue, 255, 255);
  for(uint16_t i=0;i<stripLength;i++) strip.setPixelColor(i,c);
}

void patternColorWipe(){
  uint32_t c = colorFromHue(baseHue + (animCounter>>2));
  uint16_t pos = animCounter % (stripLength+10);
  for(uint16_t i=0;i<stripLength;i++){
    strip.setPixelColor(i, (i<=pos)?c:0);
  }
}

void patternTheaterChase(){
  uint32_t c = colorFromHue(baseHue + (animCounter));
  for(uint16_t i=0;i<stripLength;i++){
    if( (i + animCounter) % 3 == 0) strip.setPixelColor(i,c); else strip.setPixelColor(i,0);
  }
}

void patternRainbowCycle(){
  for(uint16_t i=0;i<stripLength;i++){
    uint8_t hue = (uint8_t)( ( (uint32_t)i * 256 / stripLength + animCounter) & 0xFF );
    strip.setPixelColor(i, colorFromHue(hue));
  }
}

void patternRainbowFade(){
  uint8_t hue = (baseHue + animCounter) & 0xFF;
  uint32_t c = colorFromHue(hue);
  for(uint16_t i=0;i<stripLength;i++) strip.setPixelColor(i,c);
}

void patternScanner(){
  if(scannerPos < 0 || scannerPos >= (int)stripLength){ scannerPos = 0; scannerDir = 1; }
  clearStrip();
  strip.setPixelColor(scannerPos, colorFromHue(baseHue,255,255));
  // faint trail
  if(scannerPos -1 >=0) strip.setPixelColor(scannerPos-1, colorFromHue(baseHue,255,100));
  if(scannerPos +1 < stripLength) strip.setPixelColor(scannerPos+1, colorFromHue(baseHue,255,100));
  scannerPos += scannerDir;
  if(scannerPos >= (int)stripLength-1 || scannerPos <=0) scannerDir = -scannerDir;
}

void patternSparkle(){
  uint32_t base = colorFromHue(baseHue,255,80);
  for(uint16_t i=0;i<stripLength;i++) strip.setPixelColor(i,base);
  if(sparkleCooldown==0){
    uint16_t s = random(stripLength);
    strip.setPixelColor(s, colorFromHue(baseHue, 0, 255)); // white sparkle
    sparkleCooldown = 2; // small cooldown
  } else {
    sparkleCooldown--;
  }
}

void patternGradientBreathe(){
  uint8_t phase = (animCounter) & 0xFF;
  // breathing curve (approx) using sine table approach
  uint8_t v = (uint8_t)( (sin( (phase/255.0)*PI ) ) * 255 );
  for(uint16_t i=0;i<stripLength;i++){
    uint8_t h = baseHue + (i * 16 / stripLength); // slight gradient
    strip.setPixelColor(i, colorFromHue(h, 255, v));
  }
}

void patternComet(){
  clearStrip();
  uint32_t headColor = colorFromHue(baseHue,255,255);
  for(int i=0;i<(int)cometTailLen;i++){
    int idx = (int)cometHead - i;
    if(idx < 0) break;
    if(idx < stripLength){
      uint8_t val = 255 - (uint8_t)((255 * i)/cometTailLen);
      strip.setPixelColor(idx, colorFromHue(baseHue,255,val));
    }
  }
  cometHead++;
  if(cometHead >= stripLength + cometTailLen){
    cometHead = 0;
  }
}

void patternWhiteRamp(){
  // ramp brightness (internal) separate from overall brightness slider
  uint8_t phase = animCounter & 0xFF;
  uint8_t v = phase < 128 ? phase*2 : (255 - (phase-128)*2);
  for(uint16_t i=0;i<stripLength;i++) strip.setPixelColor(i, strip.Color(v,v,v));
}

void runPattern(){
  switch(patternIndex){
    case 0: patternSolid(); break;
    case 1: patternColorWipe(); break;
    case 2: patternTheaterChase(); break;
    case 3: patternRainbowCycle(); break;
    case 4: patternRainbowFade(); break;
    case 5: patternScanner(); break;
    case 6: patternSparkle(); break;
    case 7: patternGradientBreathe(); break;
    case 8: patternComet(); break;
    case 9: patternWhiteRamp(); break;
  }
}

void updateFrameTiming(){
  // speedValue 0-1023 -> frameInterval 10-120 ms (inverse)
  frameInterval = 10 + (uint16_t)((1023 - speedValue) * 110UL / 1023UL);
}

void updateEffectiveBrightness(int lightLevel){
  // Auto-dim: map lightLevel 0(dark)-1023(bright) to max 80-255
  uint16_t maxB = 80 + (uint16_t)( (uint32_t)lightLevel * (255-80) / 1023 );
  if(targetBrightness > maxB) effectiveBrightness = maxB; else effectiveBrightness = targetBrightness;
}

void applyLengthFromSlider(int sliderRaw){
  // Map 0-1023 to 1..MAX_PIXELS (with some non-linear scaling for finer low-end control)
  float norm = sliderRaw / 1023.0f; // 0-1
  float curved = norm*norm; // quadratic
  uint16_t newLen = 1 + (uint16_t)(curved * (MAX_PIXELS-1));
  if(newLen != stripLength){
    stripLength = newLen;
    if(cometTailLen > stripLength/2) {
      uint16_t newTail = stripLength/4;
      if(newTail < 2) newTail = 2;
      cometTailLen = newTail;
    }
  }
}

// Live preview of current length selection: fill active pixels, clear rest
void previewLength(){
  // Use current baseHue for color (or fallback constant)
  uint32_t c = colorFromHue(baseHue, 200, 200);
  for(uint16_t i=0;i<stripLength;i++) strip.setPixelColor(i,c);
  // Clear handled by showStrip()
}

// Apply deadzone to raw slider reading
int applyDeadzone(int raw){
  if(raw < SLIDER_DEADZONE) return 0;
  if(raw > (1023 - SLIDER_DEADZONE)) return 1023;
  return raw;
}

void setup(){
  Serial.begin(9600);

  pinMode(SLIDER1, INPUT);
  pinMode(SLIDER2, INPUT);
  pinMode(SLIDER3, INPUT);
  pinMode(LIGHT, INPUT);
  pinMode(TEMP, INPUT);

  pinMode(BUTTON1, INPUT_PULLUP);
  pinMode(BUTTON2, INPUT_PULLUP);
  pinMode(BUTTON3, INPUT_PULLUP);

  pinMode(BUZZER, OUTPUT);
  pinMode(LED1, OUTPUT);
  pinMode(LED2, OUTPUT);

  pinMode(LATCH, OUTPUT);
  pinMode(CLOCK, OUTPUT);
  pinMode(DATA, OUTPUT);

  capPadOn92.set_CS_AutocaL_Millis(0xFFFFFFFF); // disable autocal

  strip.begin();
  strip.show();
  strip.setBrightness(effectiveBrightness);

  // Prime ambient light average
  avgLightLevel = 0;
  for(int i=0;i<16;i++) avgLightLevel += analogRead(LIGHT);
  avgLightLevel /= 16;

  Serial.println(F("NeoPixel Test Platform Ready"));
  Serial.print(F("Initial ambient: ")); Serial.println(avgLightLevel);
}

void loop(){
  uint32_t now = millis();

  // ----------- Input Sampling -----------
  int rawSlider1 = analogRead(SLIDER1);
  int rawSlider2 = analogRead(SLIDER2);
  int rawSlider3 = analogRead(SLIDER3);
  // Apply deadzones
  rawSlider1 = applyDeadzone(rawSlider1);
  rawSlider2 = applyDeadzone(rawSlider2);
  rawSlider3 = applyDeadzone(rawSlider3);
  int lightLevel = analogRead(LIGHT);
  long tempRaw = analogRead(TEMP);
  updateCapSense();
  handleButtons();
  maybeAutoCycle();

  // Temperature conversion (same as original) -> tenths of deg C
  tempRaw *= 5000L;
  tempRaw /= 1023L;
  tempRaw -= 500L; // now in tenths C

  // Mode-specific slider handling
  if(uiMode == MODE_LENGTH_SET){
    applyLengthFromSlider(rawSlider1);
  // Provide immediate visual feedback independent of frame timing
  previewLength();
  showStrip();
  } else {
    baseHue = map(rawSlider1, 0, 1023, 0, 255);
  }
  targetBrightness = constrain(map(rawSlider2, 0,1023, 5,255),5,255);
  speedValue = rawSlider3; // 0-1023
  updateFrameTiming();

  updateEffectiveBrightness(lightLevel);

  // Optional temperature hue shift (currently not applied to patterns, reserved for future)
  int16_t tempShift = constrain( (int16_t)((tempRaw - 200) / 5), -30, 30); // center ~20C

  // Status LEDs mirror mode/pattern activity
  digitalWrite(LED1, uiMode == MODE_LENGTH_SET ? HIGH : LOW);
  digitalWrite(LED2, (patternIndex & 1) ? HIGH : LOW);

  // ----------- Animation Timing -----------
  if(now >= nextFrameTime){
    animCounter++;
    if(uiMode == MODE_NORMAL){
      runPattern();
      showStrip();
    }
    nextFrameTime = now + frameInterval;
  }

  // ----------- Display Update -----------
  if(uiMode == MODE_LENGTH_SET){
    if(now >= nextBlinkTime){
      blinkOn = !blinkOn;
      nextBlinkTime = now + 400;
    }
    uint8_t digit = (stripLength / 10);
    if(digit>9) digit = 9;
    bool dp = stripLength >= 100; // indicate 100+ with decimal point
    updateDisplayDigit(digit, dp && blinkOn); // blink by toggling DP
  } else {
    updateDisplayDigit(patternIndex, false);
  }

  // ----------- Periodic Serial Status -----------
  if(now >= nextStatusPrint){
    nextStatusPrint = now + 1000;
    Serial.print(F("P:")); Serial.print(patternIndex);
    Serial.print(F(" Len:")); Serial.print(stripLength);
    Serial.print(F(" Hue:")); Serial.print(baseHue);
    Serial.print(F(" BrT:")); Serial.print(targetBrightness);
    Serial.print(F(" BrE:")); Serial.print(effectiveBrightness);
    Serial.print(F(" Spd:")); Serial.print(speedValue);
    Serial.print(F(" Light:")); Serial.print(lightLevel);
    Serial.print(F(" Cap:")); Serial.print(lastCapLevel);
    Serial.print(F(" Mode:")); Serial.print(uiMode==MODE_LENGTH_SET?"LEN":"NORM");
    Serial.print(F(" Auto:")); Serial.print(autoCycleEnabled?1:0);
    Serial.println();
  }
}



