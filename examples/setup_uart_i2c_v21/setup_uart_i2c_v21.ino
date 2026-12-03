/*
  Arduino UNO (AVR) - UART bridge + I2C tool (NO pin sharing)

  IMPORTANT UNO LIMITATIONS vs ESP32:
  - Arduino UNO cannot reuse the same pins for UART and I2C like ESP32.
  - I2C pins are fixed: SDA=A4, SCL=A5
  - UNO has only one hardware UART (Serial), typically used for USB/monitor.
    So we use SoftwareSerial for the anemometer UART on two digital pins.

  Wiring (UNO):
    - PC/USB Serial Monitor  -> Serial (USB)
    - Anemometer UART:
        UNO D2  (RX) <- Anemometer TX
        UNO D3  (TX) -> Anemometer RX
    - I2C:
        UNO A4 (SDA) <-> I2C SDA
        UNO A5 (SCL) <-> I2C SCL

  Note: 115200 can be unstable with SoftwareSerial on UNO.
        If you see garbage / missed bytes, try 57600 or 38400.
*/

#include <Arduino.h>
#include <Wire.h>
#include <SoftwareSerial.h>

// ------------------ Config de pines para ARDUINO UNO ------------------
// En Arduino UNO NO se pueden reutilizar los mismos pines para UART e I2C como en ESP32.
// - I2C está fijado por hardware: SDA=A4, SCL=A5
// - Para UART con el anemómetro usamos SoftwareSerial en dos pines digitales
//   (manteniendo Serial para el monitor/USB).
static const uint8_t UART_RX_PIN = 2;   // UNO RX (conectar al TX del anemómetro)
static const uint8_t UART_TX_PIN = 3;   // UNO TX (conectar al RX del anemómetro)

static const uint8_t I2C_SDA_PIN  = A4; // fijo en UNO
static const uint8_t I2C_SCL_PIN  = A5; // fijo en UNO

// Variables "históricas" del sketch (se mantienen para no reescribir toda la UI)
static int PIN_A = UART_RX_PIN;
static int PIN_B = UART_TX_PIN;

// UART anemómetro por SoftwareSerial
static int uart_rx = UART_RX_PIN;
static int uart_tx = UART_TX_PIN;

// Nota: 115200 puede ser inestable con SoftwareSerial en UNO.
// Si tienes problemas, baja a 57600 o 38400 y ajusta el anemómetro si aplica.
static uint32_t uart_baud = 115200;

// I2C (pines fijos en UNO; se mantienen variables por compatibilidad con el resto del código)
static int i2c_sda = I2C_SDA_PIN;
static int i2c_scl = I2C_SCL_PIN;
static uint32_t i2c_clk_hz = 100000;

// Puerto serie hacia el anemómetro (UART por software)
static SoftwareSerial SensorSerial(UART_RX_PIN, UART_TX_PIN); // RX, TX

// Dirección objetivo opcional
static uint8_t i2c_addr_def = 0x00;

// ------------------ Modo de trabajo ------------------
enum Mode {
  MODE_UART_BRIDGE = 0,
  MODE_I2C_TOOL = 1
};

static Mode mode = MODE_UART_BRIDGE;

// ------------------ UI / menú ------------------
enum UiMode {
  UI_MENU = 0,
  UI_TECH = 1
};

static UiMode ui_mode = UI_MENU;

enum MenuState {
  MS_NEED_DISCOVER = 0,
  MS_MAIN = 1
};

static MenuState menu_state = MS_NEED_DISCOVER;

// ------------------ Temporizadores / arm ------------------
static bool i2c_armed = false;
static uint32_t arm_seconds = 15;
static uint32_t last_uart_activity_ms = 0;
static uint32_t last_i2c_activity_ms  = 0;
static uint32_t i2c_deadline_ms       = 0;

// ------------------ Lock UART mientras I2C ------------------
static bool lock_uart = false;

