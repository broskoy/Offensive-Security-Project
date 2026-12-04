// nRF24L01+ pseudo-promiscuous sniffer for Teensy 4.1
// -----------------------------------------------------
// Purpose: a DUMB radio tap. It puts the nRF24 into the Goodspeed/RFStorm
// "promiscuous" mode (CRC off, auto-ack off, 2-byte preamble-like address),
// hops channels, and dumps every 32-byte blob it catches over USB serial.
// ALL real decoding (CRC validation, address recovery) happens on the host
// in sniff_decode.py. Keeping the firmware dumb makes it easy to reason about.
//
// Wiring (nRF24L01+  ->  Teensy 4.1), matches notes/radio.md:
//   GND -> GND         VCC -> 3V3        (10uF cap across VCC/GND at the module!)
//   CE  -> 9           CSN -> 10
//   SCK -> 13          MOSI-> 11         MISO -> 12
//   IRQ -> 2 (wired, but unused here — we poll FIFO_STATUS instead of using it)
//
// SCK/MOSI/MISO aren't set explicitly below: SPI.begin() uses the Teensy 4.1's
// default hardware SPI pins, which already are 13/11/12 on this board.
//
// Auto rate/preamble sweep: instead of reflashing once per combo, the
// firmware now cycles through all 3 data rates x 2 pseudo-address values
// (6 combos) on its own, COMBO_MS per combo, forever. A "## combo" marker
// line is printed on every switch (it has no " : " in it, so sniff_decode.py
// ignores it automatically — it's just there so a saved log can be split
// back into per-combo segments by hand if needed).

#include <Arduino.h>
#include <SPI.h>

static const uint8_t PIN_CE  = 9;
static const uint8_t PIN_CSN = 10;

static const uint32_t COMBO_MS = 10000;  // ms to spend on each rate/preamble combo

struct ComboCfg { uint8_t rate_code; uint8_t rate_tag; uint8_t pre; };
// rate_code: 0x0E=2Mbps, 0x06=1Mbps, 0x26=250kbps. rate_tag: label only (2/1/0).
// pre: pseudo-address byte, repeated twice (0xAA,0xAA or 0x55,0x55).
static const ComboCfg COMBOS[] = {
  {0x0E, 2, 0xAA}, {0x0E, 2, 0x55},
  {0x06, 1, 0xAA}, {0x06, 1, 0x55},
  {0x26, 0, 0xAA}, {0x26, 0, 0x55},
};
static const uint8_t NUM_COMBOS = sizeof(COMBOS) / sizeof(COMBOS[0]);

// nRF24 registers
enum { CONFIG=0x00, EN_AA=0x01, EN_RXADDR=0x02, SETUP_AW=0x03, RF_CH=0x05,
       RF_SETUP=0x06, STATUS=0x07, RX_ADDR_P0=0x0A, RX_PW_P0=0x11,
       FIFO_STATUS=0x17, DYNPD=0x1C, FEATURE=0x1D };
// SPI commands
enum { R_REGISTER=0x00, W_REGISTER=0x20, R_RX_PAYLOAD=0x61, FLUSH_RX=0xE2, NOP=0xFF };

static SPISettings spiset(8000000, MSBFIRST, SPI_MODE0);
static inline void csn(bool v){ digitalWriteFast(PIN_CSN, v); }
static inline void ce(bool v){ digitalWriteFast(PIN_CE, v); }

