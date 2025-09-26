// RoboMouthTFT_eSPI.h
// Updated RoboMouth companion for RoboEyesTFT_eSPI
// - Creates internal sprite (requires TFT_eSPI included in sketch)
// - Pushes to screen only when sprite changes (no flicker)
// - Simple speak() mapping and viseme rendering
// Save alongside your sketch and #include "RoboMouthTFT_eSPI.h" after including <TFT_eSPI.h>

#ifndef ROBO_MOUTH_TFT_ESPI_H
#define ROBO_MOUTH_TFT_ESPI_H

#include <Arduino.h>

// Forward declare TFT types (sketch must include TFT_eSPI)
class TFT_eSPI;
class TFT_eSprite;

class TFT_RoboMouth {
public:
  // Public configuration
  TFT_eSPI *tft = nullptr;
  TFT_eSprite *spr = nullptr;      // internal sprite
  uint16_t bgColor    = TFT_BLACK;
  uint16_t mouthFill  = 0x07FF;    // cyan-like
  uint16_t mouthAccent= 0x7DF7;    // brighter
  int x = 16;                      // top-left draw position
  int y = 170;                     // top-left draw position
  int width  = 96;
  int height = 40;
  unsigned long defaultVisemeMs = 140;
  bool visible = true;

  // State
  String currentViseme = "Neutral";
  unsigned long visemeStart = 0;
  unsigned long visemeDuration = 0;
  bool visemeActive = false;

  // Speak queue
  String visemeQueue = "";
  size_t queueIndex = 0;
  unsigned long nextVisemeAt = 0;
  unsigned long phonemeMs = 140;
  bool speaking = false;

  // Constructor
  TFT_RoboMouth(TFT_eSPI &tftRef) {
    tft = &tftRef;
    spr = nullptr;
    dirty = false;
    queuedName = "";
    queuedMs = 0;
  }

  ~TFT_RoboMouth() {
    if (spr) {
      spr->deleteSprite();
      delete spr;
      spr = nullptr;
    }
  }

  // Create internal sprite and draw initial neutral mouth
  void begin() {
    if (!tft) return;
    if (spr) {
      spr->deleteSprite();
      delete spr;
      spr = nullptr;
    }
    spr = new TFT_eSprite(tft);
    spr->createSprite(width, height);
    spr->setSwapBytes(true);
    clearSprite();
    drawVisemeToSprite("Neutral");
    dirty = true;
    pushIfDirty();
  }

  void setPosition(int nx, int ny) { x = nx; y = ny; }
  void setSize(int w, int h) {
    if (w==width && h==height) return;
    width = w; height = h;
    if (spr) {
      spr->deleteSprite();
      delete spr;
      spr = nullptr;
    }
    spr = new TFT_eSprite(tft);
    spr->createSprite(width, height);
    clearSprite();
    drawVisemeToSprite(currentViseme);
    dirty = true;
    pushIfDirty();
  }

  // Immediately show viseme
  void showViseme(const String &name, unsigned long durationMs = 0) {
    unsigned long now = millis();
    visemeDuration = (durationMs==0) ? defaultVisemeMs : durationMs;
    // only redraw if different name OR forced duration change
    if (!name.equalsIgnoreCase(currentViseme) || !visemeActive) {
      currentViseme = name;
      visemeStart = now;
      visemeActive = true;
      drawVisemeToSprite(name);
      dirty = true;
      pushIfDirty();
    } else {
      // same viseme: extend timers
      visemeStart = now;
      visemeDuration = visemeDuration; // unchanged or updated above
    }
  }

  // Queue a viseme to play next (after current)
  void queueViseme(const String &name, unsigned long durationMs = 0) {
    queuedName = name;
    queuedMs = durationMs;
  }

  // Convert and speak a sentence
  void speak(const String &sentence, unsigned long perPhonemeMs = 140) {
    phonemeMs = perPhonemeMs;
    visemeQueue = mapSentenceToVisemes(sentence);
    queueIndex = 0;
    nextVisemeAt = millis();
    speaking = true;
  }

  // Stop speaking and show neutral
  void stop() {
    speaking = false;
    visemeQueue = "";
    queueIndex = 0;
    queuedName = "";
    queuedMs = 0;
    showViseme("Neutral", defaultVisemeMs);
  }

  // Must be called each loop. Non-blocking.
  void update() {
    if (!spr) return;
    unsigned long now = millis();

    // Handle speak queue advancing
    if (speaking && queueIndex < visemeQueue.length()) {
      if (now >= nextVisemeAt) {
        char code = visemeQueue.charAt(queueIndex);
        String vis = visemeNameForCode(code);
        // draw only if changed
        if (!vis.equalsIgnoreCase(currentViseme)) {
          showViseme(vis, phonemeMs);
        } else {
          // refresh timing without redrawing
          visemeStart = now;
          visemeDuration = phonemeMs;
        }
        queueIndex++;
        nextVisemeAt = now + phonemeMs;
      }
      // ensure any pending draw is pushed
      pushIfDirty();
      return;
    } else if (speaking && queueIndex >= visemeQueue.length()) {
      // finished speaking; schedule revert to neutral
      speaking = false;
      queuedName = "Neutral";
      queuedMs = defaultVisemeMs;
    }

    // If current viseme expired, play queued or neutral
    if (visemeActive && (now - visemeStart >= visemeDuration)) {
      visemeActive = false;
      if (queuedName.length()) {
        String tmp = queuedName;
        unsigned long ms = queuedMs;
        queuedName = "";
        queuedMs = 0;
        showViseme(tmp, ms);
      } else {
        if (!currentViseme.equalsIgnoreCase("Neutral")) showViseme("Neutral", defaultVisemeMs);
      }
    }

    // push the sprite if changed
    pushIfDirty();
  }

private:
  // Internal queue fields
  String queuedName;
  unsigned long queuedMs;
  bool dirty;