// ------------------ Helpers ------------------
static void splitTokens(const String &s, String *outToks, int &nt, int maxToks);
static bool parseHex8(const String &s, uint8_t &v);
static bool parseUInt(const String &s, uint32_t &v);
static bool setBaud(uint32_t b);

static void uiHelp();
static void uiGoDiscoverMenu();
static void uiMenuLoop(uint32_t now);
static void loopTech(uint32_t now);
static void handleLine(String cmd);

static void enterI2C(bool armTimeout, bool verbose=true);
static void exitI2CToUart(bool verbose=true);

// ------------------ UART management ------------------

// idle incorrecto tras reset
static void prepPinsForUart(int rxPin, int txPin) {
  // UART idle = HIGH.
  pinMode(txPin, OUTPUT);
  digitalWrite(txPin, HIGH);
  pinMode(rxPin, INPUT_PULLUP);
  delay(5);
}

void startUart() {
  SensorSerial.end();
  delay(20);
  prepPinsForUart(uart_rx, uart_tx);
  SensorSerial.begin(uart_baud);
}

// Re-enganche robusto de UART (soluciona casos donde Serial2 no queda mapeado al arrancar)
static void uartKickInit() {
  // En ESP32 este 'kick' ayuda a remapear Serial2.
  // En Arduino UNO (AVR) no aplica (SoftwareSerial usa pines fijos).
}

static void stopUartReleasePins() {
  SensorSerial.flush();
  SensorSerial.end();
  delay(20);
  pinMode(uart_rx, INPUT); // Hi-Z
  pinMode(uart_tx, INPUT); // Hi-Z
}

// ------------------ I2C management ------------------

static void enterI2C(bool armTimeout, bool verbose=true) {
  stopUartReleasePins();

  // I2C en UNO: pines fijos A4/A5
  i2c_sda = I2C_SDA_PIN;
  i2c_scl = I2C_SCL_PIN;

  // Iniciar I2C (UNO no acepta Wire.begin(sda,scl))
  Wire.begin();
  Wire.setClock((uint32_t)i2c_clk_hz);
  delay(10);

  mode = MODE_I2C_TOOL;

  // Entrada a I2C: inicia contador de inactividad
  last_i2c_activity_ms = millis();
  i2c_deadline_ms = last_i2c_activity_ms + arm_seconds * 1000UL;
  lock_uart = false;

  if (verbose) {
    Serial.println(F("\n[I2C MODE]"));
    Serial.print(F("I2C pins fixed: SDA=A4, SCL=A5 | clk="));
    Serial.println(i2c_clk_hz);
    if (armTimeout) {
      i2c_armed = true;
      Serial.print(F("Auto-revert ON ("));
      Serial.print(arm_seconds);
      Serial.println(F("s)"));
    } else {
      i2c_armed = false;
      Serial.println(F("Auto-revert OFF"));
    }
  }
}

static void exitI2CToUart(bool verbose=true) {
  delay(5);

  // Restaurar UART (SoftwareSerial pines fijos)
  uart_rx = UART_RX_PIN;
  uart_tx = UART_TX_PIN;
  startUart();

  mode = MODE_UART_BRIDGE;

  // Entrada a UART:
  last_uart_activity_ms = millis();
  if (verbose) {
    Serial.println(F("\n[UART MODE]"));
  }
}

// ------------------ Core logic: UART bridge & I2C tool ------------------

static void uiDrainSerial2(bool forwardToUsb, uint32_t max_ms=30) {
  uint32_t t0 = millis();
  while ((millis() - t0) < max_ms) {
    while (SensorSerial.available()) {
      char c = (char)SensorSerial.read();
      if (forwardToUsb) Serial.write(c);
    }
    if (!SensorSerial.available()) break;
  }
}