static uint8_t wreg(uint8_t r, uint8_t v){
  SPI.beginTransaction(spiset); csn(0);
  uint8_t s = SPI.transfer(W_REGISTER | r); SPI.transfer(v);
  csn(1); SPI.endTransaction(); return s;
}
static uint8_t rreg(uint8_t r){
  SPI.beginTransaction(spiset); csn(0);
  SPI.transfer(R_REGISTER | r); uint8_t v = SPI.transfer(NOP);
  csn(1); SPI.endTransaction(); return v;
}
static void wregN(uint8_t r, const uint8_t* b, uint8_t n){
  SPI.beginTransaction(spiset); csn(0);
  SPI.transfer(W_REGISTER | r); for(uint8_t i=0;i<n;i++) SPI.transfer(b[i]);
  csn(1); SPI.endTransaction();
}
static void cmd(uint8_t c){
  SPI.beginTransaction(spiset); csn(0); SPI.transfer(c); csn(1); SPI.endTransaction();
}
static void readPayload(uint8_t* b, uint8_t n){
  SPI.beginTransaction(spiset); csn(0); SPI.transfer(R_RX_PAYLOAD);
  for(uint8_t i=0;i<n;i++) b[i]=SPI.transfer(NOP);
  csn(1); SPI.endTransaction();
}

static void promiscSetup(const ComboCfg &cfg){
  ce(0);
  wreg(CONFIG, 0x00); delay(2);        // power down while we configure
  wreg(EN_AA, 0x00);                   // THE key bits for sniffing:
  wreg(EN_RXADDR, 0x01);               //  - pipe 0 only
  wreg(SETUP_AW, 0x00);                //  - 2-byte address (datasheet calls this illegal; it works)
  wreg(RF_SETUP, cfg.rate_code);       //  - data rate
  uint8_t promisc[2] = {cfg.pre, cfg.pre};  //  - preamble-like pseudo address
  wregN(RX_ADDR_P0, promisc, 2);
  wreg(RX_PW_P0, 32);                  //  - grab a fixed 32 bytes every time
  wreg(DYNPD, 0x00);
  wreg(FEATURE, 0x00);
  wreg(CONFIG, 0x73);                  // PWR_UP=1, PRIM_RX=1, EN_CRC=0, IRQs masked
  delay(2);
  cmd(FLUSH_RX);
  wreg(STATUS, 0x70);
}

static inline bool rxReady(){ return (rreg(FIFO_STATUS) & 0x01) == 0; } // RX_EMPTY clear => data

static uint8_t ch = 2;
static uint32_t lastHop = 0;

static uint8_t comboIdx = 0;
static uint32_t comboStart = 0;
static uint8_t currentRateTag = 0;

static void printComboMarker(){
  const ComboCfg &c = COMBOS[comboIdx];
  Serial.print("## combo idx="); Serial.print(comboIdx);
  Serial.print(" rate="); Serial.print(c.rate_tag);
  Serial.print(" pre=0x"); Serial.print(c.pre, HEX);
  Serial.print(" t="); Serial.println(millis());
}

void setup(){
  Serial.begin(115200);
  pinMode(PIN_CE, OUTPUT); pinMode(PIN_CSN, OUTPUT);
  csn(1); ce(0);
  SPI.begin();
  delay(100);
  currentRateTag = COMBOS[comboIdx].rate_tag;
  promiscSetup(COMBOS[comboIdx]);
  ce(1); delay(2);
  comboStart = millis();
  printComboMarker();
}

void loop(){
  if(millis() - comboStart > COMBO_MS){        // auto-advance to the next combo
    comboIdx = (comboIdx + 1) % NUM_COMBOS;
    currentRateTag = COMBOS[comboIdx].rate_tag;
    promiscSetup(COMBOS[comboIdx]);
    ce(1); delay(2);
    ch = 2; lastHop = millis();
    comboStart = millis();
    printComboMarker();
  }

  if(millis() - lastHop > 4){          // discovery sweep: hop every ~4ms
    if(++ch > 83) ch = 2;
    ce(0); wreg(RF_CH, ch); cmd(FLUSH_RX); ce(1);
    lastHop = millis();
  }
  if(rxReady()){
    uint8_t buf[32];
    readPayload(buf, 32);
    wreg(STATUS, 0x40);                // clear RX_DR
    Serial.print(currentRateTag); Serial.print(' ');
    Serial.print(ch); Serial.print(" : ");
    for(uint8_t i=0;i<32;i++){ if(buf[i]<16) Serial.print('0'); Serial.print(buf[i], HEX); }
    Serial.println();
  }
}