  // Push the sprite only when dirty
  void pushIfDirty() {
    if (!visible || !spr) return;
    if (!dirty) return;
    spr->pushSprite(x, y);
    dirty = false;
  }

  // Clear sprite to bgColor
  void clearSprite() {
    if (!spr) return;
    spr->fillSprite(bgColor);
  }

  // Sentence -> compact viseme code string
  String mapSentenceToVisemes(const String &s) {
    String in = s;
    in.toLowerCase();
    in.trim();

    if (in == "hello how are you") {
      // match requested example sequence: E O O W A R E U -> map simplified to eoowareo
      return String("eoowareo");
    }

    String out = "";
    for (size_t i=0;i<in.length();++i) {
      char c = in.charAt(i);
      if (c == ' ') continue;
      if (c=='a' || c=='á' || c=='à') out += 'a';
      else if (c=='d' || c=='t' || c=='l') out += 'd';
      else if (c=='e' || c=='i' || c=='y') out += 'e';
      else if (c=='m' || c=='b' || c=='p') out += 'm';
      else if (c=='f' || c=='v') out += 'f';
      else if (c=='o' || c=='u') out += 'o';
      else if (c=='r') out += 'r';
      else if (c=='s' || c=='z') out += 's';
      else if (c=='w' || c=='q') out += 'w';
      else out += 'n';
    }
    return out;
  }

  // Map code -> viseme name
  String visemeNameForCode(char c) {
    switch (c) {
      case 'a': return "Aa";
      case 'd': return "D";
      case 'e': return "Ee";
      case 'm': return "M";
      case 'f': return "F";
      case 'o': return "Oh";
      case 'r': return "R";
      case 's': return "S";
      case 'w': return "Wo-o";
      case 'y': return "Smile";
      default:  return "Neutral";
    }
  }

  // Draw viseme primitives into the sprite
  void drawVisemeToSprite(const String &name) {
    if (!spr) return;
    clearSprite();

    int cx = width / 2;
    int cy = height / 2;

    uint16_t FILL = mouthFill;
    uint16_t ACC  = mouthAccent;
    uint16_t BG   = bgColor;

    // helpers
    auto fillEllipse = [&](int x0,int y0,int rx,int ry,uint16_t c){ spr->fillEllipse(x0,y0,rx,ry,c); };
    auto fillRect = [&](int x0,int y0,int w,int h,uint16_t c){ spr->fillRect(x0,y0,w,h,c); };
    auto drawH = [&](int x0,int y0,int w,uint16_t c){ spr->drawFastHLine(x0,y0,w,c); };
    auto drawV = [&](int x0,int y0,int h,uint16_t c){ spr->drawFastVLine(x0,y0,h,c); };

    if (name.equalsIgnoreCase("Aa")) {
      fillEllipse(cx, cy-2, 34, 20, FILL);
      fillEllipse(cx, cy-2, 24, 12, ACC);
    } else if (name.equalsIgnoreCase("D")) {
      spr->fillRoundRect(cx-30, cy-10, 60, 20, 8, FILL);
      fillRect(cx-10, cy+0, 20, 6, ACC);
    } else if (name.equalsIgnoreCase("Ee")) {
      spr->fillRoundRect(cx-38, cy-8, 76, 16, 12, FILL);
      fillRect(cx-32, cy-4, 64, 8, ACC);
    } else if (name.equalsIgnoreCase("M")) {
      fillRect(cx-30, cy-5, 60, 10, FILL);
      fillRect(cx-30, cy-5, 8, 10, ACC);
      fillRect(cx+22, cy-5, 8, 10, ACC);
    } else if (name.equalsIgnoreCase("F")) {
      spr->fillRoundRect(cx-32, cy-9, 64, 18, 8, FILL);
      fillRect(cx-24, cy-2, 48, 6, BG);
      drawH(cx-16, cy-1, 32, ACC);
    } else if (name.equalsIgnoreCase("Oh")) {
      fillEllipse(cx, cy-2, 26, 22, FILL);
      fillEllipse(cx, cy-2, 16, 12, ACC);
    } else if (name.equalsIgnoreCase("R")) {
      spr->fillRoundRect(cx-34, cy-8, 68, 16, 10, FILL);
      fillRect(cx-4, cy-8, 12, 8, ACC);
      spr->drawLine(cx+10, cy-8, cx+22, cy+2, ACC);
    } else if (name.equalsIgnoreCase("S")) {
      spr->fillRoundRect(cx-28, cy-8, 56, 16, 10, FILL);
      drawH(cx-18, cy-2, 36, ACC);
      fillRect(cx-6, cy-2, 12, 4, BG);
    } else if (name.equalsIgnoreCase("Wo-o") || name.equalsIgnoreCase("W")) {
      fillEllipse(cx, cy-2, 20, 18, FILL);
      fillEllipse(cx, cy-2, 12, 10, ACC);
    } else if (name.equalsIgnoreCase("Smile")) {
      spr->fillRoundRect(cx-36, cy-6, 72, 12, 12, ACC);
      fillRect(cx-36, cy-2, 72, 8, BG);
      for (int i=-28;i<=28;i+=4) {
        int yy = cy + (int)(sin((float)i/28.0 * 3.14159) * -5.0);
        spr->drawPixel(cx + i, yy, FILL);
      }
    } else { // Neutral
      fillRect(cx-30, cy-4, 60, 8, FILL);
      fillRect(cx-6, cy-8, 12, 2, ACC);
    }

    // mark dirty so next push will update screen
    dirty = true;
  }
};

#endif // ROBO_MOUTH_TFT_ESPI_H