static bool uartWaitForSubstring(const char *sub, uint32_t timeout_ms, String *outLine=nullptr) {
  uint32_t t0 = millis();
  String acc;
  while ((millis() - t0) < timeout_ms) {
    while (SensorSerial.available()) {
      char c = (char)SensorSerial.read();
      acc += c;
      if (strstr(acc.c_str(), sub)) {
        if (outLine) *outLine = acc;
        return true;
      }
      if (acc.length() > 512) acc.remove(0, 256);
    }
  }
  if (outLine) *outLine = acc;
  return false;
}

// Lee una línea desde SensorSerial hasta '\n' (incluye '\r' si llega). Devuelve true si se obtuvo línea.
static bool uartReadLine(String &line, uint32_t timeout_ms) {
  uint32_t t0 = millis();
  line = "";
  while ((millis() - t0) < timeout_ms) {
    while (SensorSerial.available()) {
      char c = (char)SensorSerial.read();
      line += c;
      if (c == '\n') return true;
    }
  }
  return (line.length() > 0);
}

static void uartSendLine(const String &s) {
  SensorSerial.print(s);
  SensorSerial.print("\r\n");
}

// ------------------ I2C commands ------------------

static void i2cScan() {
  uint8_t found = 0;
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    uint8_t err = Wire.endTransmission();
    if (err == 0) {
      found++;
      Serial.print(F("0x"));
      if (addr < 16) Serial.print('0');
      Serial.print(addr, HEX);
      Serial.println(F(" OK"));
    }
    delay(2);
  }
  if (!found) Serial.println(F("(no I2C devices found)"));
}

static void i2cReadBytes(uint8_t addr, uint8_t n) {
  Wire.requestFrom((int)addr, (int)n);
  uint32_t t0 = millis();
  while ((Wire.available() < n) && (millis() - t0) < 200) { /* wait */ }

  for (uint8_t i = 0; i < n && Wire.available(); i++) {
    uint8_t b = (uint8_t)Wire.read();
    Serial.print(F("0x"));
    if (b < 16) Serial.print('0');
    Serial.print(b, HEX);
    if (i + 1 < n) Serial.print(' ');
  }
  Serial.println();
}

static void i2cWriteBytes(uint8_t addr, const uint8_t *buf, uint8_t n) {
  Wire.beginTransmission(addr);
  for (uint8_t i = 0; i < n; i++) Wire.write(buf[i]);
  uint8_t err = Wire.endTransmission();
  Serial.print(F("I2C write err="));
  Serial.println(err);
}

// ------------------ UI / parsing ------------------

static void uiHelp() {
  Serial.println(F("\nComandos:"));
  Serial.println(F("  #m uart            volver a modo UART bridge"));
  Serial.println(F("  #m i2c             entrar a modo I2C tool"));
  Serial.println(F("  #scan              escaneo I2C (modo I2C)"));
  Serial.println(F("  #addr 0x..         set direccion por defecto"));
  Serial.println(F("  #rd N              lee N bytes del addr por defecto"));
  Serial.println(F("  #bXXXX             cambia baud UART (9600/19200/38400/57600/115200)"));
  Serial.println(F("  #arm [secs]        auto-revert a UART tras inactividad en I2C"));
  Serial.println(F("  #auto on/off       activar/desactivar auto-revert"));
  Serial.println(F("  #swap              (NO en UNO)"));
  Serial.println(F("  #help"));
}

static void uiGoDiscoverMenu() {
  Serial.println(F("\n--- WindQX Tool (UNO) ---"));
  uiHelp();
  menu_state = MS_MAIN;
}

static void uiMenuLoop(uint32_t now) {
  (void)now;
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd.length()) handleLine(cmd);
  }
}

static void loopTech(uint32_t now) {
  // Auto-revert from I2C to UART if armed and timeout exceeded
  if (mode == MODE_I2C_TOOL && i2c_armed) {
    if ((int32_t)(now - i2c_deadline_ms) >= 0) {
      Serial.println(F("\n[I2C timeout] reverting to UART"));
      exitI2CToUart(true);
      ui_mode = UI_MENU;
      uiGoDiscoverMenu();
      return;
    }
  }

  // UART bridge
  if (mode == MODE_UART_BRIDGE && !lock_uart) {
    // forward PC->Sensor
    while (Serial.available()) {
      char c = (char)Serial.read();
      SensorSerial.write(c);
      last_uart_activity_ms = now;
    }
    // forward Sensor->PC
    while (SensorSerial.available()) {
      char c = (char)SensorSerial.read();
      Serial.write(c);
      last_uart_activity_ms = now;
    }
  }

  // Read commands from PC
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd.length()) handleLine(cmd);
  }
}

static void handleLine(String cmd) {
  cmd.trim();
  if (cmd.length() == 0) return;

  if (cmd == "#help" || cmd == "help") {
    uiHelp();
    return;
  }

  // Tokenizar
  String toks[16];
  int nt = 0;
  splitTokens(cmd, toks, nt, 16);
  if (nt == 0) return;

  // #bXXXX
  if (toks[0].startsWith("#b")) {
    uint32_t b = (uint32_t)toks[0].substring(2).toInt();
    if (setBaud(b)) Serial.println(F("OK baud set"));
    else Serial.println(F("BAUD no soportado (9600/19200/38400/57600/115200)"));
    return;
  }

  if (toks[0] == "#swap") {
    Serial.println(F("#swap no soportado en Arduino UNO (UART e I2C usan pines fijos)."));
    return;
  }

  if (toks[0] == "#arm") {
    if (nt >= 2) {
      uint32_t s;
      if (parseUInt(toks[1], s) && s >= 3 && s <= 120) {
        arm_seconds = s;
        Serial.print(F("OK arm_seconds=")); Serial.println(arm_seconds);
        if (i2c_armed) {
          if (mode == MODE_I2C_TOOL) i2c_deadline_ms = last_i2c_activity_ms + arm_seconds * 1000UL;
          else i2c_deadline_ms = last_uart_activity_ms + arm_seconds * 1000UL;
          Serial.println(F("Re-armed deadline"));
        }
      } else {
        Serial.println(F("Uso: #arm 3..120"));
      }
    } else {
      Serial.print(F("arm_seconds=")); Serial.println(arm_seconds);
    }
    return;
  }

  if (toks[0] == "#auto") {
    if (nt >= 2) {
      String v = toks[1]; v.toLowerCase();
      if (v == "on") {
        i2c_armed = true;
        Serial.println(F("OK: auto-switch ON"));
      } else if (v == "off") {
        i2c_armed = false;
        Serial.println(F("OK: auto-switch OFF"));
      }
    } else {
      Serial.print(F("auto=")); Serial.println(i2c_armed ? F("ON") : F("OFF"));
    }
    return;
  }

  if (toks[0] == "#m") {
    if (nt >= 2) {
      String m = toks[1]; m.toLowerCase();
      if (m == "i2c") {
        enterI2C(true, true);
        ui_mode = UI_TECH;
        return;
      }
      if (m == "uart") {
        if (mode == MODE_I2C_TOOL) exitI2CToUart(true);
        mode = MODE_UART_BRIDGE;
        ui_mode = UI_TECH;
        Serial.println(F("OK: UART mode"));
        return;
      }
    }
    Serial.println(F("Uso: #m uart | #m i2c"));
    return;
  }

  if (toks[0] == "#scan") {
    if (mode != MODE_I2C_TOOL) {
      Serial.println(F("Entra primero en I2C: #m i2c"));
      return;
    }
    last_i2c_activity_ms = millis();
    if (i2c_armed) i2c_deadline_ms = last_i2c_activity_ms + arm_seconds * 1000UL;
    i2cScan();
    return;
  }

  if (toks[0] == "#addr") {
    if (nt >= 2) {
      uint8_t v;
      if (parseHex8(toks[1], v)) {
        i2c_addr_def = v;
        Serial.print(F("OK addr_def=0x"));
        if (v < 16) Serial.print('0');
        Serial.println(v, HEX);
      } else {
        Serial.println(F("Uso: #addr 0x12"));
      }
    } else {
      Serial.print(F("addr_def=0x"));
      if (i2c_addr_def < 16) Serial.print('0');
      Serial.println(i2c_addr_def, HEX);
    }
    return;
  }

  if (toks[0] == "#rd") {
    if (mode != MODE_I2C_TOOL) {
      Serial.println(F("Entra primero en I2C: #m i2c"));
      return;
    }
    if (i2c_addr_def == 0) {
      Serial.println(F("Define addr primero: #addr 0x.."));
      return;
    }
    uint32_t n;
    if (nt >= 2 && parseUInt(toks[1], n) && n > 0 && n <= 64) {
      last_i2c_activity_ms = millis();
      if (i2c_armed) i2c_deadline_ms = last_i2c_activity_ms + arm_seconds * 1000UL;
      i2cReadBytes(i2c_addr_def, (uint8_t)n);
    } else {
      Serial.println(F("Uso: #rd N (1..64)"));
    }
    return;
  }

  Serial.print(F("Comando desconocido: "));
  Serial.println(cmd);
}

// ------------------ Utils ------------------

static void splitTokens(const String &s, String *outToks, int &nt, int maxToks) {
  nt = 0;
  int i = 0;
  while (i < (int)s.length() && nt < maxToks) {
    while (i < (int)s.length() && isspace((unsigned char)s[i])) i++;
    if (i >= (int)s.length()) break;
    int j = i;
    while (j < (int)s.length() && !isspace((unsigned char)s[j])) j++;
    outToks[nt++] = s.substring(i, j);
    i = j;
  }
}

static bool parseHex8(const String &s, uint8_t &v) {
  String t = s;
  t.trim();
  if (t.startsWith("0x") || t.startsWith("0X")) t = t.substring(2);
  if (t.length() == 0 || t.length() > 2) return false;
  char *endp = nullptr;
  long x = strtol(t.c_str(), &endp, 16);
  if (endp == t.c_str() || *endp != 0) return false;
  if (x < 0 || x > 255) return false;
  v = (uint8_t)x;
  return true;
}

static bool parseUInt(const String &s, uint32_t &v) {
  String t = s;
  t.trim();
  if (t.length() == 0) return false;
  char *endp = nullptr;
  unsigned long x = strtoul(t.c_str(), &endp, 10);
  if (endp == t.c_str() || *endp != 0) return false;
  v = (uint32_t)x;
  return true;
}

static bool setBaud(uint32_t b) {
  if (!(b == 9600 || b == 19200 || b == 38400 || b == 57600 || b == 115200)) return false;
  uart_baud = b;
  if (mode == MODE_UART_BRIDGE) {
    startUart();
  }
  Serial.print(F("Baud=")); Serial.println(uart_baud);
  return true;
}

// ------------------ Arduino entrypoints ------------------

void setup() {
  Serial.begin(115200);
  delay(200);

  // Inicial: modo puente UART (UNO)
  PIN_A = UART_RX_PIN;
  PIN_B = UART_TX_PIN;
  uart_rx = UART_RX_PIN;
  uart_tx = UART_TX_PIN;
  i2c_sda = I2C_SDA_PIN;
  i2c_scl = I2C_SCL_PIN;

  // Inicial: UART activo (pero el sketch arranca en MENU, sin reenviar nada)
  i2c_armed = false;
  startUart();
  uartKickInit();

  // --- UI: arrancar en menu (sin tecnicismos) ---
  ui_mode = UI_MENU;
  menu_state = MS_NEED_DISCOVER;
  uiGoDiscoverMenu();
}

void loop() {
  uint32_t now = millis();

  if (ui_mode == UI_TECH) {
    loopTech(now);
    return;
  }

  uiMenuLoop(now);
}
